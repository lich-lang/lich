# Funciones únicas de Lich

Cosas que en otros lenguajes necesitan bibliotecas, clases auxiliares o
varias líneas, y que en Lich son parte del lenguaje.

## Unidades en los números

```lich
time.wait(500ms)                 # 0.5 segundos
let duracion = 1.5min            # 90.0 segundos
let giro = 90deg                 # 1.5707… radianes
let opacidad = 75%               # 0.75
let limite = 4mb                 # 4194304 bytes
```

| Unidad | Significa | Se convierte en |
|---|---|---|
| `ms` `s` `min` `h` | tiempo | segundos (decimal) |
| `deg` `rad` | ángulo | radianes (decimal) |
| `%` | porcentaje | fracción (`50%` → `0.5`) |
| `kb` `mb` `gb` | tamaño | bytes (entero, base 1024) |

Se acabaron los "¿esto estaba en milisegundos o en segundos?": todo el tiempo
se expresa en segundos y la unidad lo deja claro.

## Temporizadores sin variables: `every` y `after`

```lich
while game.running()
    every 2s => enemigos.push(nuevo_enemigo())     # cada 2 segundos
    every 250ms
        parpadeo = not parpadeo
    after 3s => mostrar_titulo = false             # una sola vez, 3 s después
    ...
```

Funcionan en cualquier bucle (juegos, servidores, programas de consola) sin
declarar contadores ni guardar marcas de tiempo.

Con una ventana de `game` abierta usan el **tiempo del juego**: se paran con
`game.pause(true)` y van más despacio con `game.time_scale(0.5)`. Sin ventana usan
el reloj real.

## `in`: ¿está dentro?

```lich
if edad in 13..18 => print("adolescente")
if tecla in "aeiou" => print("vocal")
if "admin" in roles => permitir()
if nombre not in invitados => rechazar()
if clave in mapa => usar(mapa[clave])
```

Funciona con rangos (`a..b`, `a..=b`), listas, textos (subtexto o carácter) y
mapas (claves).

## Tubería `|>`

```lich
let resultado = datos |> limpiar |> ordenar |> tomar(10)
# equivale a: tomar(ordenar(limpiar(datos)), 10)
```

El valor de la izquierda se pasa como **primer argumento** de la función de
la derecha. Ideal para procesar datos paso a paso, de izquierda a derecha.

## `repeat` y `swap`

```lich
repeat 3 => print("¡hip!")
repeat n
    disparar()

swap a, b            # intercambia dos variables, campos o elementos
swap lista[0], lista[i]
```

## `dbg`: depurar sin romper el código

`dbg(expresión)` muestra el archivo, la línea, la expresión, su valor y su tipo,
y **devuelve el valor**, así que se puede meter en medio de cualquier cálculo:

```lich
let total = dbg(precio * cantidad) + envio
# [dbg] tienda.lich:12  precio * cantidad = 59.97  (f64)
```

## `tweak`: cambiar valores con el programa en marcha

```lich
use game

tweak VELOCIDAD = 300
tweak GRAVEDAD = 1500.0

fn main()
    game.open(800, 600, "tweak")
    var y = 0.0
    var vy = 0.0
    while game.running()
        let dt = game.dt()
        vy += GRAVEDAD * dt
        y += vy * dt
        if y > 560
            y = 560
            vy = -VELOCIDAD * 2
        game.clear(game.DARK)
        game.circle(400, y, 20, game.CYAN)
        game.present()
```

Ejecuta con `lich run`, **edita el número en el archivo y guarda**: el juego
cambia al instante, sin recompilar ni reiniciar. Ideal para ajustar
velocidades, colores o tiempos mientras juegas. En `--release` el valor queda
fijo y no cuesta nada.

## `auto`: memoria automática con seguridad

```lich
fn cargar() -> [str]
    auto lineas = fs.read_lines("datos.txt")
    auto mapa = json.parse(texto)          # structs con free() también
    ...
    return lineas                          # return la MUEVE: no se libera
```

Al salir del bloque, Lich libera las variables `auto` (listas, mapas,
punteros y structs con `free()`). Y lo comprueba al compilar: si intentas
copiar un valor `auto` a otro sitio (que acabaría liberado dos veces), da un
error claro y te sugiere `.clone()` o `return`.

## `bench`: medir el rendimiento integrado

```lich
bench "ordenar 10 000 números"
    var xs: [i64] = []
    for i in 0..10_000 => xs.push((i * 7919) % 10_000)
    xs.sort()
    xs.free()
```

```
lich bench
  ordenar 10 000 números          412.311 µs/iter   mejor 401.050 µs · 1224 iteraciones
```

Se compila en modo release, repite cada bloque ~0,5 s y muestra la media y
el mejor tiempo.

## Atributos de control

```lich
@inline
fn cuadrado(x: f32) -> f32 => x * x

@hot
@unchecked
fn mezclar_pixeles(buf: [u32], n: i64)
    for i in 0..n => buf[i] = buf[i] | 0xFF    # sin comprobar índices: máxima velocidad

@cold
fn informe_de_error(msg: str) => log.error(msg)

@export
fn sumar(a: i64, b: i64) -> i64 => a + b     # visible desde C, C++, C#, Python...
```

| Atributo | Efecto |
|---|---|
| `@inline` / `@noinline` | fuerza o impide copiar la función donde se llama |
| `@hot` / `@cold` | optimiza para las funciones muy usadas / casi nunca usadas |
| `@unchecked` | sin comprobación de índices dentro de la función |
| `@export` | nombre C sin adornos; se exporta en `lich build --lib` |

## Bibliotecas para otros lenguajes

```
lich build --lib matematicas.lich
  → matematicas.dll  +  matematicas.h   (2 funciones exportadas)
```

Con `@export` y `--lib`, cualquier programa en C, C++, C#, Rust, Go, Python
(ctypes) o Node (ffi) puede usar código escrito en Lich.

## Y además...

* **`main` con argumentos con tipo**: tu programa entiende `--opciones`, valida tipos
  y genera `--help` solo. Ver [Lich moderno](41-lenguaje-moderno.md).
* **`embed("archivo")`**: incrusta archivos en el ejecutable al compilar.
* **Contratos** `requires` / `ensures` que no cuestan nada en `--release`.
* **JSON automático** de cualquier tipo con `to_json` / `from_json`.
* **Cadenas de métodos** en varias líneas empezando por `.metodo(`.
* **Shaders de GPU escritos en Lich** con el módulo `spirv`, sin Vulkan SDK.
* **Texto con cualquier alfabeto** en ventanas (`game`, `ui`, `app`): griego,
  cirílico, símbolos, chino, japonés o coreano, con fuentes de respaldo automáticas.
