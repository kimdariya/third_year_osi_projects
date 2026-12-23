#ifndef CACHE_H
#define CACHE_H

#include <pthread.h>
#include <stddef.h>

#ifndef CACHE_MAX_BYTES
#define CACHE_MAX_BYTES ((size_t)64 * 1024 * 1024)
#endif

typedef struct CacheEntry {
    char *url;
    char *data;
    size_t len;
    size_t cap;
    int started;
    int done;
    int failed;
    int readers;
    pthread_mutex_t mtx;
    pthread_cond_t cond;
    struct CacheEntry *prev;
    struct CacheEntry *next;
} CacheEntry;

CacheEntry *cache_get_or_create(const char *url);
void cache_release_reader(CacheEntry *entry);
int cache_prepare_fetch(CacheEntry *entry);
int cache_append(CacheEntry *entry, const char *data, size_t len);
void cache_finish(CacheEntry *entry, int failed);
