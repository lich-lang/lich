# Interoperabilidad con C

Lich compila a C, así que llamar a C **no tiene coste**: no hay envoltorios
ni conversiones. Esto abre todo el ecosistema: SDL, raylib, SQLite, OpenGL,
Vulkan, OpenAL, Box2D, bibliotecas del sistema operativo...

## Declarar funciones de C

```lich
extern fn puts(s: cstr) -> i32
extern fn printf(fmt: cstr, ...) -> i32        # variádica

fn main()
    puts("hola desde C")
    printf("%d + %d = %d\n", 2, 3, 5)
```

Equivalencias de tipos:

| Lich | C |
|---|---|
| `i8` … `i64`, `u8` … `u64` | `int8_t` … `uint64_t` |
| `f32`, `f64` | `float`, `double` |
| `bool` | `bool` |
| `cstr` | `const char*` |
| `*T` / `*void` | `T*` / `void*` |
| `str` | `lich_str` (struct `{ptr, len, own}`) |
| `[T]` | `lich_list` |
| `fn(A) -> R` | puntero a función `R (*)(A)` |
| `extern struct X` | `struct X` de C |

Un `str` pasado a un parámetro `cstr` se convierte solo (siempre termina en
`\0`). Para el sentido contrario: `texto_c.to_str()` o `x as str`.

## Compilar tu propio código C

```lich
csource "mi_lib.c"            # se compila junto al programa
link "m"                      # enlaza una biblioteca (-lm)
cinclude "<stdio.h>"          # incluye una cabecera
```

* **Sin `cinclude`**, Lich declara cada `extern fn` con su firma, usando un
  alias de símbolo para que jamás choque con otras cabeceras.
* **Con `cinclude`** en el módulo, Lich confía en las cabeceras: las
  funciones `extern` se llaman por su nombre real y los `extern struct` no se
  redefinen (deben existir en la cabecera). Úsalo para bibliotecas con
  cabecera propia, como raylib.

## Structs compartidos

```lich
extern struct Punto       # misma forma que el struct de C
    x: f32
    y: f32

extern fn distancia2(a: Punto, b: Punto) -> f32

print(distancia2(Punto(0, 0), Punto(3, 4)))     # 25.0
```

Un `extern struct` sin campos es *opaco* (sólo se maneja por puntero o se
pasa tal cual).

## Pasar listas a C

```lich
extern fn invertir(datos: *i32, n: i64)

var nums: [i32] = [1, 2, 3, 4, 5]
invertir(nums.ptr, nums.len)
```

## Ejemplo completo

Ver `examples/ffi_c/` (biblioteca C + programa Lich) y `std/raylib.lich`
(integración completa de una biblioteca real).

## Integrar una biblioteca nueva (receta)

1. Instala la biblioteca y su cabecera (por ejemplo con MSYS2:
   `pacman -S mingw-w64-ucrt-x86_64-sqlite3`).
2. Crea `sqlite.lich`:

```lich
cinclude "sqlite3.h"
link "sqlite3"

extern struct sqlite3
extern fn sqlite3_open(path: cstr, db: **sqlite3) -> i32
extern fn sqlite3_exec(db: *sqlite3, sql: cstr, cb: *void, arg: *void, err: **u8) -> i32
extern fn sqlite3_close(db: *sqlite3) -> i32
```

3. `use sqlite` en tu programa. Para compartirla, publícala como paquete.
