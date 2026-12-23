// Linux teaching experiment. Run on a development machine only.
// gcc -O2 -Wall -Wextra -pthread slow_monday.c -o slow_monday
// ./slow_monday            or  ./slow_monday 2 4  (probe CPU, other CPU)
// Only this program's threads change affinity. No elevated privileges needed.
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { N = 100000 };
static uint64_t samples[N];
static _Atomic int ready, done;
static volatile uint64_t result;
static void fail(const char *what) { perror(what); exit(1); }
static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("clock_gettime");
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}
static void pin(int cpu) {
    cpu_set_t s;
    CPU_ZERO(&s);
    CPU_SET(cpu, &s);
    if (sched_setaffinity(0, sizeof s, &s)) fail("sched_setaffinity");
}
static void *burst(void *arg) {
    pin(*(int *)arg);
    ready = 1;
    while (!done) {
        uint64_t end = now_ns() + 2000000;  // try to occupy 2 ms of wall time
        while (now_ns() < end) {}
        struct timespec rest = { .tv_nsec = 8000000 };
        while (nanosleep(&rest, &rest) && errno == EINTR) {}
    }
    return NULL;
}
static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
// Each operation has the same number of dependent arithmetic instructions.
static void work(void) {
    uint64_t x = result;
    for (int i = 0; i < 16000; i++) x = x * 6364136223846793005ULL + 1;
    result = x;
}
static void trial(int probe, int peer, int round) {
    pin(probe);
    pthread_t worker;
    done = ready = 0;
    int rc = pthread_create(&worker, NULL, burst, &peer);
    if (rc) { errno = rc; fail("pthread_create"); }
    while (!ready) sched_yield();
    memset(samples, 0, sizeof samples);
    for (int i = 0; i < 3000; i++) work();
    for (int i = 0; i < N; i++) {
        uint64_t start = now_ns();
        work();
        samples[i] = now_ns() - start;
    }
    done = 1;
    rc = pthread_join(worker, NULL);
    if (rc) { errno = rc; fail("pthread_join"); }
    qsort(samples, N, sizeof *samples, compare);
    printf("%d,%s,%d,%d,%d,%.3f,%.3f,%.3f,%.3f\n", round,
           probe == peer ? "same" : "separate", probe, peer, N,
           samples[N/2-1]/1e3, samples[99*N/100-1]/1e3,
           samples[999*N/1000-1]/1e3, samples[N-1]/1e3);
    fflush(stdout);
}
static int parse(const char *s, const cpu_set_t *allowed) {
    char *end;
    long n = strtol(s, &end, 10);
    if (end == s || *end || n < 0 || n >= CPU_SETSIZE || !CPU_ISSET(n, allowed)) {
        fprintf(stderr, "Invalid or unavailable CPU %s\n", s); exit(2);
    }
    return (int)n;
}
int main(int argc, char **argv) {
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof allowed, &allowed)) fail("sched_getaffinity");
    int a = -1, b = -1;
    if (argc == 3) { a = parse(argv[1], &allowed); b = parse(argv[2], &allowed); }
    else if (argc == 1) {
        for (int i = 0; i < CPU_SETSIZE; i++)
            if (CPU_ISSET(i, &allowed)) { if (a == -1) a = i; b = i; }
    }
    if (a == b || a < 0 || b < 0) {
        fprintf(stderr, "Need two distinct allowed logical CPUs. Usage: %s [probe_cpu other_cpu]\n", argv[0]);
        return 2;
    }
    puts("trial,placement,probe_cpu,worker_cpu,operations,p50_us,p99_us,p999_us,max_us");
    trial(a,b,1); trial(a,a,2); trial(a,a,3); trial(a,b,4);
    return 0;
}
