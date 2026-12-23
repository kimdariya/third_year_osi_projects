#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <pthread.h>

typedef struct {
    atomic_int locked;
} crude_spinlock_t;

void crude_spin_init(crude_spinlock_t *s);
void crude_spin_lock(crude_spinlock_t *s);
void crude_spin_unlock(crude_spinlock_t *s);

typedef struct {
    atomic_int locked;
    atomic_uintptr_t owner;
} crude_mutex_t;

void crude_mutex_init(crude_mutex_t *m);
void crude_mutex_lock(crude_mutex_t *m);
void crude_mutex_unlock(crude_mutex_t *m);
