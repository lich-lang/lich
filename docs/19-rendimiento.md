# Rendimiento

## Medidas reales

`examples/benchmark/` tiene **el mismo programa en cinco lenguajes** (Lich, C, C#,
JavaScript y Python): seis pruebas que cubren llamadas a funciones, listas y bucles,
cálculo numérico, textos y memoria, mapas y ordenación, con los mismos tamaños y el
mismo generador pseudoaleatorio. La herramienta `tools/benchmarks.lich` (escrita en
Lich) compila cada versión, ejecuta cada una 3 veces, se queda con el mejor tiempo y
**comprueba que todos los lenguajes calculan exactamente lo mismo** antes de comparar.

<!-- bench:inicio -->
| Prueba | Lich | C | C# | JavaScript | Python |
|---|---|---|---|---|---|
| fib(32) recursivo (llamadas a funciones) | **6.94 ms** | 6.86 ms | 26.6 ms | 28.1 ms | 286 ms |
| criba de primos hasta 5 M (listas y bucles) | **37.5 ms** | 19.5 ms | 104 ms | 31.5 ms | 1947 ms |
| suma de 20 M decimales (cálculo numérico) | **20.4 ms** | 20.4 ms | 68.7 ms | 21.0 ms | 4295 ms |
| 300 000 números a texto unidos (textos y memoria) | **42.1 ms** | 20.6 ms | 84.7 ms | 44.6 ms | 133 ms |
| 500 000 inserciones y búsquedas (mapas / diccionarios) | **80.9 ms** | 14.8 ms | 50.8 ms | 108 ms | 398 ms |
| ordenar 1 M enteros pseudoaleatorios | **125 ms** | 122 ms | 84.0 ms | 145 ms | 988 ms |
| **Total** | **313 ms** | **204 ms** | **418 ms** | **378 ms** | **8048 ms** |
| Veces más lento que C | ×1.53 | ×1.00 | ×2.05 | ×1.85 | ×39.38 |

*Equipo: ARMv8 (64-bit) Family 8 Model 1 Revision 201, Qualcomm Technologies Inc · Lich: release, ARM64 nativo · C: -O2, ARM64 nativo · C#: .NET Framework 4, JIT · JavaScript: Node.js (V8, JIT) · Python: CPython.*
<!-- bench:fin -->

**Cómo leerlo:**

* **Lich rinde como C en código numérico y de llamadas** (fib, decimales, ordenación):
  compila a C, así que el procesador ejecuta prácticamente lo mismo.
* En **listas, textos y mapas** Lich hace trabajo extra que C no hace: comprueba cada
  índice (un error de índice en Lich es un mensaje claro, no memoria corrupta), crece
  las listas de forma automática y sus mapas sirven para cualquier tipo de clave. Aun
  así queda por delante de C# y JavaScript en el total.
* **Python es entre 10 y 200 veces más lento** según la prueba (en esta máquina corre
  emulado como x64, lo que le resta algo; nativo seguiría estando muy por detrás).
* JavaScript y C# compilan «al vuelo» (JIT): rinden bien en bucles largos, pero pagan
  el arranque de su máquina virtual y la recolección de basura.

Repite las medidas en tu equipo:

```powershell
lich run tools/benchmarks.lich                 # muestra la tabla
lich run tools/benchmarks.lich -- --docs       # y actualiza este capítulo
```

## Por qué es rápido

* Se compila a C y después a código máquina optimizado (`-O2`/`-O3`, o nativo de
  ARM64 con Zig).
* Todo el programa está en una sola unidad de traducción: el compilador de C
  puede *inlinear* funciones de cualquier módulo.
* Sin recolector de basura ni conteo de referencias.
* Structs por valor, listas contiguas, mapas con direccionamiento abierto.
* Textos temporales en un arena (reservar = sumar un número).
* Operaciones de listas (`push`, índice) son *inline*.

## ¿Por qué a veces tarda unos segundos en arrancar?

Compilar con Lich + GCC lleva ≈0,5 s. Si algunas ejecuciones tardan 5 s, es
el **antivirus de Windows** analizando cada `.exe` nuevo antes de abrirlo.
Si te molesta, puedes añadir la carpeta de caché de Lich
(`%USERPROFILE%\.lich\cache`) y tus carpetas `build` a las exclusiones de
Seguridad de Windows (*Protección contra virus y amenazas → Exclusiones*).
Hazlo sólo con carpetas tuyas en las que confíes.

Cuando el código no cambia, `lich run` reutiliza el ejecutable anterior.

## Consejos

1. Compila con `--release` (y `--native` si el programa sólo correrá en tu
   equipo).
2. Usa `reserve(n)` si sabes cuántos elementos tendrá una lista.
3. Prefiere `f32` en gráficos y juegos (la mitad de memoria que `f64`).
4. Los structs pequeños se pasan por valor sin problema; para los grandes
   (más de ~64 bytes) en funciones muy llamadas, pasa un puntero.
5. En bucles críticos y ya probados, `--no-bounds` quita las comprobaciones
   de índices.
6. Mide con `time.start()` (cronómetro) o con bloques `bench` antes de optimizar.
