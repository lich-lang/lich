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

## Juegos 2D: `bench_juego`

`tools/bench_juego.lich` mide lo que importa en un juego: cuánto tarda cada fotograma.
Tiene seis escenas reproducibles (semilla fija y paso de simulación fijo de 1/60 s), que
se ejecutan solas en una ventana de 1280x720 sin vsync y se cierran al terminar:

| Escena | Qué dibuja o calcula | Módulos |
|---|---|---|
| a) sprites | 10 000 imágenes de 16x16 moviéndose y rebotando | `game` |
| b) rectángulos | 50 000 rectángulos de colores | `game` |
| c) textos | 5 000 textos cortos | `game` |
| d) partículas | 20 000 partículas vivas, siempre repuestas | `particles` |
| e) colisiones | 5 000 cuerpos que chocan entre sí (todos contra todos) | `physics` |
| f) mapa | 500x500 casillas de 16 px con la cámara recorriendo el mapa | `tilemap` |

Cada escena se calienta 30 fotogramas, mide los 300 siguientes y se repite 3 veces en
procesos separados; la tabla muestra la vuelta mediana. **Peor (p99)** es el tiempo que
sólo supera el 1 % de los fotogramas: si es mucho mayor que la media, el juego da
tirones aunque los FPS medios sean buenos. **Memoria** es el máximo de RAM física que
usó el proceso (incluye lo que reserva el controlador de vídeo).

**Ahora (0.2.0, con el renderizador por lotes):**

<!-- juego:inicio -->
| Escena | FPS | Tiempo medio | Peor (p99) | Memoria (pico) | Reservas/fotograma |
|---|---|---|---|---|---|
| a) 10 000 sprites en movimiento | **1590** | 0.63 ms | 1.47 ms | 75 MB | 0.0 |
| b) 50 000 rectángulos | **1084** | 0.92 ms | 1.29 ms | 77 MB | 0.0 |
| c) 5 000 textos | **1225** | 0.82 ms | 1.05 ms | 88 MB | 0.0 |
| d) 20 000 partículas | **553** | 1.81 ms | 2.31 ms | 144 MB | 0.0 |
| e) 5 000 cuerpos colisionando | **312** | 3.20 ms | 3.69 ms | 56 MB | 0.0 |
| f) mapa 500x500 con cámara móvil | **2926** | 0.34 ms | 0.46 ms | 54 MB | 0.0 |
| g) mundo: 2 000 cuerpos con gravedad, rampas y plataformas | **148** | 6.76 ms | 9.56 ms | 170 MB | 0.0 |
| h) 5 000 personajes animados (12 fotogramas, fundido) | **932** | 1.07 ms | 2.41 ms | 93 MB | 36.7 |
| i) 1 000 cuerpos que giran y un puente de 40 bisagras | **265** | 3.77 ms | 5.31 ms | 91 MB | 0.0 |

*Equipo: ARMv8 (64-bit) Family 8 Model 1 Revision 201, Qualcomm Technologies Inc · GPU: Qualcomm(R) Adreno(TM) X1-45 GPU · ventana 1280x720 sin vsync · release, ARM64 nativo · 300 fotogramas tras 30 de calentamiento, mediana de 3 vueltas.*
<!-- juego:fin -->

**Antes y después** (FPS, misma máquina y mismas escenas):

| Escena | 0.1.1 (modo inmediato) | Fase 1 (lotes + atlas + recorte) | Fase 2 (círculos y letras más baratos) | Fase 5 | 0.2.0 final | Mejora total |
|---|---|---|---|---|---|---|
| a) 10 000 sprites | 73 | 1 419 – 1 959 | 1 637 | 1 533 – 1 930 | 2 041 | ×20 – ×28 |
| b) 50 000 rectángulos | 172 | 1 043 – 1 074 | 1 023 | 989 – 1 053 | 1 007 | ×6 |
| c) 5 000 textos | 136 | 429 – 509 | 1 080 | 1 102 – 1 131 | 1 110 | ×8 |
| d) 20 000 partículas | 40 | 215 | 546 | 530 | 511 | ×13 |
| e) 5 000 cuerpos colisionando | 91 | 95 | 95 | 323 – 341 | 294 – 298 \* | ×3,2 – ×3,7 (y ahora con rebotes de verdad) |
| f) mapa 500x500 con cámara | 32 | 2 494 – 2 542 | 1 414 – 3 553 | 2 457 – 2 556 | 2 934 | ×77 – ×91 |
| g) mundo: 2 000 cuerpos con gravedad | — | — | — | 157 – 160 | 138 – 152 \* | escena nueva |
| h) 5 000 personajes animados | — | — | — | — | 515 → 729 – 766 | escena nueva (`anim` sin reservas) |
| i) 1 000 cuerpos que giran y 40 bisagras | — | — | — | — | 254 – 270 | escena nueva (física con giros, sin reservas) |

