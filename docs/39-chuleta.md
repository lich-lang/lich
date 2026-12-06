# Chuleta

Todo Lich en una página. Imprímela o tenla abierta mientras programas.

## Básico

```lich
// comentario   (también # comentario)    ## documentación
let x = 5                  // constante local
var y: float = 2.5         // variable con tipo
const MAX = 100            // constante global
print("x = $x, y = {y:.1}, suma = $(x + y)")
let s = """
    texto de
    varias líneas
    """
```

## Tipos

```lich
// int float str bool · i8..i64 u8..u64 f32 f64
var nums: List<int> = list(1, 2, 3)        // o [1, 2, 3]
var edades: Map<str, int> = map("ana" => 30)   // o {"ana": 30}
var v: Array<f32, 3>                       // o [f32; 3]
let t = 2s + 500ms                         // unidades: s ms min h deg kb mb %
```

## Control

```lich
if a > 0 and not listo
    print("sí")
elif a == 0 => print("cero")
else => print("no")

for i in 0..10 by 2 => print(i)         // 0 2 4 6 8
for x in nums => print(x)
for k, v in edades => print(k, v)
while cond => paso()
loop
    if fin => break
match codigo
    200 => print("ok")
    400..=499 => print("error del cliente")
    _ => print("otro")
repeat 3 => print("hola")
every 1s => print("tic")                 // dentro de un bucle de juego
```

## Funciones

```lich
fn suma(a: int, b: int = 1) -> int => a + b
fn saluda(nombre: str)
    print("Hola $nombre")
let doble = fn(x: int) => x * 2
print(suma(2), suma(2, b: 5), doble(4))
let r = 5 then doble then doble          // 20   (igual que 5 |> doble |> doble)
inline fn rapido(x: int) -> int => x * x // atributos: inline hot cold unchecked export
```

## Structs, clases e interfaces

```lich
struct Vec2                              // valor: se copia
    x, y: float
    op + (self, o: Vec2) -> Vec2 => Vec2(self.x + o.x, self.y + o.y)

interface Forma
    fn area(self) -> float

class Animal                             // objeto: se comparte
    nombre: str
    private edad: int = 0
    init(nombre: str) => self.nombre = nombre
    fn hablar(self) -> str => "..."

class Perro is Animal, Forma
    fn hablar(self) -> str => super.hablar() + "¡Guau!"
    fn area(self) -> float => 1.0

// a is Perro · a as Perro · free(obj) llama a deinit
```

## Colecciones

| Listas | |
|---|---|
| añadir / quitar | `push(x)` `pop()` `insert(i, x)` `remove(i)` `clear()` |
| leer / cambiar | `xs[i]` `get(i)` `set(i, x)` `first()` `last()` `len` `slice(a, b)` |
| buscar | `contains(x)` `index_of(x)` `x in xs` |
| ordenar | `sort()` `reverse()` `sort_by(fn(a, b) => a < b)` |
| transformar | `filter(fn(x) => …)` `map(fn(x) => …)` `any` `all` `count` `find` |
| resumir | `sum()` `min()` `max()` `join(", ")` |

| Mapas | |
|---|---|
| leer / escribir | `m[k]` `m[k] = v` `get(k, defecto)` |
| consultar | `has(k)` `k in m` `len` `keys()` `values()` |
| borrar | `remove(k)` `clear()` |

## Texto

| | |
|---|---|
| transformar | `upper()` `lower()` `trim()` `replace(a, b)` `reverse()` `capitalize()` |
| dividir | `split(",")` `words()` `lines()` `chars()` `s[0..3]` |
| buscar | `contains(x)` `starts_with(x)` `ends_with(x)` `find(x)` `count(x)` |
| convertir | `to_int()` `to_float()` `is_number()` · número → `.to_str()` |
| formatos | `"{n:>5}"` `"{n:03}"` `"{n:x}"` `"{f:.2}"` |

## Módulos y proyectos

```lich
use math                 // math.sqrt(2)
use vulkan as vk         // con alias
from math use sqrt, PI   // nombres sueltos
```

```powershell
lich new app -t game ; lich run ; lich build --release ; lich test ; lich fmt
lich add nombre https://github.com/... ; lich env create ; lich use 0.2
```

## Librería estándar (resumen)

| | |
|---|---|
| `game` `ui` `gfx` `vulkan` `scene` `app` | juegos, interfaces, 3D, GPU, frameworks |
| `sprite` `tween` `particles` `physics` `tilemap` | juegos 2D |
| `data` `stats` `store` `csv` `json` | datos |
| `web` `net` | servidores y redes |
| `fs` `path` `io` `os` `process` `term` `cli` `log` | sistema y terminal |
| `text` `encoding` `hash` `datetime` `time` `rand` `math` `thread` `mem` | utilidades |
| `python` | usar Python desde Lich |

## Novedades en una línea

```lich fragmento
let n = jugador?.arma?.nombre ?? "manos"          // valores que pueden faltar
fn raiz(x: f64) -> f64                              // contratos
    requires x >= 0, "x negativo"
prop area -> f64 => self.w * self.h                 // propiedad calculada
fn area(self) -> f64                                // método abstracto (sin cuerpo)
let texto = to_json(usuario)                        // JSON automático
let u = from_json(Usuario, texto)
fn main(archivo: str, veces: int = 1)               // argumentos de la línea de órdenes
let datos = embed("datos.csv")                      // archivo dentro del .exe
let t = s
    .trim()                                         // cadena en varias líneas
    .upper()
regex.replace(r"\d+", texto, "#")                   // expresiones regulares
image.load("foto.png").resize(64, 64).save("mini.png")
vk.circle(x, y, 20, vk.rgba(255, 0, 0, 128))        // formas suavizadas en Vulkan
```


## Errores frecuentes

| Mensaje | Arreglo |
|---|---|
| `E0001` indentación | usa 4 espacios por nivel |
| `E0101` no está definido | revisa el nombre (te sugiere el correcto) |
| `E0201` tipos incompatibles | convierte: `.to_str()`, `.to_int()`, `as float` |
| `E0202` perderías decimales | `x as int` |
| `E0601` es privado | usa un método público de la clase |
| `E0602` interfaz incompleta | añade el método que pide |

Más: `lich explain <código>`.
