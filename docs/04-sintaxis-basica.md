# Sintaxis básica

## Indentación y líneas

* Los bloques se definen con **indentación** (4 espacios recomendados).
* Cada sentencia ocupa una línea; no hay `;`.
* Dentro de `( )`, `[ ]` y `{ }` puedes partir líneas libremente.
* Una barra invertida `\` al final une la línea con la siguiente.
* Un bloque de **una sola sentencia** puede ir en la misma línea tras `=>`:

```lich
if vida <= 0 => print("Has perdido")
for i in 0..3 => print(i)
fn doble(x: i32) -> i32 => x * 2
```

## Comentarios

```lich
# comentario de una línea
// también así (más cómodo en teclados latinos)
## comentario de documentación (describe la declaración de abajo)
let x = 5   # también al final de una línea
```

> **Consejo:** todos los símbolos difíciles de teclear tienen alternativa con letras:
> `list(1, 2)`, `map("a" => 1)`, `List<int>`, `"Hola $nombre"`, `x then f`… Ver
> [Escribir con cualquier teclado](29-teclado-facil.md).

## Variables

```lich
let nombre = "Ana"        # inmutable: no se puede reasignar
var puntos = 0            # mutable
puntos += 10

var vida: i32 = 100       # con tipo explícito
var objetivo: *Enemigo = nil
var pendientes: [str] = []
```

* `let` → constante local. Intentar cambiarla es un error de compilación.
* `var` → variable. Si no tiene valor inicial, necesita tipo y empieza en cero
  (`0`, `false`, `""`, lista vacía, `nil`...).
* Puedes *sombrear* (volver a declarar) un nombre en un bloque interior.

### Constantes y variables globales

Fuera de las funciones:

```lich
const MAX_ENEMIGOS = 64
const TITULO = "Mi juego"
var record = 0             # global mutable del módulo
let INICIO = time.now()    # global inmutable, calculada al arrancar
```

## Tipos primitivos

| Tipo | Descripción | Ejemplo |
|---|---|---|
| `i8` `i16` `i32` `i64` | enteros con signo | `let x: i32 = -5` |
| `u8` `u16` `u32` `u64` | enteros sin signo | `let b: u8 = 255` |
| `f32` `f64` | decimales (simple / doble precisión) | `let v: f32 = 1.5` |
| `bool` | `true` / `false` | `let listo = true` |
| `str` | texto UTF-8 inmutable | `let s = "hola"` |
| `cstr` | texto de C (`const char*`) para interoperar | `extern fn puts(s: cstr)` |

Alias cómodos: `int` = `i64`, `uint` = `u64`, `float` = `f64`, `byte` = `u8`,
`usize` = `u64`, `isize` = `i64`.

### Literales

```lich
let decimal = 1_000_000     # guiones bajos para legibilidad
let hex = 0xFF
let binario = 0b1010_0101
let octal = 0o755
let real = 3.14
let cientifico = 6.022e23
let letra = 'A'             # carácter ASCII: es un número u8 (65)
```

### Constantes sin tipo

Un literal numérico se adapta al tipo que lo rodea:

```lich
var x: f32 = 2       # 2 se vuelve 2.0 (f32)
let y = x * 3        # y es f32
let z = 7            # sin contexto: int (i64)
let w = 0.5          # sin contexto: f64
```

### Conversiones

Las conversiones que **no pierden información** son automáticas (entero →
decimal, entero pequeño → grande). Las demás se piden con `as`:

```lich
let n: i64 = 10
let f: f64 = n            # automático
let k = 3.9 as i32        # 3  (explícito: pierde decimales)
let b = 300 as u8         # 44 (se recorta a 8 bits)
let codigo = Color.Rojo as i32
```

Texto ↔ número:

```lich
let s = 42.to_str()            # "42"
let t = "{3.14159:.2}"         # "3.14"
let n = "123".to_int()         # 123
let r = "2.5".to_float()       # 2.5
```

## Operadores

De menor a mayor precedencia:

| Operadores | Significado |
|---|---|
| `a if cond else b` | expresión condicional |
| `or` | o lógico (cortocircuito) |
| `and` | y lógico (cortocircuito) |
| `not` | negación lógica |
| `==` `!=` `<` `>` `<=` `>=` | comparación (no se encadenan) |
| `\|` | o de bits |
| `^` | xor de bits |
| `&` | y de bits |
| `<<` `>>` | desplazamiento de bits |
| `+` `-` | suma, resta, concatenación de texto |
| `*` `/` `%` | producto, división, resto (`%` también en decimales) |
| `as` | conversión de tipo |
| `-x` `~x` `&x` `*p` | negativo, complemento, dirección, desreferencia |
| `**` | potencia (`2 ** 10` = 1024) |
| `f(x)` `a[i]` `a.b` | llamada, índice, campo/método |

Asignación: `=`, `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`, `>>=`, `**=`.

> La división entre enteros es entera: `7 / 2` es `3`. Usa `7.0 / 2` o
> `x as f64 / 2` para obtener `3.5`.

## Texto (`str`)

```lich
let nombre = "Lich"
let saludo = "Hola, " + nombre               # concatenación
let msg = "Hola, {nombre}! 2 + 2 = {2 + 2}"  # interpolación
let corto = "Hola, $nombre: tienes $(2 + 2) mensajes"   # interpolación con $
let multilinea = """
    Varias líneas;
    la indentación común se elimina.
    """
