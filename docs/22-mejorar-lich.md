# Cómo mejorar Lich (aunque no sepas programar en Lich)

Esta guía es para ti si quieres que Lich crezca —nuevas funciones, mejores
mensajes, más plataformas— sin tener que dominar primero el lenguaje ni los
compiladores. Lich está diseñado para eso:

* El **compilador** está en Python (el lenguaje más fácil de leer que existe).
* La **librería estándar** y los **frameworks** están en Lich (se parece a Python).
* El **runtime** está en C, pero es pequeño y está comentado.
* Hay una **batería de pruebas** que te avisa si algo se rompe.
* Hay un **sistema de versiones** que guarda cada mejora y permite volver atrás.

Y, sobre todo: puedes trabajar **con un asistente de IA** (como Claude)
dándole las instrucciones listas para copiar de esta guía.

---

## 1. El mapa del proyecto (en palabras simples)

```
Lich/
├── compiler/              ← EL TRADUCTOR (Python): convierte .lich en C
│   ├── lich.py            ← la orden `lich`
│   └── lichc/
│       ├── lexer.py       ← 1. corta el texto en "palabras" (tokens)
│       ├── parser.py      ← 2. entiende la gramática (if, fn, struct...)
│       ├── nodes.py       ← lista de "piezas" del lenguaje (el árbol)
│       ├── ltypes.py      ← los tipos (i32, str, listas...)
│       ├── codegen.py     ← 3. comprueba tipos y escribe el C  ← el más grande
│       ├── toolchain.py   ← llama a GCC/Clang/Zig
│       ├── cli.py         ← comandos: run, build, new, test...
│       ├── project.py     ← lich.toml, plantillas de proyectos, paquetes
│       ├── formatter.py   ← `lich fmt`
│       ├── errors.py      ← cómo se muestran los errores
│       ├── explain.py     ← catálogo de códigos de error (lich explain)
│       └── tooling.py     ← repl, watch, doc, tokens/ast
├── runtime/               ← EL MOTOR (C): lo que usa todo programa al ejecutarse
│   ├── lich_rt.h / .c     ← textos, listas, mapas, archivos, tiempo...
│   ├── lich_canvas.c      ← ventana, dibujo, teclado (para `game`)
│   └── lich_net.c         ← red (para `web`)
├── std/                   ← LA LIBRERÍA ESTÁNDAR (Lich): math, game, ui, web...
├── tests/                 ← PRUEBAS: programas con su salida esperada
├── examples/              ← EJEMPLOS que deben compilar siempre
├── docs/                  ← DOCUMENTACIÓN (Markdown) → web con tools/build_docs.lich
├── editors/vscode/        ← extensión para VS Code
├── installer/             ← instalador gráfico de Windows
├── tools/                 ← utilidades: pruebas, versiones, propuestas, docs
├── VERSION                ← número de versión actual
└── ROADMAP.md             ← qué viene después
```

El viaje de un programa:

```
hola.lich → lexer.py → parser.py → codegen.py → hola.c → GCC → hola.exe
                                       ↑
                     usa std/*.lich y runtime/*.c
```

---

## 2. El ciclo de una mejora (5 pasos)

### Paso 1 — Escribe la idea (una "propuesta")

```
lich run tools/lep.lich -- "Bucles con paso decimal"
```

Crea `docs/evolucion/LEP-00XX-bucles-con-paso-decimal.md` con una plantilla:
qué problema resuelve, cómo se escribiría en Lich, ejemplos. No hace falta
saber programar: describe lo que quieres **como usuario**.

### Paso 2 — Pide la implementación a la IA

Abre una sesión con Claude en la carpeta de Lich y pega (rellenando los corchetes):

> Estás trabajando en el lenguaje de programación Lich (carpeta actual).
> Lee `docs/22-mejorar-lich.md`, `docs/23-como-funciona.md` y la propuesta `docs/evolucion/[ARCHIVO].md`.
> Implementa la propuesta siguiendo la arquitectura existente
> (lexer → parser → codegen → runtime). Requisitos:
> 1. Añade un programa de prueba en `tests/` que use la nueva función. La
>    primera ejecución de `lich run tools/run_tests.lich` guarda su salida en
>    `tests/<nombre>.out`: revisa que esa salida sea la correcta.
> 2. Si es un error nuevo, añade un caso en `tests/errores/`.
> 3. Documenta la función en el archivo adecuado de `docs/`.
> 4. Si cambia la sintaxis, actualiza también la gramática de `editors/tree-sitter-lich`
>    y `compiler/lich/lexer.lich` (y ejecuta `tools/selfhost.lich` y `tools/build_grammar.lich`).
> 5. Ejecuta `lich run tools/run_tests.lich` y no termines hasta que todo pase.
> Explícame al final, en palabras sencillas, qué cambiaste.

### Paso 3 — Comprueba que nada se rompió

```
lich run tools/run_tests.lich
```

Debe terminar en `N correctas, 0 fallidas`. Esta orden compila y ejecuta
todos los programas de prueba, verifica los mensajes de error, compila todos
los ejemplos y ejecuta las pruebas de la librería estándar.

### Paso 4 — Pruébalo tú

```
python compiler/lich.py run tests/tu_prueba.lich
```

### Paso 5 — Publica una versión nueva

```
lich run tools/release.lich -- build              # 0.1.0 Alpha.0 → 0.1.0 Alpha.1  (otra compilación)
lich run tools/release.lich -- channel beta       # 0.1.0 Alpha.1 → 0.1.0 Beta.0   (sube de madurez)
lich run tools/release.lich -- channel stable     # → 0.1.0 Stable.0
lich run tools/release.lich -- patch              # 0.1.0 → 0.1.1  (sólo arreglos)
lich run tools/release.lich -- minor              # 0.1.x → 0.2.0  (funciones nuevas)
lich run tools/release.lich -- major              # → 1.0.0        (cambios incompatibles)
```

