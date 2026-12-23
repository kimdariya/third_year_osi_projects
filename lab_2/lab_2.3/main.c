#include "sync_list.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    Storage *storage;
    int cmp_mode;
    atomic_size_t *iters;
    atomic_size_t *pairs;
    atomic_int *stop;
} reader_arg_t;

typedef struct {
    Storage *storage;
    unsigned int seed;
    atomic_size_t *swaps;
    atomic_int *stop;
} swapper_arg_t;

static const char *const MODE_NAMES[3] = {"mutex", "spin", "rwlock"};

static void *reader_worker(void *arg) {
    reader_arg_t *r = (reader_arg_t *)arg;
    while (!atomic_load(r->stop)) {
        size_t found = count_pairs(r->storage, r->cmp_mode);
        atomic_fetch_add(r->pairs, found);
        atomic_fetch_add(r->iters, 1);
    }
    return NULL;
}

static void *swapper_worker(void *arg) {
    swapper_arg_t *sw = (swapper_arg_t *)arg;
    unsigned int rng = sw->seed;
    while (!atomic_load(sw->stop)) {
        if (try_swap_random(sw->storage, &rng)) {
            atomic_fetch_add(sw->swaps, 1);
        }
    }
    return NULL;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <mutex|spin|rwlock> <size> <seconds>\n", argv[0]);
        return 1;
    }

    int mode = -1;
    for (int i = 0; i < 3; ++i) {
        if (strcmp(argv[1], MODE_NAMES[i]) == 0) {
            mode = i;
            break;
        }
    }
    if (mode < 0) {
        fprintf(stderr, "Unknown mode: %s\n", argv[1]);
        return 1;
    }

    size_t n = (size_t)strtoull(argv[2], NULL, 10);
    int sec = atoi(argv[3]);
    if (n < 2 || sec <= 0) {
        fprintf(stderr, "Invalid arguments\n");
        return 1;
    }

    Storage storage;
    storage_init(&storage, n, mode, 42u);

    atomic_size_t iters[3] = {0, 0, 0};
    atomic_size_t pairs[3] = {0, 0, 0};
    atomic_size_t swaps = 0;
    atomic_int stop = 0;

    int cmp_modes[3] = {1, -1, 0};
    pthread_t r_th[3];
    pthread_t s_th[3];
    reader_arg_t r_arg[3];
    swapper_arg_t s_arg[3];

    for (int i = 0; i < 3; ++i) {
        r_arg[i] = (reader_arg_t){&storage, cmp_modes[i], &iters[i], &pairs[i], &stop};
        if (pthread_create(&r_th[i], NULL, reader_worker, &r_arg[i]) != 0) {
            fprintf(stderr, "pthread_create reader failed\n");
            abort();
        }

        s_arg[i] = (swapper_arg_t){&storage, 100u + (unsigned int)i * 977u, &swaps, &stop};
        if (pthread_create(&s_th[i], NULL, swapper_worker, &s_arg[i]) != 0) {
            fprintf(stderr, "pthread_create swapper failed\n");
            abort();
        }
    }

    sleep((unsigned int)sec);
    atomic_store(&stop, 1);

    for (int i = 0; i < 3; ++i) {
        pthread_join(r_th[i], NULL);
        pthread_join(s_th[i], NULL);
    }

    printf("Mode=%s | N=%zu | Time=%ds\n", MODE_NAMES[mode], n, sec);
    printf("Iterations (inc / dec / eq): %zu / %zu / %zu\n",
           atomic_load(&iters[0]), atomic_load(&iters[1]), atomic_load(&iters[2]));
    printf("Pairs      (inc / dec / eq): %zu / %zu / %zu\n",
           atomic_load(&pairs[0]), atomic_load(&pairs[1]), atomic_load(&pairs[2]));
    printf("Successful swaps: %zu\n", atomic_load(&swaps));

    storage_destroy(&storage);
    return 0;
}