let ruta = r"C:\sin\escapes\{ni interpolación}"   # texto crudo
```

Escapes: `\n` `\t` `\r` `\0` `\\` `\"` `\'` `\e` `\xHH` `\u{1F600}` y `{{` / `}}`
para llaves literales.

**¿Cuándo interpola `{`?** Sólo si lo que sigue parece una expresión (una
letra, un número, `(`, `-`, `[`, `"`...). Así puedes escribir JSON y CSS tal
cual, sin escapar nada:

```lich
let json = "{\"nombre\": \"{nombre}\", \"edad\": {edad}}"   # sólo {nombre} y {edad} interpolan
let css = "body { color: red }"                             # { seguido de espacio: literal
let plantilla = r"<h1>{{titulo}}</h1>"                      # texto crudo: nada interpola
```

### Formato en la interpolación

`{expresión:formato}`:

| Formato | Resultado | Ejemplo |
|---|---|---|
| `.N` | N decimales | `{pi:.2}` → `3.14` |
| `>N` | alinear a la derecha en N caracteres | `{n:>5}` → `   42` |
| `<N` | alinear a la izquierda | `{s:<8}` → `Ana     ` |
| `0N` | rellenar con ceros | `{n:03}` → `007` |
| `x` / `X` | hexadecimal | `{255:x}` → `ff` |
| `b` | binario | `{5:b}` → `101` |

Cualquier valor se puede interpolar: números, `bool`, enums, structs, listas y
mapas se muestran automáticamente (`Vec2(x: 1.0, y: 2.0)`, `[1, 2, 3]`...).

### Métodos de texto

| Método | Devuelve |
|---|---|
| `s.len` | número de bytes |
| `s[i]` | byte `u8` en la posición `i` |
| `s[a..b]`, `s[a..]`, `s[..b]` | sub-texto (sin copiar) |
| `upper()` `lower()` `trim()` | texto transformado |
| `contains(x)` `starts_with(x)` `ends_with(x)` | `bool` |
| `find(x)` | posición o `-1` |
| `replace(a, b)` | texto con reemplazos |
| `repeat(n)` / `s * n` | texto repetido |
| `split(sep)` / `lines()` | `[str]` (libérala con `.free()`) |
| `to_int()` `to_float()` `is_number()` | conversión |
| `is_empty()` | `bool` |
| `slice(a, b)` | igual que `s[a..b]` |
| `words()` / `chars()` | palabras / caracteres (UTF-8) como `[str]` |
| `count(x)` / `last_find(x)` | apariciones / última posición |
| `reverse()` / `capitalize()` | invertido / primera letra en mayúscula |
| `pad_left(n)` `pad_right(n)` `center(n)` | rellena hasta `n` caracteres (2º argumento: relleno) |
| `trim_start()` `trim_end()` | quita espacios de un lado |
| `remove_prefix(p)` `remove_suffix(s)` | quita un prefijo/sufijo si existe |
| `char_count()` | número de caracteres (no bytes) |
| `is_alpha()` `is_digit()` `is_space()` `is_upper()` `is_lower()` | comprobaciones |
| `matches(patrón)` | comodines: `"foto.png".matches("*.png")` |

`upper()` y `lower()` entienden las letras acentuadas: `"canción".upper()` → `CANCIÓN`.

### Métodos de números

```lich
let x = -7.5
print(x.abs(), x.floor(), x.round(), 16.0.sqrt(), 2.pow(10), 15.clamp(0, 10), 7.max(9))
```

`abs` `sqrt` `floor` `ceil` `round` `pow(e)` `min(o)` `max(o)` `clamp(a, b)`
`sign` `sin` `cos` `tan` `exp` `log` `to_int` `to_float` `to_str` `to_char`.

Comparación con `==`, `!=`, `<`, `>` (orden alfabético por bytes).

## Funciones integradas

| Función | Descripción |
|---|---|
| `print(a, b, ...)` | imprime separado por espacios y salto de línea |
| `write(...)` | igual pero sin salto de línea |
| `eprint(...)` | imprime en la salida de errores |
| `assert(cond)` / `assert(cond, msg)` | detiene el programa si `cond` es falsa |
| `assert_eq(obtenido, esperado)` | como assert, mostrando ambos valores si difieren |
| `todo()` | marca código sin terminar (se detiene si se ejecuta) |
| `panic(msg)` | detiene el programa con un mensaje |
| `min(a, b)` `max(a, b)` `abs(x)` `clamp(x, lo, hi)` | numéricas genéricas |
| `len(x)` | longitud de texto, lista, mapa o arreglo |
| `chr(código)` | texto con ese carácter Unicode |
| `sizeof(T)` | bytes que ocupa un tipo |
| `free(p)` | libera un puntero creado con `new` |
