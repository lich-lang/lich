# Aprende Lich paso a paso

Catorce pasos cortos, de «Hola, mundo» a clases y juegos. Cada paso tiene una
explicación, un **ejercicio** (copia el código en un archivo `.lich` y completa
lo que dice `TODO`), la **salida esperada**, una **pista** y la **solución**.

```powershell
lich new practica -t cli    # o crea un archivo suelto: paso1.lich
lich run paso1.lich
```

> **Consejo:** intenta cada ejercicio antes de abrir la solución. Si te atascas,
> lee la pista; si el compilador te muestra un error, lee la línea `= ayuda:`: casi
> siempre dice exactamente qué cambiar.

## Paso 1. Hola, mundo

Todo programa empieza en `fn main()`. Lo que va dentro, indentado con
4 espacios, se ejecuta de arriba abajo. `print` muestra valores separados por espacios.

**Ejercicio**

```lich ejercicio
fn main()
    # TODO: muestra exactamente:  ¡Hola, Lich!
    print("cambia este texto")
```

**Salida esperada**

```text
¡Hola, Lich!
```

<details><summary>Pista</summary>

```lich
print("¡Hola, Lich!")
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    # TODO: muestra exactamente:  ¡Hola, Lich!
    print("¡Hola, Lich!")
```

</details>

## Paso 2. Variables: let y var

`let` crea un valor que no cambia; `var`, uno que sí. Los tipos se deducen solos.
Dentro de un texto, `{expresión}` inserta un valor.

**Ejercicio**

```lich ejercicio
fn main()
    let nombre = "Ana"
    var puntos = 10
    # TODO: suma 5 a puntos
    print("{nombre} tiene {puntos} puntos")
```

**Salida esperada**

```text
Ana tiene 15 puntos
```

<details><summary>Pista</summary>

```lich
puntos += 5   (o puntos = puntos + 5)
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    let nombre = "Ana"
    var puntos = 10
    puntos += 5
    print("{nombre} tiene {puntos} puntos")
```

</details>

## Paso 3. Decisiones con if

`if condición` ejecuta su bloque si la condición es verdadera. Puedes encadenar
`elif` y terminar con `else`. Las condiciones usan `and`, `or`, `not`.

**Ejercicio**

```lich ejercicio
fn nota(n: i32) -> str
    # TODO: devuelve "sobresaliente" si n >= 9, "aprobado" si n >= 5 y "suspenso" en otro caso
    return "?"

fn main()
    print(nota(10), nota(6), nota(2))
```

**Salida esperada**

```text
sobresaliente aprobado suspenso
```

<details><summary>Pista</summary>

```lich
if n >= 9 => return "sobresaliente"
    if n >= 5 => return "aprobado"
    return "suspenso"
```

</details>

<details><summary>Solución</summary>

```lich
fn nota(n: i32) -> str
    # TODO: devuelve "sobresaliente" si n >= 9, "aprobado" si n >= 5 y "suspenso" en otro caso
    if n >= 9 => return "sobresaliente"
    if n >= 5 => return "aprobado"
    return "suspenso"

fn main()
    print(nota(10), nota(6), nota(2))
```

</details>

## Paso 4. Bucles for

`for i in 1..=5` recorre 1, 2, 3, 4, 5 (`..` excluye el final, `..=` lo incluye).
`for x in lista` recorre los elementos.

**Ejercicio**

```lich ejercicio
fn main()
    var total = 0
    # TODO: suma los números del 1 al 100 en total
    print(total)
```

**Salida esperada**

```text
5050
```

<details><summary>Pista</summary>

```lich
for i in 1..=100 => total += i
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    var total = 0
    for i in 1..=100 => total += i
    print(total)
```

</details>

## Paso 5. Funciones

Las funciones reciben parámetros con tipo y devuelven un valor con `-> Tipo`.
Si caben en una línea: `fn doble(x: i32) => x * 2`.

**Ejercicio**

```lich ejercicio
# TODO: escribe la función area(ancho, alto) que devuelve ancho * alto (f64)

fn main()
    print(area(3, 4.5))
```

**Salida esperada**

```text
13.5
```

<details><summary>Pista</summary>

```lich
fn area(ancho: f64, alto: f64) -> f64 => ancho * alto
```

</details>

<details><summary>Solución</summary>

```lich
fn area(ancho: f64, alto: f64) -> f64 => ancho * alto

fn main()
    print(area(3, 4.5))
```

</details>

## Paso 6. Listas

