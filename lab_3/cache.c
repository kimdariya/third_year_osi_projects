#include "cache.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_GROWTH 16384

static pthread_rwlock_t cache_lock = PTHREAD_RWLOCK_INITIALIZER;
static CacheEntry *head;
static CacheEntry *tail;
static size_t total_bytes;

static CacheEntry *find_entry(const char *url) {
    for (CacheEntry *entry = head; entry; entry = entry->next) {
        if (strcmp(entry->url, url) == 0) {
            return entry;
        }
    }
    return NULL;
}

static void unlink_entry(CacheEntry *entry) {
    if (entry->prev) {
        entry->prev->next = entry->next;
    } else {
        head = entry->next;
    }
    if (entry->next) {
        entry->next->prev = entry->prev;
    } else {
        tail = entry->prev;
    }
    entry->prev = NULL;
    entry->next = NULL;
    total_bytes -= entry->cap;
}

static void free_entry(CacheEntry *entry) {
    free(entry->url);
    free(entry->data);
    pthread_cond_destroy(&entry->cond);
    pthread_mutex_destroy(&entry->mtx);
    free(entry);
}


static void evict_fifo(size_t need, const CacheEntry *skip) {
    CacheEntry *entry = tail;
    while (entry && need > CACHE_MAX_BYTES - total_bytes) {
        CacheEntry *previous = entry->prev;
        if (entry != skip && pthread_mutex_trylock(&entry->mtx) == 0) {
            if (entry->done && entry->readers == 0) {
                unlink_entry(entry);
                pthread_mutex_unlock(&entry->mtx);
                free_entry(entry);
                entry = previous;
                continue;
            }
            pthread_mutex_unlock(&entry->mtx);
        }
        entry = previous;
    }
}

CacheEntry *cache_get_or_create(const char *url) {
    pthread_rwlock_rdlock(&cache_lock);
    CacheEntry *entry = find_entry(url);
    if (entry) {
        pthread_mutex_lock(&entry->mtx);
        entry->readers++;
        pthread_mutex_unlock(&entry->mtx);
        pthread_rwlock_unlock(&cache_lock);
        return entry;
    }
    pthread_rwlock_unlock(&cache_lock);

    pthread_rwlock_wrlock(&cache_lock);
    entry = find_entry(url);
    if (entry) {
        pthread_mutex_lock(&entry->mtx);
        entry->readers++;
        pthread_mutex_unlock(&entry->mtx);
        pthread_rwlock_unlock(&cache_lock);
        return entry;
    }

    entry = calloc(1, sizeof(*entry));
    if (!entry) {
        pthread_rwlock_unlock(&cache_lock);
        return NULL;
    }
    entry->url = strdup(url);
    if (!entry->url) {
        free(entry);
        pthread_rwlock_unlock(&cache_lock);
        return NULL;
    }
    if (pthread_mutex_init(&entry->mtx, NULL) != 0) {
        free(entry->url);
        free(entry);
        pthread_rwlock_unlock(&cache_lock);
        return NULL;
    }
    if (pthread_cond_init(&entry->cond, NULL) != 0) {
        pthread_mutex_destroy(&entry->mtx);
        free(entry->url);
        free(entry);
        pthread_rwlock_unlock(&cache_lock);
        return NULL;
    }

    entry->readers = 1;
    entry->next = head;
    if (head) {
        head->prev = entry;
    }
    head = entry;
    if (!tail) {
        tail = entry;
    }
    pthread_rwlock_unlock(&cache_lock);
    return entry;
}

void cache_release_reader(CacheEntry *entry) {
    pthread_rwlock_wrlock(&cache_lock);
    pthread_mutex_lock(&entry->mtx);
    if (entry->readers > 0) {
        entry->readers--;
    }
    if (entry->readers == 0 && entry->done && entry->failed) {
        unlink_entry(entry);
        pthread_mutex_unlock(&entry->mtx);
        pthread_rwlock_unlock(&cache_lock);
        free_entry(entry);
        return;
    }
    pthread_mutex_unlock(&entry->mtx);
    pthread_rwlock_unlock(&cache_lock);
}

int cache_prepare_fetch(CacheEntry *entry) {
    pthread_mutex_lock(&entry->mtx);
    int start = !entry->started && !entry->done;
    if (start) {
        entry->started = 1;
    }
    pthread_mutex_unlock(&entry->mtx);
    return start;
}

int cache_append(CacheEntry *entry, const char *data, size_t len) {
    if (len == 0) {
        return 1;
    }

    pthread_rwlock_wrlock(&cache_lock);
    pthread_mutex_lock(&entry->mtx);
    if (!entry->started || entry->done || len > CACHE_MAX_BYTES) {
        entry->failed = 1;
        pthread_mutex_unlock(&entry->mtx);
        pthread_rwlock_unlock(&cache_lock);
        return 0;
    }

    size_t required = entry->len + len;
    size_t new_cap = entry->cap;
    if (required > new_cap) {
        new_cap = ((required + CACHE_GROWTH - 1) / CACHE_GROWTH) * CACHE_GROWTH;
        if (new_cap > CACHE_MAX_BYTES) {
            new_cap = required;
        }
    }

    size_t extra = new_cap - entry->cap;
    if (extra > CACHE_MAX_BYTES - total_bytes) {
        evict_fifo(extra, entry);
    }
    if (extra > CACHE_MAX_BYTES - total_bytes) {
        entry->failed = 1;
        pthread_mutex_unlock(&entry->mtx);
        pthread_rwlock_unlock(&cache_lock);
        return 0;
    }

    if (new_cap > entry->cap) {
        char *new_data = realloc(entry->data, new_cap);
        if (!new_data) {
            entry->failed = 1;
            pthread_mutex_unlock(&entry->mtx);
            pthread_rwlock_unlock(&cache_lock);
            return 0;
        }
        entry->data = new_data;
        entry->cap = new_cap;
        total_bytes += extra;
    }

    memcpy(entry->data + entry->len, data, len);
    entry->len = required;
    pthread_cond_broadcast(&entry->cond);
    pthread_mutex_unlock(&entry->mtx);
    pthread_rwlock_unlock(&cache_lock);
    return 1;
}

void cache_finish(CacheEntry *entry, int failed) {
    pthread_rwlock_wrlock(&cache_lock);
    pthread_mutex_lock(&entry->mtx);
    if (failed || entry->len == 0) {
        entry->failed = 1;
    }
    entry->done = 1;
    pthread_cond_broadcast(&entry->cond);
    int discard = entry->failed && entry->readers == 0;
    if (discard) {
        unlink_entry(entry);
    }
    pthread_mutex_unlock(&entry->mtx);
    pthread_rwlock_unlock(&cache_lock);
    if (discard) {
        free_entry(entry);
    }
}
