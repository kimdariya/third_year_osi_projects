#include "my_sync.h"
#include <errno.h>
#include <linux/futex.h>
#include <sched.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static int futex_wait(atomic_int *addr, int expected) {
    return (int)syscall(SYS_futex, (int *)addr, FUTEX_WAIT_PRIVATE, expected, NULL, NULL, 0);
}

static int futex_wake(atomic_int *addr, int count) {
    return (int)syscall(SYS_futex, (int *)addr, FUTEX_WAKE_PRIVATE, count, NULL, NULL, 0);
}

void crude_spin_init(crude_spinlock_t *s) {
    atomic_init(&s->locked, 0);
}

void crude_spin_lock(crude_spinlock_t *s) {
    while (true) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&s->locked, &expected, 1)) {
            return;
        }
    }
}

void crude_spin_unlock(crude_spinlock_t *s) {
    atomic_store(&s->locked, 0);
}

void crude_mutex_init(crude_mutex_t *m) {
    atomic_init(&m->locked, 0);
    atomic_init(&m->owner, 0);
}

void crude_mutex_lock(crude_mutex_t *m) {
    uintptr_t self = (uintptr_t)pthread_self();
    while (true) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&m->locked, &expected, 1)) {
            atomic_store(&m->owner, self);
	    return;
        }

        if (futex_wait(&m->locked, 1) == -1 && errno != EAGAIN && errno != EINTR) {
            fprintf(stderr, "futex_wait failed: %s (errno=%d)\n", strerror(errno), errno);
            abort();
        }
    }
}

void crude_mutex_unlock(crude_mutex_t *m) {
    uintptr_t self = (uintptr_t)pthread_self();
    uintptr_t cur_owner = atomic_load(&m->owner);

    if (cur_owner != self) {
        fprintf(stderr, "crude_mutex_unlock called by non-owner thread\n");
        abort();
    }
    atomic_store(&m->owner, 0);
    atomic_store(&m->locked, 0);
    futex_wake(&m->locked, 1);
}