`[1, 2, 3]` crea una lista. `push` añade, `len` da el tamaño, `xs[i]` accede.
Las listas tienen métodos útiles: `sort()`, `sum()`, `filter(fn(x) => ...)`, `map(...)`.

**Ejercicio**

```lich ejercicio
fn main()
    var notas = [7, 3, 9, 5]
    # TODO: añade un 10, ordena la lista y muestra la lista y su suma
    print(notas, notas.sum())
```

**Salida esperada**

```text
[3, 5, 7, 9, 10] 34
```

<details><summary>Pista</summary>

```lich
notas.push(10)
    notas.sort()
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    var notas = [7, 3, 9, 5]
    notas.push(10)
    notas.sort()
    print(notas, notas.sum())
```

</details>

## Paso 7. Textos

Los textos (`str`) tienen métodos: `upper()`, `lower()`, `trim()`, `split(sep)`,
`replace(a, b)`, `contains(x)`, `len`... Se unen con `+` o con interpolación.

**Ejercicio**

```lich ejercicio
fn main()
    let frase = "  lich es rápido  "
    # TODO: muestra la frase sin espacios a los lados y en mayúsculas
    print(frase)
```

**Salida esperada**

```text
LICH ES RÁPIDO
```

<details><summary>Pista</summary>

```lich
print(frase.trim().upper())
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    let frase = "  lich es rápido  "
    # TODO: muestra la frase sin espacios a los lados y en mayúsculas
    print(frase.trim().upper())
```

</details>

## Paso 8. Structs y métodos

Un `struct` agrupa datos. Sus funciones con `self` son métodos y pueden
modificar el valor. Los campos pueden tener valor por defecto.

**Ejercicio**

```lich ejercicio
struct Cuenta
    titular: str
    saldo: f64 = 0

    fn ingresar(self, cantidad: f64)
        # TODO: suma la cantidad al saldo
        return

fn main()
    var c = Cuenta("Ana")
    c.ingresar(50)
    c.ingresar(25.5)
    print(c.titular, c.saldo)
```

**Salida esperada**

```text
Ana 75.5
```

<details><summary>Pista</summary>

```lich
self.saldo += cantidad
```

</details>

<details><summary>Solución</summary>

```lich
struct Cuenta
    titular: str
    saldo: f64 = 0

    fn ingresar(self, cantidad: f64)
        self.saldo += cantidad

fn main()
    var c = Cuenta("Ana")
    c.ingresar(50)
    c.ingresar(25.5)
    print(c.titular, c.saldo)
```

</details>

## Paso 9. Mapas

`{str: i32}` es un mapa (diccionario). `m[clave] += 1` cuenta
apariciones (las claves nuevas empiezan en 0).

**Ejercicio**

```lich ejercicio
fn main()
    let palabras = "el sol y el mar y el cielo".split(" ")
    var cuenta: {str: i32} = {}
    # TODO: cuenta cuántas veces aparece cada palabra
    print(cuenta["el"], cuenta["y"])
```

**Salida esperada**

```text
3 2
```

<details><summary>Pista</summary>

```lich
for p in palabras => cuenta[p] += 1
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    let palabras = "el sol y el mar y el cielo".split(" ")
    var cuenta: {str: i32} = {}
    for p in palabras => cuenta[p] += 1
    print(cuenta["el"], cuenta["y"])
```

</details>

## Paso 10. match y enums

Un `enum` es un conjunto de opciones con nombre. `match` elige qué hacer según
el valor; `.Variante` abrevia cuando el tipo se conoce.

**Ejercicio**

```lich ejercicio
enum Semaforo
    Rojo
    Ambar
    Verde

fn accion(s: Semaforo) -> str
    match s
        .Rojo => return "para"
        # TODO: añade Ambar => "precaución" y Verde => "avanza"
    return "?"

fn main()
    print(accion(.Rojo), accion(.Ambar), accion(.Verde))
```

**Salida esperada**

```text
para precaución avanza
```

<details><summary>Pista</summary>

```lich
.Ambar => return "precaución"
        .Verde => return "avanza"
```

</details>

<details><summary>Solución</summary>

```lich
enum Semaforo
    Rojo
    Ambar
    Verde

fn accion(s: Semaforo) -> str
    match s
        .Rojo => return "para"
        .Ambar => return "precaución"
        .Verde => return "avanza"
    return "?"

fn main()
    print(accion(.Rojo), accion(.Ambar), accion(.Verde))
```

</details>

## Paso 11. Módulos de la librería estándar

`use math` da acceso a `math.sqrt`, vectores, matrices... Ejecuta `lich std`
para ver todos los módulos y `lich doc math` para su documentación.

**Ejercicio**

