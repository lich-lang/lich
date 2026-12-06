# Cuaderno de ejercicios

Ejercicios ordenados de menos a más difícil. Intenta cada uno **antes** de abrir la
solución: equivocarse y leer el error es la mejor forma de aprender. Para practicar
guiados, empieza por [Aprende Lich paso a paso](40-aprende-paso-a-paso.md).

> **Consejo:** crea una carpeta `ejercicios` y un archivo por ejercicio
> (`e01.lich`, `e02.lich`…). Ábrela en tu editor y ejecuta cada archivo con `lich run`.

## Nivel 1 · Primeros pasos

### 1. Presentación

Guarda tu nombre y tu edad en variables y escribe: `Me llamo Ana y tengo 20 años.`

<details><summary>Ver solución</summary>

```lich
fn main()
    let nombre = "Ana"
    let edad = 20
    print("Me llamo $nombre y tengo $edad años.")
```

</details>

### 2. Par o impar

Para los números del 1 al 10, escribe si cada uno es par o impar.

> **Truco:** `n % 2` es el resto de dividir entre 2 (0 si es par).

<details><summary>Ver solución</summary>

```lich
fn main()
    for n in 1..=10
        if n % 2 == 0
            print("$n es par")
        else
            print("$n es impar")
```

</details>

### 3. Tabla de multiplicar

Escribe la tabla del 7 con el formato `7 x 3 = 21`.

<details><summary>Ver solución</summary>

```lich
fn main()
    let t = 7
    for i in 1..=10
        print("$t x $i = $(t * i)")
```

</details>

### 4. Cuenta atrás

Escribe una cuenta atrás de 10 a 1 y después `¡Despegue!`. Usa `while`.

<details><summary>Ver solución</summary>

```lich
fn main()
    var n = 10
    while n > 0
        print(n)
        n -= 1
    print("¡Despegue!")
```

</details>

## Nivel 2 · Funciones y listas

### 5. Área de un círculo

Escribe `fn area(radio: float) -> float` y muestra el área de radios 1, 2.5 y 10 con
dos decimales.

<details><summary>Ver solución</summary>

```lich
use math

fn area(radio: float) -> float => math.PI * radio * radio

fn main()
    for r in list(1.0, 2.5, 10.0)
        print("radio $r → {area(r):.2}")
```

</details>

### 6. Estadísticas de notas

Dada la lista `7.5, 9, 4, 6.5, 10`, calcula la media, la nota máxima y cuántos
aprobados (≥ 5) hay. Hazlo **sin** el módulo `stats` (con un bucle).

<details><summary>Ver solución</summary>

```lich
fn main()
    let notas = list(7.5, 9.0, 4.0, 6.5, 10.0)
    var suma = 0.0
    var maxima = notas[0]
    var aprobados = 0
    for n in notas
        suma += n
        if n > maxima => maxima = n
        if n >= 5 => aprobados += 1
    print("media: {suma / notas.len:.2}, máxima: $maxima, aprobados: $aprobados")
```

</details>

### 7. Palíndromos

Escribe `fn es_palindromo(s: str) -> bool` que ignore mayúsculas y espacios.
Prueba con `"Anita lava la tina"`.

<details><summary>Ver solución</summary>

```lich
fn es_palindromo(s: str) -> bool
    let limpio = s.lower().replace(" ", "")
    return limpio == limpio.reverse()

fn main()
    print(es_palindromo("Anita lava la tina"))     // true
    print(es_palindromo("Lich"))                  // false
```

</details>

### 8. Contar palabras

Cuenta cuántas veces aparece cada palabra en una frase usando un mapa.

<details><summary>Ver solución</summary>

```lich
fn main()
    let frase = "el gato y el perro y el pez"
    var cuenta: Map<str, int> = map()
    for p in frase.words()
        cuenta[p] = cuenta.get(p, 0) + 1
    for palabra, veces in cuenta
        print("$palabra: $veces")
```

</details>

## Nivel 3 · Clases

### 9. Rectángulo

Crea `class Rect` con `ancho` y `alto`, y métodos `area()`, `perimetro()` y
`es_cuadrado()`.

<details><summary>Ver solución</summary>

```lich
class Rect
    ancho: float
    alto: float
    fn area(self) -> float => self.ancho * self.alto
    fn perimetro(self) -> float => 2 * (self.ancho + self.alto)
    fn es_cuadrado(self) -> bool => self.ancho == self.alto

fn main()
    let r = Rect(3, 4)
    print(r.area(), r.perimetro(), r.es_cuadrado())
```

</details>

### 10. Banco

`class Cuenta` con titular y saldo **privado**. Métodos `ingresar`, `retirar`
(que devuelve `false` si no hay saldo) y `saldo()`. Comprueba que fuera de la clase
no se puede cambiar el saldo directamente.

<details><summary>Ver solución</summary>

```lich
class Cuenta
    titular: str
    private dinero: float = 0

    fn ingresar(self, x: float) => self.dinero += x
    fn retirar(self, x: float) -> bool
        if x > self.dinero => return false
        self.dinero -= x
        return true
    fn saldo(self) -> float => self.dinero

fn main()
    let c = Cuenta("Ana")
    c.ingresar(100)
    print(c.retirar(30), c.retirar(500), c.saldo())    // true false 70.0
    // c.dinero = 1000000   ← error E0601: es privado
```

</details>

### 11. Zoológico (herencia)