Los canales (Canary, Pre-alpha, Alpha, Beta, RC, Stable, LTS, EOL) se explican
en [docs/27-versiones-y-canales.md](27-versiones-y-canales.md).

`tools/release.lich` ejecuta las pruebas, sube el número de versión en todos los
sitios, mueve el "Sin publicar" del CHANGELOG a la versión nueva con fecha,
guarda una instantánea en git (con la etiqueta `v0.2.0`) y reconstruye el
instalador y la web de documentación.

**¿Algo salió mal?** Vuelve a la versión anterior:

```
git checkout v0.1.0          # ver el estado de esa versión
git reset --hard v0.1.0      # volver definitivamente (¡borra los cambios!)
```

---

## 3. Recetas que puedes hacer tú mismo (sin IA)

### Cambiar un mensaje de error o una pista
Busca el texto en `compiler/lichc/` (por ejemplo, con el buscador de VS Code
"perderías decimales") y edita la frase entre comillas. Ejecuta las pruebas.
Para mejorar la explicación larga de `lich explain`, edita su entrada en
`compiler/lichc/explain.py` (título, explicación, ejemplo incorrecto y correcto).

### Ver qué hace el compilador con tu código
`lich tokens archivo.lich`, `lich ast archivo.lich` y `lich emit archivo.lich`
muestran cada etapa. Lee [docs/23-como-funciona.md](23-como-funciona.md).

### Cambiar los colores de las aplicaciones de escritorio
`std/ui.lich`, función `theme()`: cada `game.rgb(r, g, b)` es un color
(rojo, verde, azul de 0 a 255).

### Añadir colores o teclas al framework de juegos
`std/game.lich`: copia una línea como `const PINK: u32 = 0xFF7AC6FF` y cambia
el nombre y el valor (`0xRRGGBBAA` en hexadecimal).

### Añadir una función a la librería estándar
Copia el patrón de cualquier módulo de `std/`. Por ejemplo, en `std/math.lich`:

```lich
## Media de dos números.
fn media(a: f64, b: f64) -> f64 => (a + b) / 2
```

y añade una prueba al final del mismo archivo:

```lich
test "media"
    assert(media(2, 4) == 3)
```

### Crear un módulo nuevo
Crea `std/colores.lich` con tus funciones: ya puedes usar `use colores` en
cualquier programa.

### Añadir una plantilla de proyecto
`compiler/lichc/project.py`: copia una de las plantillas (texto entre
`'''`), dale un nombre y añádelo a `TEMPLATES` y al diccionario de `create()`.

### Integrar una biblioteca de C
Sigue la receta de [docs/11-interop-c.md](11-interop-c.md): sólo hay que
escribir declaraciones `extern fn` copiando la firma de la cabecera `.h`.

---

## 4. Instrucciones para la IA según el tipo de mejora

Copia la que necesites (añade siempre el "Paso 2" de arriba):

**Nueva función integrada o método** (por ejemplo `lista.suma()`):
> Añade el método `sum()` a las listas numéricas de Lich. Los métodos de
> listas están en `Compiler.list_method` de `compiler/lichc/codegen.py`; si
> hace falta código C, añádelo a `runtime/lich_rt.c` y su declaración a
> `runtime/lich_rt.h`.

**Nueva sintaxis** (por ejemplo `unless`):
> Añade la sentencia `unless condición` (equivale a `if not condición`).
> Necesita cambios en `lexer.py` (palabra clave), `parser.py` (método `stmt`),
> `nodes.py` si hace falta un nodo nuevo, y `codegen.py` (método `s_...`).
> Añade el resaltado en `editors/vscode/syntaxes/lich.tmLanguage.json`.

**Nuevo módulo del framework** (por ejemplo, gamepads):
> Añade soporte de mandos al módulo `game`: implementa la lectura con XInput
> en `runtime/lich_canvas.c` y expón funciones en `std/game.lich`
> (`gamepad_button`, `gamepad_axis`). Añade un ejemplo en `examples/`.

**Nueva plataforma**:
> Implementa el backend de `runtime/lich_canvas.c` para Linux usando X11 +
> GLX manteniendo exactamente la misma API pública (`lich_cv_*`).

**Optimización**:
> Haz un perfil de `examples/benchmark/bench.lich`, inspecciona el C generado
> con `lich build --emit-c` y propone optimizaciones del generador de código
> sin cambiar el comportamiento (las pruebas deben seguir pasando).

---

## 5. Reglas de oro

1. **Nunca publiques una versión con pruebas fallando.** `tools/release.lich` no te dejará.
2. **Una mejora = una propuesta + una prueba + una línea en el CHANGELOG.**
3. **No rompas programas existentes** en versiones `minor`/`patch`. Si es
   inevitable, es una versión `major` y se explica en el CHANGELOG.
4. **Pide siempre a la IA que explique** qué cambió: así aprendes cada vez más.
5. **Guarda versiones a menudo** (git): siempre podrás volver atrás.

## 6. Glosario mínimo

| Palabra | Significado |
|---|---|
| **Token** | una "palabra" del código: `fn`, `x`, `+`, `"hola"` |
| **Parser** | la parte que entiende la gramática y construye el árbol |
| **AST** (árbol) | representación del programa como piezas anidadas |
| **Codegen** | la parte que escribe el C equivalente |
| **Runtime** | código C que todo programa lleva consigo (listas, textos...) |
| **Pánico** | error durante la ejecución que detiene el programa |
| **SemVer** | versiones `MAYOR.MENOR.PARCHE` |
| **LEP** | *Lich Enhancement Proposal*: documento de propuesta de mejora |
