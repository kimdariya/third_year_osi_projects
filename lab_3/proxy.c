#include "cache.h"
#include "net.h"
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
    CacheEntry *entry;
    HttpReq request;
} FetchJob;

static void *fetch_thread(void *arg) {
    FetchJob *job = arg;
    int failed = 1;
    int upstream = connect_host(job->request.host, job->request.port);
    if (upstream >= 0) {
        char request[URL_MAXSIZE + HOST_HEADER_MAXSIZE + 128];
        int length = snprintf(request, sizeof(request),
                              "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n",
                              job->request.path, job->request.host_header);
        if (length > 0 && (size_t)length < sizeof(request) &&
            write_all(upstream, request, (size_t)length) == 0) {
            char buffer[4096];
            failed = 0;
            while (1) {
                ssize_t received = read(upstream, buffer, sizeof(buffer));
                if (received < 0 && errno == EINTR) {
                    continue;
                }
                if (received == 0) {
                    break;
                }
                if (received < 0 || !cache_append(job->entry, buffer, (size_t)received)) {
                    failed = 1;
                    break;
                }
            }
        }
        close(upstream);
    }
    cache_finish(job->entry, failed);
    free(job);
    return NULL;
}

static void send_bad_request(int fd) {
    static const char response[] =
        "HTTP/1.0 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    write_all(fd, response, sizeof(response) - 1);
}

static void send_bad_gateway(int fd) {
    static const char response[] =
        "HTTP/1.0 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    write_all(fd, response, sizeof(response) - 1);
}

static void *client_thread(void *arg) {
    int client = (int)(intptr_t)arg;
    HttpReq request;
    if (parse_request(client, &request) != 0) {
        send_bad_request(client);
        close(client);
        return NULL;
    }

    CacheEntry *entry = cache_get_or_create(request.url);
    if (!entry) {
        send_bad_gateway(client);
        close(client);
        return NULL;
    }

    int is_fetch = cache_prepare_fetch(entry);
    printf("[%s] %s\n", is_fetch ? "MISS" : "CACHE", request.url);

    if (is_fetch) {
        FetchJob *job = malloc(sizeof(*job));
        if (job) {
            job->entry = entry;
            job->request = request;
            pthread_t thread;
            if (pthread_create(&thread, NULL, fetch_thread, job) == 0) {
                pthread_detach(thread);
            } else {
                free(job);
                cache_finish(entry, 1);
            }
        } else {
            cache_finish(entry, 1);
        }
    }

    CacheChunk *chunk = NULL;
    size_t chunk_offset = 0;
    char buffer[4096];
    pthread_mutex_lock(&entry->mtx);
    while (1) {
        while (1) {
            if (!chunk) {
                chunk = entry->first;
            }
            while (chunk && chunk_offset == chunk->len && chunk->next) {
                chunk = chunk->next;
                chunk_offset = 0;
            }
            if ((chunk && chunk_offset < chunk->len) || entry->done) {
                break;
            }
            pthread_cond_wait(&entry->cond, &entry->mtx);
        }

        size_t available = chunk ? chunk->len - chunk_offset : 0;
        int finished = entry->done && available == 0;
        int failed_empty = finished && entry->failed && entry->len == 0;
        if (available > sizeof(buffer)) {
            available = sizeof(buffer);
        }
        if (available) {
            memcpy(buffer, chunk->data + chunk_offset, available);
            chunk_offset += available;
        }
        pthread_mutex_unlock(&entry->mtx);

        if (failed_empty) {
            printf("[502] %s\n", request.url);
            fflush(stdout);
            send_bad_gateway(client);
            break;
        }
        if (available && write_all(client, buffer, available) != 0) {
            break;
        }
        if (finished) {
            break;
        }
        pthread_mutex_lock(&entry->mtx);
    }

    cache_release_reader(entry);
    close(client);
    return NULL;
}

int main(int argc, char **argv) {
    const char *port = argc > 1 ? argv[1] : "80";
    signal(SIGPIPE, SIG_IGN);

    int listener = listen_on(port);
    if (listener < 0) {
        fprintf(stderr, "listen_on: port %s: %s\n", port, strerror(errno));
        return 1;
    }

    printf("proxy listening on port %s\n", port);
    fflush(stdout);
    while (1) {
        int client = accept(listener, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "accept: %s\n", strerror(errno));
            break;
        }

        pthread_t thread;
        if (pthread_create(&thread, NULL, client_thread, (void *)(intptr_t)client) == 0) {
            pthread_detach(thread);
        } else {
            close(client);
        }
    }
    close(listener);
    return 1;
}
