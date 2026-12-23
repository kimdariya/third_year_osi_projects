#include "net.h"
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define REQUEST_TIMEOUT_SEC 10
#define UPSTREAM_TIMEOUT_SEC 30
#define MAX_HEADER_BYTES (32 * 1024)

static void set_recv_timeout(int fd, int seconds) {
    struct timeval timeout = { .tv_sec = seconds, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
}

int write_all(int fd, const char *buf, size_t len) {
    while (len > 0) {
        ssize_t written = write(fd, buf, len);
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            return -1;
        }
        buf += written;
        len -= (size_t)written;
    }
    return 0;
}

static int read_line(int fd, char *buf, size_t cap) {
    size_t used = 0;
    while (used + 1 < cap) {
        char ch;
        ssize_t count = read(fd, &ch, 1);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return -1;
        }
        if (ch == '\n') {
            buf[used] = '\0';
            return 0;
        }
        if (ch != '\r') {
            buf[used++] = ch;
        }
    }
    return -1;
}

static void trim(char *text) {
    size_t start = 0;
    while (text[start] == ' ' || text[start] == '\t') start++;
    if (start) {
        memmove(text, text + start, strlen(text + start) + 1);
    }
    size_t len = strlen(text);
    while (len && (text[len - 1] == ' ' || text[len - 1] == '\t')) {
        text[--len] = '\0';
    }
}

static int split_authority(const char *authority, char *host, size_t host_cap,
                           char *port, size_t port_cap, char *host_header,
                           size_t header_cap) {

    const char *host_start = authority;
    const char *host_end = strrchr(authority, ':');
    const char *port_start = NULL;
    if (host_end) {
        if (strchr(authority, ':') != host_end) {
            return -1;
        }
        port_start = host_end + 1;
    } else {
        host_end = authority + strlen(authority);
    }

    size_t host_len = (size_t)(host_end - host_start);
    if (host_len == 0 || host_len >= host_cap) {
        return -1;
    }
    memcpy(host, host_start, host_len);
    host[host_len] = '\0';

    const char *port_end = authority + strlen(authority);
    if (port_start) {
        if (*port_start == '\0') {
            return -1;
        }
        for (const char *p = port_start; p < port_end; p++) {
            if (*p < '0' || *p > '9') {
                return -1;
            }
        }
        if ((size_t)(port_end - port_start) >= port_cap) {
            return -1;
        }
        memcpy(port, port_start, (size_t)(port_end - port_start));
        port[port_end - port_start] = '\0';
    } else {
        snprintf(port, port_cap, "80");
    }

    int n = snprintf(host_header, header_cap, "%s%s%s", host,
                     port_start ? ":" : "", port_start ? port : "");
    return n >= 0 && (size_t)n < header_cap ? 0 : -1;
}

static int make_cache_url(HttpReq *req) {
    char authority[HOST_HEADER_MAXSIZE];
    int n;
    if (strcmp(req->port, "80") == 0) {
        n = snprintf(authority, sizeof(authority), "%s", req->host_header);
    } else {
        n = snprintf(authority, sizeof(authority), "%s:%s", req->host, req->port);
    }
    if (n < 0 || (size_t)n >= sizeof(authority)) {
        return -1;
    }
    n = snprintf(req->url, sizeof(req->url), "http://%s%s", authority, req->path);
    return n >= 0 && (size_t)n < sizeof(req->url) ? 0 : -1;
}

int parse_request(int fd, HttpReq *req) {
    memset(req, 0, sizeof(*req));
    set_recv_timeout(fd, REQUEST_TIMEOUT_SEC);

    char line[URL_MAXSIZE + 64];
    if (read_line(fd, line, sizeof(line)) != 0) {
        return -1;
    }

    char method[16], uri[URL_MAXSIZE], version[16];
    if (sscanf(line, "%15s %8191s %15s", method, uri, version) != 3 ||
        strcmp(method, "GET") != 0 || strcmp(version, "HTTP/1.0") != 0) {
        return -1;
    }

    char header_host[HOST_HEADER_MAXSIZE] = {0};
    size_t header_bytes = 0;
    while (1) {
        if (read_line(fd, line, sizeof(line)) != 0) {
            return -1;
        }
        header_bytes += strlen(line) + 2;
        if (header_bytes > MAX_HEADER_BYTES) {
            return -1;
        }
        if (line[0] == '\0') {
            break;
        }
        if (strncasecmp(line, "Host:", 5) == 0) {
            int host_length = snprintf(header_host, sizeof(header_host), "%s", line + 5);
            if (host_length < 0 || (size_t)host_length >= sizeof(header_host)) {
                return -1;
            }
            trim(header_host);
        }
    }

    if (strncmp(uri, "http://", 7) == 0) {
        const char *authority = uri + 7;
        const char *path = strpbrk(authority, "/?");
        size_t authority_len = path ? (size_t)(path - authority) : strlen(authority);
        char authority_copy[HOST_HEADER_MAXSIZE];
        if (authority_len == 0 || authority_len >= sizeof(authority_copy)) {
            return -1;
        }
        memcpy(authority_copy, authority, authority_len);
        authority_copy[authority_len] = '\0';
        if (split_authority(authority_copy, req->host, sizeof(req->host), req->port,
                            sizeof(req->port), req->host_header,
                            sizeof(req->host_header)) != 0) {
            return -1;
        }
        if (!path) {
            snprintf(req->path, sizeof(req->path), "/");
        } else if (*path == '?') {
            int n = snprintf(req->path, sizeof(req->path), "/%s", path);
            if (n < 0 || (size_t)n >= sizeof(req->path)) {
                return -1;
            }
        } else {
            snprintf(req->path, sizeof(req->path), "%s", path);
        }
    } else if (uri[0] == '/' && header_host[0]) {
        if (split_authority(header_host, req->host, sizeof(req->host), req->port,
                            sizeof(req->port), req->host_header,
                            sizeof(req->host_header)) != 0) {
            return -1;
        }
        snprintf(req->path, sizeof(req->path), "%s", uri);
    } else {
        return -1;
    }

    return make_cache_url(req);
}

int connect_host(const char *host, const char *port) {
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    struct addrinfo *addresses = NULL;
    if (getaddrinfo(host, port, &hints, &addresses) != 0) {
        return -1;
    }

    int fd = -1;
    for (struct addrinfo *address = addresses; address; address = address->ai_next) {
        fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (fd < 0) {
            continue;
        }
        set_recv_timeout(fd, UPSTREAM_TIMEOUT_SEC);
        if (connect(fd, address->ai_addr, address->ai_addrlen) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(addresses);
    return fd;
}

int listen_on(const char *port) {
    struct addrinfo hints = {
        .ai_family = AF_INET,
        .ai_socktype = SOCK_STREAM,
        .ai_flags = AI_PASSIVE
    };
    struct addrinfo *addresses = NULL;
    if (getaddrinfo(NULL, port, &hints, &addresses) != 0) {
        return -1;
    }

    int fd = -1;
    for (struct addrinfo *address = addresses; address; address = address->ai_next) {
        fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (fd < 0) {
            continue;
        }
        int enabled = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
        if (bind(fd, address->ai_addr, address->ai_addrlen) == 0 && listen(fd, 1024) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(addresses);
    return fd;
}
