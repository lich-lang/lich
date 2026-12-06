"""Banco de pruebas de rendimiento: la versión en Python (mismo algoritmo que bench.lich)."""
import time


def fib(n):
    return n if n < 2 else fib(n - 1) + fib(n - 2)


def criba(n):
    es = bytearray([1]) * (n + 1)
    c = 0
    for i in range(2, n + 1):
        if es[i]:
            c += 1
            for j in range(i * i, n + 1, i):
                es[j] = 0
    return c


def floats(n):
    s = 0.0
    for i in range(n):
        s += i * 0.5
    return s


def textos(n):
    return len(",".join(str(i) for i in range(n)))


def mapa(n):
    m = {}
    for i in range(n):
        m[(i * 7) % 1000003] = i
    return sum(m.get((i * 7) % 1000003, 0) for i in range(n))


def ordenar(n):
    xs, x = [], 42
    for _ in range(n):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        xs.append(x)
    xs.sort()
    return xs[n // 2]


for nombre, fn, arg in (("fib", fib, 32), ("criba", criba, 5_000_000), ("floats", floats, 20_000_000),
                        ("textos", textos, 300_000), ("mapa", mapa, 500_000), ("ordenar", ordenar, 1_000_000)):
    t = time.perf_counter()
    r = fn(arg)
    print(f"{nombre}={(time.perf_counter() - t) * 1000:.3f};{r:.0f}" if isinstance(r, float) else f"{nombre}={(time.perf_counter() - t) * 1000:.3f};{r}")
