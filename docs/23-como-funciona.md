# Cómo funciona Lich por dentro

Este capítulo sigue a un programa real por todas las etapas del compilador.
Puedes reproducir cada paso tú mismo con las órdenes `lich tokens`,
`lich ast` y `lich emit`.

```lich
fn doble(x: i32) -> i32 => x * 2

fn main()
    let n = doble(21)
    print("Resultado: {n}")
```

## Vista general

```
 programa.lich
     │  1. LEXER         compiler/lichc/lexer.py      texto  → tokens
     ▼
 tokens
     │  2. PARSER        compiler/lichc/parser.py     tokens → árbol (AST)
     ▼
 AST (nodes.py)
     │  3. CODEGEN       compiler/lichc/codegen.py    comprueba tipos y escribe C
     │     + módulos importados (std/*.lich) en una sola pasada
     ▼
 programa.c  ─────────┐
                      │  4. TOOLCHAIN   compiler/lichc/toolchain.py
 runtime/*.c (caché) ─┤     llama a GCC / Clang / Zig
                      ▼
               programa.exe  (código máquina nativo)
```

Todo lo coordina `compiler/lichc/cli.py` (la orden `lich`).

## 1. Lexer: de texto a tokens

El lexer recorre el texto carácter a carácter y lo agrupa en **tokens**:
palabras clave, nombres, números, textos y operadores. También convierte la
indentación en tokens `indent`/`dedent` (así el parser ve los bloques como si
tuvieran llaves invisibles).

```
lich tokens programa.lich
```

```
     1:1   kw       fn
     1:4   name     doble
     1:9   op       (
     1:10  name     x
     1:11  op       :
     1:13  name     i32
     ...
     4:1   indent   4          ← empieza el bloque de main
     4:5   kw       let
     ...
     5:11  str      ['Resultado: ', {n}]    ← un texto con una interpolación
     6:1   dedent   0          ← termina el bloque
```

Detalles interesantes:

* Dentro de `( )`, `[ ]` y `{ }` los saltos de línea se ignoran, por eso
  puedes partir listas y llamadas en varias líneas.
* Un texto con `{...}` se guarda como trozos: texto literal + expresiones a
  interpolar (con su formato, como `{x:.2}`).
* Cada token recuerda su **línea y columna**: así los errores señalan el
  lugar exacto.

## 2. Parser: de tokens a árbol

El parser es *descendente recursivo*: hay una función por cada regla de la
gramática (`fn_decl`, `if_stmt`, `expr`, `primary`...). Las expresiones se
analizan por niveles de precedencia (`or` → `and` → comparaciones → `+` →
`*` → unarios → llamadas), así `1 + 2 * 3` queda como `1 + (2 * 3)`.

```
lich ast programa.lich
```

```
FnDecl name='doble'
  params:
    Param name='x'   type: TName ['i32']
  ret: TName ['i32']
  body:
    Return
      value: Binary op='*'
        left: Name name='x'
        right: Int value=2
FnDecl name='main'
  body:
    Let name='n', mutable=False
      value: Call   fn: Name 'doble'   args: Int 21
    ExprStmt
      expr: Call   fn: Name 'print'   args: Str ['Resultado: ', Name 'n']
```

Cada tipo de nodo está definido en `nodes.py` con una línea:
`Binary = node("Binary", "op left right")`.

## 3. Codegen: tipos y C

Es la parte más grande (`codegen.py`). Trabaja en fases:

1. **Cargar módulos**: sigue los `use` y analiza cada archivo una vez.
2. **Declarar**: registra structs, enums, funciones y globales de todos los
   módulos (por eso el orden de las declaraciones no importa).
3. **Resolver**: calcula los campos de cada struct, los valores de los enums
   y las firmas de las funciones.
4. **Generar**: recorre cada función. Para cada expresión, el método
   `expr()` devuelve **dos cosas**: el código C y el tipo Lich. Así comprueba
   los tipos y genera código a la vez:

```
x_Binary(x * 2)
   ├── expr(x) → ("l_x", i32)
   ├── expr(2) → ("2", entero sin tipo)
   ├── unify_num(i32, entero) → i32
   └── devuelve ("(l_x * 2)", i32)
```

Si los tipos no encajan, `coerce()` lanza un error con código (`E0201`...) y
una pista. Los errores de distintas funciones se acumulan (hasta 12) para
mostrarlos todos de una vez.

5. **Ensamblar**: escribe el archivo C final en orden: tipos, globales,
   prototipos, funciones auxiliares, funciones y `main`.

```
lich emit programa.lich
```

```c
#include "lich_rt.h"
static int32_t main__doble(int32_t l_x);
static void main__main(void);

static int32_t main__doble(int32_t l_x) {
    LICH_FRAME("doble");                 // traza de llamadas (sólo en debug)
    return (l_x * 2);
}
static void main__main(void) {
    LICH_FRAME("main");
    int32_t l_n = main__doble(21);
    (lich_sb_begin(), lich_sb_lit("Resultado: ", 11), lich_sb_i64((int64_t)(l_n)), lich_sb_print(1, 0));
}
int main(int argc, char** argv) {
    lich_rt_init(argc, argv);
    lich_init_globals();
    main__main();
    lich_rt_exit();
    return 0;
}
```

Convenciones del C generado:

