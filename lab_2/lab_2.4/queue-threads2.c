#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>
#include <unistd.h>
#include <sched.h>
#include <pthread.h>
#include "queue2.h"

#define RED "\033[41m"
#define NOCOLOR "\033[0m"

#ifndef READER_CPU
#define READER_CPU 1
#endif

#ifndef WRITER_CPU
#define WRITER_CPU 1
#endif

void set_cpu(int n) {
	int err;
	cpu_set_t cpuset;
	pthread_t tid = pthread_self();

	CPU_ZERO(&cpuset);
	CPU_SET(n, &cpuset);

	err = pthread_setaffinity_np(tid, sizeof(cpu_set_t), &cpuset);
	if (err) {
		printf("set_cpu: pthread_setaffinity failed for cpu %d\n", n);
		return;
	}

	printf("set_cpu: set cpu %d\n", n);
}

void *reader(void *arg) {
	int expected = 0;
	queue_t *q = (queue_t *)arg;
	printf("reader [%d %d %d]\n", getpid(), getppid(), gettid());

	set_cpu(READER_CPU);

	while (1) {
		int val = -1;
		int ok = queue_get(q, &val);
		if (!ok) {
			continue;
		}

		if (expected != val)
			printf(RED"ERROR: get value is %d but expected - %d" NOCOLOR "\n", val, expected);

		expected = val + 1;
	}

	return NULL;
}

void *writer(void *arg) {
	int i = 0;
	queue_t *q = (queue_t *)arg;
	printf("writer [%d %d %d]\n", getpid(), getppid(), gettid());

	set_cpu(WRITER_CPU);

	while (1) {
		int ok = queue_add(q, i);
		if (!ok){
			continue;
		}
		i++;
#ifdef USE_USLEEP
		if (i % 1000 == 0)
			usleep(1);
#endif
	}

	return NULL;
}

int main(int argc, char *argv[]) {
	pthread_t reader_tid;
	pthread_t writer_tid;
	queue_t *q;
	int err;
        int max_count = (argc > 1) ? atoi(argv[1]) : 1000000;

	printf("main [%d %d %d] max_count=%d\n", getpid(), getppid(), gettid(), max_count);

	q = queue_init(max_count);

	err = pthread_create(&reader_tid, NULL, reader, q);
	if (err) {
		printf("main: pthread_create() failed: %s\n", strerror(err));
		return -1;
	}
	#ifdef USE_YIELD
		sched_yield();
	#endif

	err = pthread_create(&writer_tid, NULL, writer, q);
	if (err) {
		printf("main: pthread_create() failed: %s\n", strerror(err));
		return -1;
	}

	err = pthread_join(reader_tid, NULL);
	if (err) {
		printf("main: pthread_join() failed: %s\n", strerror(err));
		return -1;
	}

	err = pthread_join(writer_tid, NULL);
	if (err) {
		printf("main: pthread_join() failed: %s\n", strerror(err));
		return -1;
	}

	queue_destroy(q);
	return 0;
}
