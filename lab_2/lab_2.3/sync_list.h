#include <pthread.h>
#include <stddef.h>

#define MAX_STR_LEN 100

#define SYNC_MUTEX  0
#define SYNC_SPIN   1
#define SYNC_RWLOCK 2

typedef struct _Node {
    char value[MAX_STR_LEN];
    struct _Node *next;

    pthread_mutex_t mtx;
    pthread_spinlock_t spin;
    pthread_rwlock_t rw;
} Node;

typedef struct _Storage {
    Node head;
    size_t size;
    int mode;
} Storage;

void storage_init(Storage *s, size_t count, int mode, unsigned int seed);
void storage_destroy(Storage *s);

size_t count_pairs(Storage *s, int cmp_mode);
int try_swap_random(Storage *s, unsigned int *rng);