| Lich | C |
|---|---|
| función `doble` del módulo `main` | `main__doble` |
| método `Vec2.len` del módulo `math` | `math__Vec2__len` |
| variable local `n` | `l_n` |
| variable global `record` | `g_main__record` |
| `str` | `lich_str` (puntero, longitud, propiedad) |
| `[T]` | `lich_list` |
| `x.method()` sobre un valor | `Tipo__method(&x)` |

Además el código lleva directivas `#line 4 "programa.lich"`: por eso los
errores de ejecución y los depuradores (gdb) muestran **tu archivo .lich**, no
el C.

### Memoria de los textos

* Los literales son estáticos (`LICH_S("...")`).
* Los textos intermedios (interpolación, `+`, `upper()`...) se crean en un
  **arena temporal**: reservar memoria es sólo sumar un número.
* Al guardar un texto en una variable, campo o lista se hace una copia propia
  (`lich_str_own`); al salir del bloque, la variable la libera
  (`lich_str_drop`).
* Al empezar cada vuelta de un bucle que crea textos, el arena vuelve a la
  marca del comienzo de la función (`lich_temp_restore`): lo intermedio de la
  vuelta anterior se recicla sin coste.

### Funciones auxiliares generadas

Para `print` de structs/listas, `map`/`filter`, `sort_by`, `assert_eq`...
el generador crea pequeñas funciones C a medida del tipo (por ejemplo
`lich_fmt_l_i64` para imprimir una `[i64]`). Es la misma idea que las
"plantillas" de C++: código especializado y rápido para cada tipo.

## 4. Toolchain: de C a ejecutable

`toolchain.py` busca un compilador de C (`gcc`, `clang`, `zig cc`, `tcc` o
`LICH_CC`) y lo llama con las opciones del modo:

| Modo | Opciones |
|---|---|
| `lich run` (debug) | `-O1 -DLICH_TRACE` (trazas de pila, división comprobada) |
| `--release` | `-O3` (+ `-static` en Windows) |
| `--native` | `-march=native` |
| `--no-bounds` | `-DLICH_NO_BOUNDS` |

El runtime (`runtime/*.c`) se compila **una vez** y se guarda en
`~/.lich/cache/obj`. Cada programa compilado se guarda en
`~/.lich/cache/build/<huella>`: si el código no cambió, no se recompila.

## 5. El runtime

| Archivo | Contenido |
|---|---|
| `lich_rt.h/.c` | textos, listas, mapas, arena temporal, impresión, pánicos y trazas, archivos, tiempo, azar |
| `lich_extra.c` | hash, base64, fechas, procesos, terminal, hilos, rutas |
| `lich_canvas.c` | ventana Win32 + OpenGL, entrada, mandos, texto (atlas de glifos), imágenes, 3D, diálogos |
| `lich_png.h` | decodificador PNG + inflate propios |
| `lich_audio.c` | mezclador de audio (waveOut) |
| `lich_net.c` | sockets TCP/UDP |

Las listas son `{datos, longitud, capacidad, tamaño_elemento}` y crecen
duplicando su capacidad. Los mapas usan direccionamiento abierto con sondeo
lineal y hash FNV-1a. Todo el estado temporal es **por hilo** (thread-local),
así los hilos no se pisan.

## 6. Los errores

* `errors.py` dibuja cada error con el fragmento de código y la columna.
* `explain.py` asigna un código a cada mensaje (`E0101`, `E0201`...) y
  guarda la explicación larga que muestra `lich explain`.
* En ejecución, `LICH_FRAME`/`LICH_LN` mantienen una pila de llamadas ligera
  y `lich_panic` la imprime; los fallos de memoria y división se capturan
  con manejadores de señales.

## Lich escrito en Lich (autohospedaje)

El objetivo a largo plazo es que el compilador esté escrito en Lich. Se avanza por
fases, comprobando cada una contra la versión en Python antes de sustituirla:

| Fase | Estado |
|---|---|
| Herramientas del proyecto (docs, pruebas, empaquetado, logo, gramática, versiones) | **hecho**: todas en Lich |
| Lanzador `lich.exe` (elige la versión instalada) | **hecho**: `installer/launcher/main.lich` |
| 1. Lexer | **hecho**: `compiler/lich/lexer.lich`, idéntico token a token (`tools/selfhost.lich`) |
| 2. Parser | siguiente: mismo método, comparando árboles con `lich ast` |
| 3. Comprobación de tipos y generación de C | después del parser |

Mientras tanto, el compilador «de referencia» sigue en Python (`compiler/lichc`).
Las partes de rendimiento crítico están en C (`runtime/`): el motor de regex, el
codificador PNG, el acceso a bases de datos, Vulkan y OpenGL.


## ¿Dónde toco para...?

| Quiero... | Archivo |
|---|---|
| una palabra clave o sintaxis nueva | `lexer.py` → `parser.py` → `nodes.py` → `codegen.py` |
| un método nuevo de listas/textos/números | `codegen.py` (`list_method`, `str_method`, `num_method`) + `runtime/lich_rt.c` |
| una función nativa nueva | `runtime/lich_extra.c` + declaración en `lich_rt.h` + módulo en `std/` |
| un módulo de la librería | `std/<nombre>.lich` (en Lich) |
| un error más claro | el texto en `codegen.py` + su entrada en `explain.py` |
| un comando de la terminal | `cli.py` (y `tooling.py` si es grande) |

Lee también [Cómo mejorar Lich](22-mejorar-lich.md).