```lich ejercicio
use math

fn main()
    let a = math.v2(3, 4)
    # TODO: muestra la longitud del vector a (debería ser 5.0)
    print(0)
```

**Salida esperada**

```text
5.0
```

<details><summary>Pista</summary>

```lich
print(a.length())
```

</details>

<details><summary>Solución</summary>

```lich
use math

fn main()
    let a = math.v2(3, 4)
    # TODO: muestra la longitud del vector a (debería ser 5.0)
    print(a.length())
```

</details>

## Paso 12. Tu primer juego

El módulo `game` abre una ventana. El bucle `while game.running()` se repite
cada fotograma: actualizas, dibujas y llamas a `game.present()`.
Esta lección se comprueba sola: la ventana se cerrará tras 30 fotogramas.

**Ejercicio**

```lich ejercicio
use game

fn main()
    game.open(640, 360, "Mi primer juego")
    var x: f32 = 100
    var fotogramas = 0
    while game.running()
        x += 200 * game.dt()
        fotogramas += 1
        game.clear(game.DARK)
        # TODO: dibuja un círculo rosa (game.PINK) de radio 30 en (x, 180)
        game.present()
    game.close()
    print("listo")
```

**Salida esperada**

```text
listo
```

> Este paso abre una ventana; para probarlo sin ella: `LICH_MAX_FRAMES=30`.

<details><summary>Pista</summary>

```lich
game.circle(x, 180, 30, game.PINK)
```

</details>

<details><summary>Solución</summary>

```lich
use game

fn main()
    game.open(640, 360, "Mi primer juego")
    var x: f32 = 100
    var fotogramas = 0
    while game.running()
        x += 200 * game.dt()
        fotogramas += 1
        game.clear(game.DARK)
        game.circle(x, 180, 30, game.PINK)
        game.present()
    game.close()
    print("listo")
```

</details>

## Paso 13. Funciones únicas de Lich

Lich tiene atajos que no verás en otros lenguajes: números con unidades
(`2s`, `500ms`, `90deg`, `50%`), el operador `in` (`x in 1..10`), la tubería `|>`,
`every 2s => ...` para repetir cada cierto tiempo y `tweak` para cambiar valores en vivo.

**Ejercicio**

```lich ejercicio
fn main()
    let edad = 15
    let pausa = 1.5min
    # TODO: muestra si edad está entre 13 y 17 (incluidos) usando 'in', y la pausa en segundos
    print(false, 0)
```

**Salida esperada**

```text
true 90.0
```

<details><summary>Pista</summary>

```lich
print(edad in 13..=17, pausa)
```

</details>

<details><summary>Solución</summary>

```lich
fn main()
    let edad = 15
    let pausa = 1.5min
    # TODO: muestra si edad está entre 13 y 17 (incluidos) usando 'in', y la pausa en segundos
    print(edad in 13..=17, pausa)
```

</details>

## Paso 14. Clases y herencia

Una `class` agrupa datos (campos) y acciones (métodos). Con `is` una clase
hereda de otra y puede sobrescribir sus métodos: `class Perro is Animal`. Al recorrer una
lista de animales, cada uno usa SU versión del método (despacho dinámico).

**Ejercicio**

```lich ejercicio
class Animal
    nombre: str
    fn sonido(self) -> str => "..."

class Perro is Animal
    fn sonido(self) -> str => "Guau"

# TODO: crea la clase Gato (hereda de Animal, su sonido es "Miau") y pon Gato("Luna") en la lista

fn main()
    let zoo = list(Perro("Rex"), Animal("Bicho"))
    for a in zoo
        print(a.nombre, a.sonido())
```

**Salida esperada**

```text
Rex Guau
Luna Miau
```

<details><summary>Pista</summary>

```lich
class Gato is Animal  y dentro  fn sonido(self) -> str => "Miau"; después cambia Animal("Bicho") por Gato("Luna")
```

</details>

<details><summary>Solución</summary>

```lich
class Animal
    nombre: str
    fn sonido(self) -> str => "..."

class Perro is Animal
    fn sonido(self) -> str => "Guau"

class Gato is Animal
    fn sonido(self) -> str => "Miau"

fn main()
    let zoo = list(Perro("Rex"), Gato("Luna"))
    for a in zoo
        print(a.nombre, a.sonido())
```

</details>

## ¿Y ahora?

* Practica más con el [Cuaderno de ejercicios](37-ejercicios.md).
* Mira programas completos en la [Galería de ejemplos](38-ejemplos.md).
* Ten a mano la [Chuleta](39-chuleta.md).
