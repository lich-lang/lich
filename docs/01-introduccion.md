# Introducción

**Lich** es un lenguaje de programación de propósito general pensado para
videojuegos, motores gráficos, aplicaciones de escritorio, servidores web y
programas de consola. Su lema resume su objetivo:

> **Hermoso como Python, rápido como C.**

```lich
use game

fn main()
    game.open(800, 600, "Mi primer juego")
    var x: f32 = 400
    while game.running()
        if game.key_down(game.KEY_RIGHT) => x += 300 * game.dt()
        game.clear(game.DARK)
        game.circle(x, 300, 40, game.PINK)
        game.present()
    game.close()
```

## Filosofía

1. **Legible primero.** Bloques por indentación, sin llaves ni punto y coma,
   palabras clave en inglés cortas (`fn`, `let`, `var`, `if`, `for`, `match`).
2. **Rápido de verdad.** Lich compila a C11 y de ahí a código máquina nativo
   con GCC, Clang o Zig. No hay intérprete, máquina virtual ni recolector de
   basura: el rendimiento es el de C (ver [Rendimiento](19-rendimiento.md)).
3. **Bajo nivel cuando lo necesitas.** Punteros, memoria manual, structs con
   la misma forma que en C, llamada directa a cualquier biblioteca de C.
4. **Alto nivel cuando no.** Texto con interpolación, listas y mapas
   integrados, métodos, sobrecarga de operadores, módulos, pruebas integradas.
5. **Baterías incluidas.** Frameworks oficiales para juegos 2D (`game`),
   interfaces de escritorio (`ui`), gráficos 3D (`gfx`) y web (`web`).
6. **Errores que enseñan.** Cada error indica archivo, línea, columna, el
   código señalado y una pista en español.

## Cómo funciona

```
 tu_programa.lich ──► compilador de Lich ──► programa.c ──► GCC / Clang / Zig ──► programa.exe
                    (análisis, tipos,                     (optimización
                     generación de C)                      -O1 / -O3)
```

Lich es, técnicamente, **un lenguaje que usa C como lenguaje intermedio**
(igual que Nim, Vala o las primeras versiones de C++). Esto le da tres
superpoderes:

* **Rendimiento de C** sin esfuerzo: los mejores optimizadores del mundo
  (GCC/Clang) trabajan sobre tu código.
* **Portabilidad**: si existe un compilador de C para una plataforma
  (Windows, Linux, macOS, Android, iOS, WebAssembly, consolas, microcontroladores),
  el código de Lich puede llegar a ella.
* **Acceso a todo el ecosistema de C**: SDL, raylib, SQLite, OpenGL, Vulkan,
  bibliotecas del sistema... se usan directamente con `extern`.

Todo el programa (tu código + la librería estándar) se genera en **un solo
archivo C**, así el compilador de C puede optimizar entre módulos (*inlining*
global).

## Comparación rápida

| | Lich | Python | C | C++ | Rust |
|---|---|---|---|---|---|
| Sintaxis | indentación, limpia | indentación | llaves | llaves, compleja | llaves, compleja |
| Velocidad | nativa (≈ C) | 30–100× más lenta | nativa | nativa | nativa |
| Tipos | estáticos con inferencia | dinámicos | estáticos | estáticos | estáticos con inferencia |
| Memoria | automática para textos, manual para el resto | recolector | manual | RAII | dueño/préstamo |
| Curva de aprendizaje | suave | suave | media | alta | alta |
| Usar bibliotecas de C | directo (`extern`) | con envoltorios | directo | directo | con `unsafe` |

## Lo que hace única a Lich

* Números con unidades: `2s`, `500ms`, `90deg`, `50%`, `4mb`.
* Temporizadores sin variables: `every 2s => ...`, `after 3s => ...`.
* `tweak`: cambia valores en el código **con el programa en marcha**.
* `in` para rangos, listas, textos y mapas; tubería `|>`; `repeat`; `swap`; `dbg()`.
* Memoria a tu elección: manual, `auto` por variable o todo el proyecto en automático.
* `bench` integrado y atributos de control (`@inline`, `@hot`, `@unchecked`, `@export`).
* Bibliotecas nativas para otros lenguajes con `lich build --lib`, con envoltorios
  listos para Python, C# y C++.
* Se escribe con **cualquier teclado**: `//`, `list(...)`, `map(a => b)`, `List<T>`,
  `$nombre`, `then`… ([Escribir con cualquier teclado](29-teclado-facil.md)).

Ver [Funciones únicas](25-funciones-unicas.md).

## Qué incluye

* **Lenguaje:** tipos de 8 a 64 bits, `bool`, `str`, listas, mapas, arreglos,
  punteros, funciones como valores, `struct`, `enum`, **clases con herencia,
  interfaces, `init`/`deinit`, `private`, `super`, `is`/`as`**, `match`, rangos,
  lambdas, interpolación con formato, unidades, temporizadores…
* **Librería estándar:** más de 35 módulos: matemáticas, archivos, red, texto, JSON,
  CSV, hilos, tiempo, terminal, **datos (`data`, `stats`, `store`)**, Python…
* **Frameworks:** juegos 2D (`game`, `scene`), interfaces (`ui`, `app`), 3D (`gfx`),
  **Vulkan**, web (`web`), física, sprites, partículas, tilemaps.
* **Herramientas:** `lich` (compilar, probar, formatear, paquetes, versiones,
  entornos virtuales…), **extensión de VS Code**, **gramática tree-sitter** para otros editores,
  guía paso a paso con ejercicios, consola REPL, documentación sin conexión, errores explicados.
* **Plataformas:** Windows x64 y ARM64; compilación cruzada a Linux, macOS y
  WebAssembly.

Consulta la [hoja de ruta](../ROADMAP.md) para ver lo que viene.