\* Las escenas de física dependen sólo de la CPU. En la medida final había otro
programa usando mucha CPU en segundo plano; sin cambios en `physics` desde la Fase 6
(cuando la g) llegó a 184 FPS), la bajada se debe a la carga del equipo. Conviene
repetirlas con el equipo en reposo.

La escena h) se añadió al cerrar 0.2.0: antes de optimizar `anim` daba 515 FPS y
7 594 reservas de memoria por fotograma; tras precalcular los tiempos de cada animación
y buscar el fotograma con una búsqueda binaria, 729 – 766 FPS y unas 40 reservas (las
de los cambios de animación del propio banco).

La escena e) hasta la Fase 4 comprobaba a mano todas las parejas (12,5 millones por
fotograma) y no separaba los cuerpos; desde la Fase 5 usa `physics.World`, con rejilla
espacial, choques resueltos con rebote y paredes. La g) mide el mundo completo:
gravedad, apilado, rampas y plataformas de un solo sentido.

Con tiempos por debajo de 1 ms los FPS varían mucho entre ejecuciones (el controlador
y el ahorro de energía de la GPU pesan más que el propio dibujo): por eso se dan
rangos. La meta de la Fase 1 era dibujar al menos 5 veces más sprites por fotograma;
con 10 000 sprites el fotograma pasa de 13,8 ms a 0,5–0,7 ms. En la Fase 2 el
perfilador señaló dos cosas: los círculos calculaban senos y cosenos en cada vértice
(ahora usan una tabla: el dibujo de 20 000 partículas pasa de 4,3 a 1,2 ms de CPU) y
cada letra pintaba un cuadro tan ancho como la letra más ancha (ahora, su avance:
la GPU pinta la mitad de píxeles con el mismo resultado). Las comprobaciones de índice
cuestan un 16 % en el bucle de colisiones todos contra todos; no se han quitado porque
la rejilla espacial de la Fase 5 eliminará ese bucle. La columna **Reservas/fotograma**
es 0 en todas las escenas salvo la h), donde vienen de los cambios de animación que hace el
propio banco, no de `anim`.

Línea base de 0.1.1 completa (antes del renderizador por lotes):

| Escena | FPS | Tiempo medio | Peor (p99) | Memoria (pico) |
|---|---|---|---|---|
| a) 10 000 sprites en movimiento | 73 | 13.8 ms | 14.2 ms | 104 MB |
| b) 50 000 rectángulos | 172 | 5.82 ms | 6.14 ms | 108 MB |
| c) 5 000 textos | 136 | 7.36 ms | 7.95 ms | 110 MB |
| d) 20 000 partículas | 40 | 25.3 ms | 27.5 ms | 129 MB |
| e) 5 000 cuerpos colisionando | 91 | 11.0 ms | 11.3 ms | 91 MB |
| f) mapa 500x500 con cámara móvil | 32 | 30.8 ms | 31.5 ms | 161 MB |

```powershell
lich run tools/bench_juego.lich                     # muestra la tabla
lich run tools/bench_juego.lich -- --docs           # y actualiza este capítulo
lich run tools/bench_juego.lich -- --solo mapa      # una sola escena
```

Para medir tu propio juego usa `game.fps()`, `game.dt()` y `os.memory_used()`:

```lich
use game
use os

fn main()
    game.open(640, 360, "Medir")
    while game.running()
        game.clear(game.BLACK)
        let mb = os.memory_used() as f64 / 1mb
        game.text("{game.fps()} FPS · {game.dt() * 1000:.2} ms · {mb:.0} MB", 10, 10, 16, game.WHITE)
        game.present()
    game.close()
```

## Cómo dibuja `game`

* **Por lotes.** Cada figura (rectángulo, círculo, sprite, letra) se convierte en
  triángulos que se guardan en memoria; se envían a la GPU todos juntos con una sola
  orden. El lote sólo se cierra al cambiar de textura, al usar la cámara, al limpiar la
  pantalla, al dibujar en 3D o con OpenGL directo (`gfx`), y en `game.present()`. Si el
  controlador ofrece buffers de vértices (OpenGL 1.5) se usan; si no, se usan arreglos de
  vértices de OpenGL 1.1 (`LICH_GL_NO_VBO=1` fuerza este camino, para probar).
