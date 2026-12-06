# Control de flujo

## if / elif / else

```lich
if temperatura > 30
    print("calor")
elif temperatura < 10
    print("frío")
else
    print("agradable")
```

La condición debe ser `bool` (no se convierten números: escribe `n != 0`).
Versión corta con `=>` y versión expresión:

```lich
if puntos > record => record = puntos
let estado = "vivo" if vida > 0 else "muerto"
```

## while y loop

```lich
var n = 10
while n > 0
    n -= 3

loop                      # bucle infinito
    let linea = io.read_line()
    if linea == "salir" => break
    if linea.is_empty() => continue
    procesar(linea)
```

## for

```lich
for i in 0..5            # 0 1 2 3 4        (fin excluido)
for i in 1..=5           # 1 2 3 4 5        (fin incluido)
for i in 0..100 by 10    # 0 10 20 ... 90
for i in 10..0 by -2     # 10 8 6 4 2

for fruta in frutas              # elementos de una lista o arreglo
for i, fruta in frutas           # con índice
for c in "hola"                  # bytes (u8) de un texto
for clave, valor in edades       # pares de un mapa
for clave in edades              # sólo claves
```

La variable del bucle es de sólo lectura. Para modificar elementos de una
lista recorre los índices:

```lich
for i in 0..balas.len
    balas[i].y -= 10
```

## match

Compara un valor con varios patrones; se ejecuta la primera rama que coincide.

```lich
match tecla
    'w', 'W' => mover(0, -1)          # varios patrones
    's' => mover(0, 1)
    _ => print("tecla sin uso")       # cualquier otro (también vale `else`)

match edad
    0..13 => print("niño")            # rango (fin excluido)
    13..=17 => print("adolescente")   # rango inclusivo
    _ => print("adulto")

match comando
    "ayuda" => mostrar_ayuda()
    "salir" =>
        guardar()
        os.exit(0)
```

Con enums puedes abreviar `Estado.Quieto` como `.Quieto`:

```lich
match jugador.estado
    .Quieto => animar("idle")
    .Corriendo => animar("run")
    .Saltando => animar("jump")
```

Si un `match` sobre un enum no cubre todas las variantes y no tiene `_`, el
compilador te avisa.

## break y continue

`break` sale del bucle más cercano; `continue` salta a la siguiente vuelta.

## defer

`defer` programa una sentencia para **cuando termine el bloque actual**
(incluso si sales con `return` o `break`). Se ejecutan en orden inverso.
Ideal para liberar recursos:

```lich
fn procesar(ruta: str) -> i64
    let lineas = fs.read_lines(ruta)
    defer lineas.free()             # se libera pase lo que pase
    if lineas.is_empty() => return 0
    for l in lineas => analizar(l)
    return lineas.len
```