`class Animal` con `nombre` y `fn sonido(self) -> str`. Subclases `Perro`, `Gato` y
`Vaca`. Recorre una lista mezclada e imprime `Rex dice ¡Guau!`… Después, cuenta
cuántos perros hay con `is`.

<details><summary>Ver solución</summary>

```lich
class Animal
    nombre: str
    fn sonido(self) -> str => "..."

class Perro is Animal
    fn sonido(self) -> str => "¡Guau!"
class Gato is Animal
    fn sonido(self) -> str => "Miau"
class Vaca is Animal
    fn sonido(self) -> str => "Muuu"

fn main()
    let zoo = list(Perro("Rex"), Gato("Luna"), Vaca("Lola"), Perro("Toby"))
    var perros = 0
    for a in zoo
        print("$a.nombre dice $(a.sonido())")
        if a is Perro => perros += 1
    print("Hay $perros perros")
```

</details>

### 12. Formas (interfaces)

Interfaz `Forma` con `area()` y `nombre()`. Implementa `Circulo`, `Cuadrado` y
`Triangulo` (base y altura). Imprime la forma con mayor área.

<details><summary>Ver solución</summary>

```lich
interface Forma
    fn area(self) -> float
    fn nombre(self) -> str

class Circulo is Forma
    r: float
    fn area(self) -> float => 3.14159 * self.r * self.r
    fn nombre(self) -> str => "círculo"
class Cuadrado is Forma
    lado: float
    fn area(self) -> float => self.lado * self.lado
    fn nombre(self) -> str => "cuadrado"
class Triangulo is Forma
    base, altura: float
    fn area(self) -> float => self.base * self.altura / 2
    fn nombre(self) -> str => "triángulo"

fn main()
    let formas: List<Forma> = list(Circulo(1.5), Cuadrado(2.5), Triangulo(4, 3))
    var mayor = formas[0]
    for f in formas
        print("$(f.nombre()): {f.area():.2}")
        if f.area() > mayor.area() => mayor = f
    print("La mayor es el $(mayor.nombre())")
```

</details>

## Nivel 4 · Proyectos pequeños

### 13. Adivina el número

El programa piensa un número del 1 al 100 y el usuario lo adivina con pistas
"mayor" / "menor".

<details><summary>Ver solución</summary>

```lich
use rand
use io

fn main()
    let secreto = rand.range(1, 101)
    var intentos = 0
    loop
        write("Tu número: ")
        let linea = io.read_line()
        if not linea.is_number()
            print("Escribe un número")
            continue
        let n = linea.to_int()
        intentos += 1
        if n < secreto => print("Mayor")
        elif n > secreto => print("Menor")
        else
            print("¡Acertaste en $intentos intentos!")
            break
```

</details>

### 14. Análisis de un CSV

Con el módulo `data`, carga un CSV de ventas (producto, ciudad, unidades, precio),
muestra el total de unidades por ciudad ordenado de mayor a menor y el producto más
caro.

<details><summary>Ver solución</summary>

```lich
use data

fn main()
    var t = data.table(list("producto", "ciudad", "unidades", "precio"))
    t.add(list("Teclado", "Lima", "3", "25"))
    t.add(list("Ratón", "Quito", "10", "12"))
    t.add(list("Monitor", "Lima", "1", "180"))
    // con un archivo real:  let t = data.load_csv("ventas.csv")
    t.group_sum("ciudad", "unidades").sort_by("unidades", true).show()
    let caro = t.sort_by("precio", true).get(0, "producto")
    print("Más caro: $caro")
```

</details>

### 15. Mini juego con escenas

Con `scene`, haz un cuadrado que se mueva con las flechas y recoja monedas
(círculos) que aparecen en sitios aleatorios. Muestra la puntuación.

<details><summary>Ver solución</summary>

```lich
use scene
use game
use rand

class Jugador is scene.Entity
    fn update(self, dt: f64)
        let v = 300 * dt
        if game.key_down(game.KEY_LEFT) => self.x -= v
        if game.key_down(game.KEY_RIGHT) => self.x += v
        if game.key_down(game.KEY_UP) => self.y -= v
        if game.key_down(game.KEY_DOWN) => self.y += v
    fn draw(self) => game.rect(self.x, self.y, self.w, self.h, game.CYAN)
    fn on_hit(self, otra: scene.Entity)
        if otra.tag == "moneda"
            otra.destroy()
            (self.scene as Mundo).puntos += 1

class Moneda is scene.Entity
    fn draw(self) => game.circle(self.center_x(), self.center_y(), self.w / 2, game.YELLOW)

class Mundo is scene.Scene
    puntos: int = 0
    fn start(self)
        self.add(Jugador(x: 100, y: 100, tag: "jugador"))
    fn update(self, dt: f64)
        if self.with_tag("moneda").len < 3
            self.add(Moneda(x: rand.range(20, 900) as f64, y: rand.range(20, 500) as f64, w: 20, h: 20, tag: "moneda"))
    fn draw_ui(self) => game.text("Monedas: $self.puntos", 16, 12, 22, game.WHITE)

fn main() => scene.run(Mundo(), 960, 540, "Monedas")
```

</details>

## Retos

* **Agenda:** guarda contactos con `store` y permite buscarlos por nombre.
* **Conversor de unidades** con una interfaz de pantallas (`app`): longitud, peso, temperatura.
* **Pong** con `scene`: dos palas, una pelota y marcador.
* **Fondo animado con Vulkan:** usa `vk.plasma()` y cambia los colores con `vk.param`.
* **Biblioteca para Python:** exporta funciones de cálculo con `export fn` y úsalas desde Python.