* **Atlas automático.** Las imágenes de hasta 1024x1024 y las letras se colocan juntas en
  páginas de 2048x2048. Así sprites distintos, textos y figuras comparten textura y van
  en el mismo lote. Las imágenes con `smooth(true)` van a páginas con filtrado suave.
* **Sin límites fijos.** Puedes cargar tantas imágenes y usar tantos tamaños de letra
  como quieras (antes: 1023 y 24).
* **Recorte.** Lo que queda entero fuera de la pantalla o de la cámara no se envía.
  `tilemap` ni siquiera recorre las casillas que no se ven.

Para ver lo que cuesta dibujar cada fotograma:

```lich
use game

fn main()
    game.open(640, 360, "Contadores")
    while game.running()
        game.clear(game.DARK)
        for i in 0..2000 => game.rect((i % 80) as f64 * 10, (i / 80) as f64 * 10, 8, 8, game.CYAN)
        game.text("{game.draw_calls()} lotes · {game.vertices()} vértices · {game.texture_switches()} cambios de textura · {game.culled()} recortadas", 10, 330, 14, game.WHITE)
        game.present()
    game.close()
```

Los contadores son del fotograma anterior y sólo existen en el backend de Windows (con
raylib devuelven -1). Para recortar tus propios objetos usa `game.visible(x, y, w, h)` o
los bordes `game.view_left()`, `view_top()`, `view_right()` y `view_bottom()`.

## Perfilador integrado: `profile`

`bench_juego` dice cuánto tarda un fotograma; el perfilador dice **en qué se va**. Marca
una zona con `profile.zone("nombre")` y ciérrala con `.end()` (lo más cómodo es `defer`,
que la cierra al salir de la función aunque haya varios `return`):

```lich
use game
use profile

fn actualizar()
    let z = profile.zone("fisica")
    defer z.end()
    var s = 0
    for i in 0..10000 => s += i

fn main()
    game.open(640, 360, "Perfil")
    while game.running()
        actualizar()
        let d = profile.zone("dibujo")
        game.clear(game.DARK)
        game.circle(320, 180, 40, game.CYAN)
        d.end()
        game.draw_profile(10, 10)     # barras con los ms de cada zona
        game.present()
        profile.frame()               # una vez por fotograma (scene.run lo hace solo)
    game.close()
    print(profile.report())
```

`profile.report()` devuelve una tabla como esta:

```text
┌────────┬──────────────┬───────┬─────────────┬──────────┬─────────────────┐
│ zona   │ ms/fotograma │ p99   │ % fotograma │ llamadas │ total           │
├────────┼──────────────┼───────┼─────────────┼──────────┼─────────────────┤
│ fisica │ 0.236        │ 0.432 │ 1.3 %       │ 1.0      │ 28.3 ms (120×)  │
│ dibujo │ 1.214        │ 1.474 │ 6.7 %       │ 1.0      │ 145.7 ms (120×) │
└────────┴──────────────┴───────┴─────────────┴──────────┴─────────────────┘
```

| Función | Qué devuelve |
|---|---|
| `profile.zone(nombre) -> Zone` | empieza a medir; `.end()` termina y suma el tiempo |
| `profile.frame()` | cierra el fotograma actual |
| `profile.ms(nombre)`, `p99_ms`, `last_ms` | ms por fotograma: media y percentil 99 de los últimos 240, y el último |
| `profile.calls(nombre)` | veces por fotograma que se abre la zona |
| `profile.total_ms(nombre)` | total desde el principio (para programas sin fotogramas) |
| `profile.frame_ms()`, `frame_p99_ms()` | duración de un fotograma completo |
| `profile.zones()`, `frames()`, `reset()`, `report()` | lista de zonas, fotogramas contados, borrar todo, tabla |
| `profile.enabled = false` | apaga el perfilador sin quitar las zonas del código |

Las zonas pueden anidarse (la de fuera incluye a la de dentro) y repetirse en un mismo
fotograma (se suman). **Coste**: unos 90 ns por zona abierta y cerrada en un Snapdragon
X (ARM64, release); 2 ns con `profile.enabled = false`. Cien zonas por fotograma son
0,01 ms.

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
