/* Banco de pruebas de rendimiento: la versión en C (mismo algoritmo que bench.lich). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
#else
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
#endif

static int64_t fib(int64_t n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

static int64_t criba(int64_t n) {
    char* es = malloc(n + 1); memset(es, 1, n + 1);
    int64_t c = 0;
    for (int64_t i = 2; i <= n; i++) if (es[i]) { c++; for (int64_t j = i * i; j <= n; j += i) es[j] = 0; }
    free(es); return c;
}

static double floats(int64_t n) { double s = 0; for (int64_t i = 0; i < n; i++) s += i * 0.5; return s; }

static int64_t textos(int64_t n) {
    size_t cap = 1 << 16, len = 0; char* buf = malloc(cap);
    for (int64_t i = 0; i < n; i++) {
        char tmp[32]; int k = snprintf(tmp, sizeof tmp, i ? ",%lld" : "%lld", (long long)i);
        if (len + k + 1 > cap) { cap *= 2; buf = realloc(buf, cap); }
        memcpy(buf + len, tmp, k); len += k;
    }
    free(buf); return (int64_t)len;
}

/* tabla hash de direccionamiento abierto (lo que un programador de C tendría que escribir) */
typedef struct { int64_t k, v; int used; } slot;
static int64_t mapa(int64_t n) {
    size_t cap = 1; while (cap < (size_t)n * 2) cap <<= 1;
    slot* t = calloc(cap, sizeof(slot));
    for (int64_t i = 0; i < n; i++) {
        int64_t k = (i * 7) % 1000003; size_t h = (size_t)(k * 0x9E3779B97F4A7C15ull) & (cap - 1);
        while (t[h].used && t[h].k != k) h = (h + 1) & (cap - 1);
        t[h].k = k; t[h].v = i; t[h].used = 1;
    }
    int64_t s = 0;
    for (int64_t i = 0; i < n; i++) {
        int64_t k = (i * 7) % 1000003; size_t h = (size_t)(k * 0x9E3779B97F4A7C15ull) & (cap - 1);
        while (t[h].used && t[h].k != k) h = (h + 1) & (cap - 1);
        if (t[h].used) s += t[h].v;
    }
    free(t); return s;
}

static int cmp(const void* a, const void* b) { int64_t x = *(const int64_t*)a, y = *(const int64_t*)b; return (x > y) - (x < y); }
static int64_t ordenar(int64_t n) {
    int64_t* xs = malloc(n * sizeof(int64_t)); int64_t x = 42;
    for (int64_t i = 0; i < n; i++) { x = (x * 1103515245 + 12345) & 0x7FFFFFFF; xs[i] = x; }
    qsort(xs, n, sizeof(int64_t), cmp);
    int64_t r = xs[n / 2]; free(xs); return r;
}

int main(void) {
    double t = now(); int64_t a = fib(32); printf("fib=%.3f;%lld\n", (now() - t) * 1000, (long long)a);
    t = now(); int64_t b = criba(5000000); printf("criba=%.3f;%lld\n", (now() - t) * 1000, (long long)b);
    t = now(); double c = floats(20000000); printf("floats=%.3f;%.0f\n", (now() - t) * 1000, c);
    t = now(); int64_t d = textos(300000); printf("textos=%.3f;%lld\n", (now() - t) * 1000, (long long)d);
    t = now(); int64_t e = mapa(500000); printf("mapa=%.3f;%lld\n", (now() - t) * 1000, (long long)e);
    t = now(); int64_t f = ordenar(1000000); printf("ordenar=%.3f;%lld\n", (now() - t) * 1000, (long long)f);
    return 0;
}
