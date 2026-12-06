/* Biblioteca de C de ejemplo que Lich usar? directamente. */
#include <stdint.h>

int64_t factorial_c(int64_t n) { return n <= 1 ? 1 : n * factorial_c(n - 1); }

typedef struct { float x, y; } Punto;
float distancia2(Punto a, Punto b) { float dx = a.x - b.x, dy = a.y - b.y; return dx * dx + dy * dy; }

void invertir(int32_t* datos, int64_t n) {
    for (int64_t i = 0, j = n - 1; i < j; i++, j--) { int32_t t = datos[i]; datos[i] = datos[j]; datos[j] = t; }
}
