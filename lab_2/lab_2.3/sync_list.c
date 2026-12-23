#include "sync_list.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void node_sync_init(Node *n, int mode) {
    if (mode == SYNC_MUTEX) {
        pthread_mutex_init(&n->mtx, NULL);
    } else if (mode == SYNC_SPIN) {
        pthread_spin_init(&n->spin, PTHREAD_PROCESS_PRIVATE);
    } else {
        pthread_rwlock_init(&n->rw, NULL);
    }
}

static void node_sync_destroy(Node *n, int mode) {
    if (mode == SYNC_MUTEX) {
        pthread_mutex_destroy(&n->mtx);
    } else if (mode == SYNC_SPIN) {
        pthread_spin_destroy(&n->spin);
    } else {
        pthread_rwlock_destroy(&n->rw);
    }
}

static void lock_node(Storage *s, Node *n, int write) {
    if (s->mode == SYNC_MUTEX) {
        pthread_mutex_lock(&n->mtx);
    } else if (s->mode == SYNC_SPIN) {
        pthread_spin_lock(&n->spin);
    } else if (write) {
        pthread_rwlock_wrlock(&n->rw);
    } else {
        pthread_rwlock_rdlock(&n->rw);
    }
}

static void unlock_node(Storage *s, Node *n) {
    if (s->mode == SYNC_MUTEX) {
        pthread_mutex_unlock(&n->mtx);
    } else if (s->mode == SYNC_SPIN) {
        pthread_spin_unlock(&n->spin);
    } else {
        pthread_rwlock_unlock(&n->rw);
    }
}

void storage_init(Storage *s, size_t count, int mode, unsigned int seed) {
    s->size = count;
    s->mode = mode;
    s->head.value[0] = '\0';
    s->head.next = NULL;
    node_sync_init(&s->head, mode);

    Node *tail = &s->head;
    for (size_t i = 0; i < count; ++i) {
        Node *n = (Node *)malloc(sizeof(Node));
        if (!n) {
            fprintf(stderr, "malloc failed\n");
            abort();
        }

        size_t len = 1 + (rand_r(&seed) % 20);
        for (size_t j = 0; j < len; ++j) {
            n->value[j] = (char)('a' + (rand_r(&seed) % 26));
        }
        n->value[len] = '\0';
        n->next = NULL;
        node_sync_init(n, mode);

        tail->next = n;
        tail = n;
    }
}

void storage_destroy(Storage *s) {
    Node *cur = s->head.next;
    while (cur) {
        Node *next = cur->next;
        node_sync_destroy(cur, s->mode);
        free(cur);
        cur = next;
    }
    node_sync_destroy(&s->head, s->mode);
    s->head.next = NULL;
}

size_t count_pairs(Storage *s, int cmp_mode) {
    size_t matches = 0;

    lock_node(s, &s->head, 0);
    Node *cur = s->head.next;
    if (!cur) {
        unlock_node(s, &s->head);
        return 0;
    }
    lock_node(s, cur, 0);
    unlock_node(s, &s->head);

    while (1) {
        Node *nxt = cur->next;
        if (!nxt) {
            unlock_node(s, cur);
            break;
        }
        lock_node(s, nxt, 0);

        size_t l1 = strlen(cur->value);
        size_t l2 = strlen(nxt->value);
        if ((cmp_mode > 0 && l1 < l2) ||
            (cmp_mode < 0 && l1 > l2) ||
            (cmp_mode == 0 && l1 == l2)) {
            matches++;
        }

        unlock_node(s, cur);
        cur = nxt;
    }

    return matches;
}

int try_swap_random(Storage *s, unsigned int *rng) {
    if (s->size < 2) {
        return 0;
    }

    size_t steps = (size_t)rand_r(rng) % (s->size - 1);

    Node *prev = &s->head;
    lock_node(s, prev, 1);

    for (size_t i = 0; i < steps; ++i) {
        Node *next_prev = prev->next;
        if (!next_prev) {
            unlock_node(s, prev);
            return 0;
        }
        lock_node(s, next_prev, 1);
        unlock_node(s, prev);
        prev = next_prev;
    }

    Node *a = prev->next;
    if (!a) {
        unlock_node(s, prev);
        return 0;
    }
    lock_node(s, a, 1);

    Node *b = a->next;
    if (!b) {
        unlock_node(s, a);
        unlock_node(s, prev);
        return 0;
    }
    lock_node(s, b, 1);

    if (strlen(a->value) > strlen(b->value) || ((rand_r(rng) & 1) == 0)) {
        a->next = b->next;
        b->next = a;
        prev->next = b;

        unlock_node(s, b);
        unlock_node(s, a);
        unlock_node(s, prev);
        return 1;
    }

    unlock_node(s, b);
    unlock_node(s, a);
    unlock_node(s, prev);
    return 0;
}
