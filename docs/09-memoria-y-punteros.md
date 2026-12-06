# Memoria y punteros

Lich no tiene recolector de basura: la memoria se gestiona de forma
predecible y sin pausas, como en C, pero con ayudas para que sea cómodo.

## Resumen

| Qué | Quién la gestiona |
|---|---|
| Números, `bool`, enums, structs, arreglos fijos | automática (viven en la pila o dentro de otro valor) |
| **Textos (`str`)** | **automática** (ver abajo) |
| Listas `[T]` y mapas `{K: V}` | tú: llama a `.free()` (o usa `defer`) |
| Punteros creados con `new` | tú: llama a `free(p)` |

## Textos: automáticos

Los textos intermedios (interpolación, concatenación, `upper()`, etc.) se
crean en un **arena temporal** extremadamente rápido. Cuando guardas un texto
en un lugar con nombre (variable, campo, lista, mapa, global), Lich hace una
copia propia; cuando la variable sale de su bloque, la libera. El arena
temporal se recicla automáticamente en cada vuelta de cada bucle.

Resultado: puedes escribir `game.text("Puntos: {p}", ...)` 60 veces por
segundo durante horas sin fugas ni pausas.

```lich
fn main()
    var log = ""
    for i in 0..1_000_000
        let linea = "evento {i}"     # temporal → copia propia → liberada al final de la vuelta
        if i % 250_000 == 0 => log += linea + "\n"
    print(log)
```

> Límite conocido (v0.1): si **reasignas** muchas veces un campo `str` de un
> struct, el texto anterior no se libera. Ver [ROADMAP](../ROADMAP.md).

## Listas y mapas: tres formas

1. **Manual**: `.free()` cuando ya no la necesites (o `defer xs.free()`).
2. **`auto`**: `auto xs = [1, 2, 3]` se libera sola al salir del bloque; `return xs` la entrega a quien llama. El compilador impide copiarla a otro sitio sin `.clone()`.
3. **Proyecto en automático**: `memory = "auto"` en `lich.toml` (ver [Control y automático](26-control-y-automatico.md)).

## Listas y mapas: `free()` + `defer`

```lich
use fs

fn cargar() -> [str]
    return fs.read_lines("datos.txt")      # quien la recibe es su dueño

fn main()
    let lineas = cargar()
    defer lineas.free()                    # se libera al salir del bloque
    for l in lineas => print(l)
```

Una lista que vive todo el programa (por ejemplo, la lista de enemigos del
juego) no necesita liberarse: el sistema operativo recupera la memoria al
salir.

## Punteros

| Sintaxis | Significado |
|---|---|
| `*T` | tipo "puntero a T" |
| `&x` | dirección de `x` |
| `*p` | el valor al que apunta `p` |
| `p.campo` | acceso a campo (se desreferencia solo) |
| `nil` | puntero nulo |
| `new T(...)` | crea un `T` en el montón y devuelve `*T` |
| `free(p)` | libera algo creado con `new` |
| `p[i]`, `p + n` | aritmética de punteros (bajo nivel, sin comprobación) |
| `*void` | puntero genérico (como `void*`) |

Lista enlazada:

```lich
struct Nodo
    valor: i32
    siguiente: *Nodo

fn main()
    var cabeza: *Nodo = nil
    for i in 0..5
        cabeza = new Nodo(i, cabeza)
    var p = cabeza
    while p != nil
        write("{p.valor} ")
        let sig = p.siguiente
        free(p)
        p = sig
```

## Memoria cruda (`mem`)

Para buffers, formatos binarios o interoperar con C:

```lich
use mem

let buf = mem.alloc(4096)        # *u8 a cero
defer mem.free(buf)
mem.fill(buf, 0xFF, 16)
buf[0] = 42
```

## Seguridad

* Los índices de listas, arreglos y textos se comprueban siempre
  (desactivable con `--no-bounds`).
* Las claves inexistentes de un mapa detienen el programa con un mensaje.
* Los errores de ejecución (*pánicos*) muestran el **archivo `.lich` y la
  línea** exactos.
* Los punteros son de bajo nivel: usarlos tras `free` es un error que Lich no
  detecta (igual que en C). Prefiere listas y valores cuando puedas.
