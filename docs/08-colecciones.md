# Colecciones

## Listas `[T]`

Listas dinámicas contiguas en memoria (como `std::vector` o `list` de Python).

```lich
var nums = [3, 1, 2]              # [i64]
var nombres: [str] = []           # vacía con tipo
nums.push(10)
print(nums[0], nums.len)          # 3 4
nums[1] = 99
for n in nums => print(n)
nums.free()                       # libera la memoria
```

| Método | Descripción |
|---|---|
| `push(x)` | añade al final |
| `pop()` | quita y devuelve el último |
| `insert(i, x)` | inserta en la posición `i` |
| `remove(i)` | quita y devuelve el elemento `i` |
| `clear()` | vacía (conserva la memoria reservada) |
| `free()` | libera la memoria |
| `reserve(n)` | reserva espacio para `n` elementos (más rápido si sabes el tamaño) |
| `clone()` | copia independiente |
| `contains(x)` / `index_of(x)` | búsqueda (números, enums, bool, punteros, str) |
| `sort()` | ordena (números y str) |
| `reverse()` | invierte |
| `join(sep)` | une una `[str]` en un texto |
| `first()` / `last()` | primer / último elemento |
| `is_empty()` | `bool` |
| `slice(a, b)` / `xs[a..b]` | nueva lista con una parte |
| `len` | número de elementos |
| `ptr` | puntero `*T` a los datos (para C / OpenGL) |

### Programación funcional

```lich
let nums = [5, 3, 8, 1, 9, 2]
let pares = nums.filter(fn(x) => x % 2 == 0)        # [8, 2]
let dobles = nums.map(fn(x) => x * 2)               # [10, 6, 16, 2, 18, 4]
let textos = nums.map(fn(x) => "n{x}")              # ["n5", "n3", ...]
print(nums.sum(), nums.min(), nums.max())           # 28 1 9
print(nums.any(fn(x) => x > 8), nums.all(fn(x) => x > 0))
print(nums.count(fn(x) => x > 4), nums.find(fn(x) => x == 8))   # 3 2
items.sort_by(fn(a, b) => a.precio < b.precio)      # ordena structs por un campo
items.each(fn(i) => print(i.nombre))
```

| Método | Devuelve |
|---|---|
| `map(f)` | lista nueva con `f(x)` de cada elemento |
| `filter(f)` | lista nueva con los elementos donde `f(x)` es `true` |
| `any(f)` / `all(f)` | `bool` |
| `count(f)` | cuántos cumplen `f` |
| `find(f)` | índice del primero que cumple `f`, o `-1` |
| `each(f)` | llama a `f` con cada elemento |
| `sort_by(menor)` | ordena con tu criterio `menor(a, b) -> bool` |
| `sum()` `min()` `max()` | para listas de números |

Los índices se **comprueban**: `xs[10]` en una lista de 3 elementos detiene el
programa indicando archivo y línea. Para rendimiento máximo compila con
`--no-bounds`.

> **Importante:** `let b = a` con listas no copia los elementos: ambas
> variables comparten el mismo contenido. Usa `a.clone()` para una copia.

## Mapas `{K: V}`

Tablas hash (diccionarios). Las claves pueden ser `str`, enteros, enums o `bool`.

```lich
var edades: {str: i32} = {}
edades["Ana"] = 30
edades["Luis"] = 25
edades["Ana"] += 1                    # si no existe, empieza en 0
print(edades["Ana"])                  # 31
print(edades.get("Eva", -1))          # -1 (valor por defecto)
if edades.has("Luis") => edades.remove("Luis")

let colores = {"rojo": 0xFF0000, "verde": 0x00FF00}
for nombre, valor in colores
    print("{nombre} = {valor:x}")
```

| Método | Descripción |
|---|---|
| `m[k]` | lee (detiene el programa si `k` no existe) |
| `m[k] = v` | inserta o reemplaza |
| `has(k)` | `bool` |
| `get(k, defecto)` | valor o defecto |
| `remove(k)` | elimina, devuelve `bool` |
| `keys()` / `values()` | listas nuevas |
| `clear()` / `free()` | vaciar / liberar |
| `len`, `is_empty()` | tamaño |

Contar palabras en 4 líneas:

```lich
var cuenta: {str: i32} = {}
for palabra in texto.split(" ")
    cuenta[palabra] += 1
print(cuenta)
```

## Arreglos fijos `[T; N]`

Tamaño fijo, sin memoria dinámica, se copian por valor. Perfectos para
matrices, píxeles, tableros:

```lich
var matriz: [f32; 16] = [1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1]
var tablero: [u8; 64] = [0]          # un solo valor rellena todo
tablero[10] = 1
print(matriz.len)                    # 16
```

## Listas de listas, mapas de listas...

Las colecciones se pueden anidar libremente:

```lich
var grid: [[i32]] = []
for f in 0..3
    var fila: [i32] = []
    for c in 0..3 => fila.push(f * 3 + c)
    grid.push(fila)
print(grid)          # [[0, 1, 2], [3, 4, 5], [6, 7, 8]]
```
