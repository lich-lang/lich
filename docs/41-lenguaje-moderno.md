# Lich moderno: lo que te ahorra trabajo

Este capítulo reúne las funciones que hacen que Lich se escriba rápido y sin
sorpresas: valores que pueden faltar, contratos, propiedades, clases abstractas,
JSON automático, programas de línea de órdenes, archivos incrustados y cadenas de
métodos en varias líneas.

## Valores que pueden faltar: `?.` y `??`

Un objeto (una `class`) puede valer `nil`. En vez de escribir `if x != nil` cada vez:

* `a?.b` lee `b` sólo si `a` existe; si `a` es `nil` da el valor «vacío» del tipo
  (`nil`, `0`, `""` o `false`) en lugar de detener el programa.
* `a ?? b` vale `a` si tiene valor (no es `nil` ni un texto vacío); si no, `b`.

```lich
class Arma
    nombre: str
    danio: int

class Jugador
    nombre: str
    arma: Arma = nil

fn main()
    let ana = Jugador("Ana")
    let luis = Jugador("Luis", arma: Arma("Espada", 7))
    print(ana.arma?.nombre ?? "manos")       // manos
    print(luis.arma?.nombre ?? "manos")      // Espada
    print(ana.arma?.danio)                   // 0
```

> **Consejo:** `??` combina muy bien con datos que vienen de fuera:
> `let nombre = os.env("USUARIO") ?? "invitado"`.

## Contratos: `requires` y `ensures`

Al principio de una función puedes declarar qué debe cumplirse al entrar
(`requires`) y qué garantiza al salir (`ensures`, donde `result` es el valor
devuelto). En `lich run` (modo debug) se comprueban y, si fallan, el programa se
detiene con un mensaje que dice qué condición falló y dónde. En `--release` no
cuestan nada: desaparecen.

```lich
fn dividir(a: int, b: int) -> int
    requires b != 0, "el divisor no puede ser cero"
    ensures result * b <= a
    return a / b

fn main()
    print(dividir(10, 3))
```

## Propiedades calculadas: `prop`

Un valor que se calcula pero se usa como si fuera un campo (sin paréntesis):

```lich
struct Rect
    ancho, alto: f64
    prop area -> f64 => self.ancho * self.alto
    prop es_cuadrado -> bool => self.ancho == self.alto

fn main()
    let r = Rect(3, 4)
    print(r.area, r.es_cuadrado)     // 12 false
```

Las propiedades son de sólo lectura: `r.area = 5` es un error de compilación con una
explicación.

## Clases y métodos abstractos

Un método sin cuerpo en una clase es **abstracto**: las clases hijas deben
escribirlo. Si una hija lo olvida, el compilador lo dice.

```lich
class Forma
    fn area(self) -> f64                         // abstracto
    prop descripcion -> str => "forma de área {self.area():.1}"

class Circulo is Forma
    r: f64
    fn area(self) -> f64 => 3.14159 * self.r * self.r

fn main()
    let c = Circulo(2)
    print(c.descripcion)
```

## JSON automático

`to_json(valor)` convierte cualquier struct, clase, lista, mapa o enum en JSON, y
`from_json(Tipo, texto)` hace lo contrario, sin escribir código de conversión:

```lich
enum Rol
    Admin
    Invitado

struct Usuario
    nombre: str
    edad: int
    rol: Rol = Rol.Invitado
    etiquetas: List<str>

fn main()
    var u = Usuario("Ana", 31, Rol.Admin)
    u.etiquetas.push("vip")
    let texto = to_json(u)
    print(texto)        // {"nombre": "Ana", "edad": 31, "rol": "Admin", "etiquetas": ["vip"]}
    let otra = from_json(Usuario, texto)
    print(otra.nombre, otra.rol)
    let numeros = from_json(List<int>, "[1, 2, 3]")
    print(numeros)
```

Los campos que faltan en el JSON toman su valor por defecto; los que sobran se ignoran.

## Programas de línea de órdenes en una línea: `main` con argumentos

Si `main` recibe parámetros, Lich analiza la línea de órdenes por ti: argumentos
en orden, opciones `--nombre valor`, banderas `--algo`/`--no-algo`, valores por
defecto, comprobación de tipos, mensajes de error y `--help` automáticos. El
comentario `##` de encima de `main` es la descripción de la ayuda.

```lich
## Saluda a alguien varias veces.
fn main(nombre: str, veces: int = 1, gritar: bool = false, resto: [str] = [])
    for i in 0..veces
        print(("HOLA" if gritar else "Hola") + ", " + nombre)
    if not resto.is_empty() => print("y también:", resto)
```

```text
> saluda Ana --veces 2 --gritar
HOLA, Ana
HOLA, Ana

> saluda --help
Uso: saluda.exe <nombre> [--veces N] [--gritar] [resto...]

Saluda a alguien varias veces.

Argumentos:
  nombre             texto            (obligatorio)
  veces              entero           (por defecto: 1)
  gritar             sí/no            (por defecto: no)
  resto              lista de textos
  --help                              muestra esta ayuda

> saluda Ana --veces tres
error: 'veces' debe ser un número entero (se recibió 'tres')
```

Tipos admitidos: `str`, enteros, decimales, `bool` y, como último parámetro, `[str]`
para recoger el resto. Los guiones bajos se escriben con guion: `max_lineas` →
`--max-lineas`.

## Archivos dentro del ejecutable: `embed`

`embed("ruta")` lee un archivo **al compilar** y lo guarda dentro del programa como
un `str` (sirve para texto y para datos binarios). Así puedes repartir un solo
`.exe` con sus plantillas, datos o imágenes:

```lich fragmento
fn main()
    let ayuda = embed("../../LICENSE")       // ruta relativa a este .lich
    print(ayuda.lines()[0])
```

> **Nota:** si el archivo no existe, el error aparece al compilar (con la ruta que
> se buscó), nunca en casa del usuario.

## Cadenas de métodos en varias líneas

Una línea que empieza por `.método(` continúa la expresión de la línea anterior.
Ideal para transformar datos paso a paso:

```lich
fn main()
    let titulo = "  hola, mundo  "
        .trim()
        .replace("mundo", "Lich")
        .upper()
    print(titulo)          // HOLA, LICH
```

Además, una línea que **termina** en un operador (`+`, `=`, `,`, `and`, `or`,
`??`, `|>`...) continúa en la siguiente, y dentro de `( )`, `[ ]` y `{ }` puedes
partir las líneas como quieras.

## Llaves en los textos

En un texto, `{expresión}` y `$nombre` insertan valores. Una llave que no empieza
una expresión se queda tal cual, así que JSON y CSS se escriben sin escapar:
`"body { color: red }"`. Si necesitas una llave literal en un caso dudoso, usa `\{`
y `\}` (o `{{` y `}}`), y `\$` para un `$` literal. Los textos crudos `r"..."` no
interpretan nada.

## Encadenar funciones con `then`

`datos then limpiar then guardar` es lo mismo que `guardar(limpiar(datos))`, pero se
lee en el orden en que ocurre. `|>` es un sinónimo.

```lich
fn doble(x: int) -> int => x * 2
fn mas_uno(x: int) -> int => x + 1

fn main()
    print(5 then doble then mas_uno)     // 11
```
