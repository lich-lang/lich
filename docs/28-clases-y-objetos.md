# Clases y objetos

Cuando un programa crece, conviene organizarlo en **objetos**: cosas con datos
(*campos*) y acciones (*métodos*). Un jugador, un enemigo, una cuenta bancaria, una
ventana… Lich tiene dos formas de agrupar datos:

| | `struct` | `class` |
|---|---|---|
| Qué es | un valor (como un número) | un objeto (se comparte por referencia) |
| Al asignar `b = a` | se **copia** | `a` y `b` son **el mismo** objeto |
| Herencia (`is`) | no | sí |
| Interfaces | no | sí |
| `init` / `deinit` | no | sí |
| Ideal para | vectores, colores, datos pequeños | personajes, pantallas, sistemas |

## Tu primera clase

```lich
class Cuenta
    titular: str
    saldo: float = 0

    fn ingresar(self, cantidad: float)
        self.saldo += cantidad

    fn retirar(self, cantidad: float) -> bool
        if cantidad > self.saldo => return false
        self.saldo -= cantidad
        return true

fn main()
    let c = Cuenta("Ana")              // crear un objeto
    c.ingresar(100)
    if not c.retirar(250) => print("Saldo insuficiente")
    print(c)                           // Cuenta(titular: "Ana", saldo: 100.0)
```

* Los **campos** (`titular`, `saldo`) se declaran con su tipo y, si quieres, un valor
  por defecto.
* Los **métodos** son funciones dentro de la clase. Su primer parámetro es `self`:
  el objeto sobre el que se llaman.
* `Cuenta("Ana")` crea un objeto rellenando los campos en orden (o por nombre:
  `Cuenta(titular: "Ana", saldo: 50)`).

## Constructor: init

Si necesitas preparar el objeto al crearlo, escribe `init`:

```lich
class Jugador
    nombre: str
    vida: int
    inventario: List<str>

    init(nombre: str, dificil: bool = false)
        self.nombre = nombre
        self.vida = 50 if dificil else 100
        self.inventario.push("espada de madera")

fn main()
    let p = Jugador("Rex")
    let q = Jugador("Luna", dificil: true)
    print(p.vida, q.vida)       // 100 50
```

Con `init`, `Jugador(...)` recibe los parámetros de `init` (con valores por defecto
y por nombre, como cualquier función).

## Herencia: is

Una clase puede **heredar** de otra con `is`: recibe todos sus campos y métodos, y
puede añadir los suyos o **sobrescribir** los que quiera.

```lich
class Animal
    nombre: str
    fn hablar(self) -> str => "..."
    fn presentarse(self) -> str => "Soy $self.nombre y digo " + self.hablar()

class Perro is Animal
    fn hablar(self) -> str => "¡Guau!"

class Gato is Animal
    fn hablar(self) -> str => "Miau"
    fn presentarse(self) -> str => super.presentarse() + " (y me voy)"

fn main()
    let zoo = list(Perro("Rex"), Gato("Luna"), Animal("Bicho"))   // List<Animal>
    for a in zoo
        print(a.presentarse())
```

```text
Soy Rex y digo ¡Guau!
Soy Luna y digo Miau (y me voy)
Soy Bicho y digo ...
```

```svg
<svg viewBox="0 0 640 230" xmlns="http://www.w3.org/2000/svg" font-family="Segoe UI, sans-serif" font-size="13">
  <rect x="230" y="12" width="180" height="78" rx="10" fill="#1c1c22" stroke="#7fd3ef"/>
  <text x="320" y="34" text-anchor="middle" fill="#7fd3ef" font-weight="700" font-size="15">Animal</text>
  <line x1="230" y1="42" x2="410" y2="42" stroke="#2a2a33"/>
  <text x="244" y="60" fill="#dddde3">nombre: str</text>
  <text x="244" y="80" fill="#e8d5a3">hablar() · presentarse()</text>
  <rect x="60" y="140" width="180" height="70" rx="10" fill="#1c1c22" stroke="#b39dff"/>
  <text x="150" y="164" text-anchor="middle" fill="#b39dff" font-weight="700" font-size="15">Perro is Animal</text>
  <text x="150" y="192" text-anchor="middle" fill="#e8d5a3">hablar() → "¡Guau!"</text>
  <rect x="400" y="140" width="180" height="70" rx="10" fill="#1c1c22" stroke="#b39dff"/>
  <text x="490" y="164" text-anchor="middle" fill="#b39dff" font-weight="700" font-size="15">Gato is Animal</text>
  <text x="490" y="186" text-anchor="middle" fill="#e8d5a3">hablar() → "Miau"</text>
  <text x="490" y="203" text-anchor="middle" fill="#e8d5a3">presentarse() + super</text>
  <path d="M150 140 L150 115 L320 115 L320 90" fill="none" stroke="#6a6a78" stroke-width="1.5"/>
  <path d="M490 140 L490 115 L320 115" fill="none" stroke="#6a6a78" stroke-width="1.5"/>
  <path d="M313 98 L320 88 L327 98 z" fill="#6a6a78"/>
</svg>
```

Puntos clave:

* **Despacho dinámico:** aunque `a` sea un `Animal`, `a.hablar()` ejecuta la versión
  del objeto real (perro o gato). Lich sólo usa esta llamada "indirecta" cuando
  alguna subclase sobrescribe el método; si no, la llamada es directa y tan rápida
  como una función normal.
* `super.metodo()` llama a la versión de la clase padre.
* Al sobrescribir hay que mantener **la misma firma** (parámetros y tipo de
  retorno); si no, Lich te avisa con el error `E0603`.
* Una clase hereda de **una sola** clase. Para combinar comportamientos, usa
  interfaces.
* Una lista con objetos de varias subclases toma el tipo de la **clase común**
  (`List<Animal>`).

## Comprobar y convertir: is / as

```lich
for a in zoo
    if a is Perro                  // ¿es un perro (o una subclase de Perro)?
        let p = a as Perro         // conversión comprobada
        print("$p.nombre mueve la cola")
    if a is not Gato => print("$a.nombre no es un gato")
```

Si conviertes con `as` algo que no es de esa clase, el programa se detiene con un
mensaje claro en lugar de corromper la memoria.

## Interfaces: contratos

Una **interfaz** es una lista de métodos que una clase promete tener. Sirve para
tratar igual a objetos de clases que no tienen nada que ver entre sí.

```lich
interface Forma
    fn area(self) -> float
    fn nombre(self) -> str

class Circulo is Forma
    r: float
    fn area(self) -> float => 3.14159 * self.r * self.r
    fn nombre(self) -> str => "círculo"

class Rect is Forma
    w, h: float
    fn area(self) -> float => self.w * self.h
    fn nombre(self) -> str => "rectángulo"

fn main()
    let formas: List<Forma> = list(Circulo(1.0), Rect(2.0, 3.0))
    for f in formas
        print("$(f.nombre()): {f.area():.2}")
```

* `class Circulo is Forma` = "Círculo cumple el contrato Forma".
* Si falta un método o su firma no coincide, el error `E0602` te dice exactamente
  qué escribir.
* Herencia e interfaces se combinan: `class Boton is Widget, Clicable, Dibujable`
  (primero la clase padre, luego las interfaces).

## Privado: private

Marca con `private` lo que sólo deben tocar los métodos de la propia clase:

```lich
class Contador
    private valor: int = 0
    fn sumar(self) => self.valor += 1
    fn actual(self) -> int => self.valor

fn main()
    let c = Contador()
    c.sumar()
    print(c.actual())      // 1
    // c.valor = 99        ← error E0601: 'valor' es privado de Contador
```

Así cada clase controla cómo cambian sus datos (*encapsulación*), algo vital en
proyectos grandes con varias personas.

## Objetos que se conocen: nil

Los campos de tipo clase empiezan en `nil` (vacío) hasta que les das un objeto.
Esto permite estructuras enlazadas:

```lich
class Nodo
    valor: int
    siguiente: Nodo = nil

fn main()
    var lista = Nodo(1, Nodo(2, Nodo(3)))
    var n = lista
    while n != nil
        print(n.valor)
        n = n.siguiente
```

Si usas un objeto `nil` por error, en modo desarrollo el programa se detiene
diciendo **qué** objeto estaba vacío y **dónde**, en vez de un fallo misterioso.

## Memoria: deinit y free

Los objetos viven hasta que los liberas con `free(obj)` (o hasta que termina el
programa). Si la clase tiene `deinit`, se ejecuta justo antes:

```lich
class Archivo
    ruta: str
    deinit()
        print("cerrando $self.ruta")

fn main()
    let a = Archivo("datos.txt")
    free(a)            // cerrando datos.txt
```

> **Consejo:** en juegos y apps, crea los objetos al empezar (niveles, enemigos,
> pantallas) y reutilízalos; en programas cortos, no hace falta liberar nada.

## Organizar proyectos grandes

```text
mi_juego/
├── lich.toml
└── src/
    ├── main.lich            ← sólo arranca: scene.run(Menu())
    ├── escenas/
    │   ├── menu.lich        ← class Menu is scene.Scene
    │   └── nivel.lich
    ├── entidades/
    │   ├── jugador.lich     ← class Jugador is scene.Entity
    │   └── enemigo.lich
    └── datos/
        └── guardado.lich
```

* Un archivo por clase importante; importa con `use entidades.jugador`.
* Clases pequeñas con una sola responsabilidad.
* Interfaces para lo que comparten clases distintas (`Dibujable`, `Guardable`).
* Documenta cada clase y método público con `##` encima: aparece al pasar el
  ratón en VS Code, y en `lich doc`.

## Cómo funciona por dentro

Cada objeto es un bloque de memoria cuyo primer dato apunta a la **tabla de su
clase** (vtable): ahí están sus métodos, la tabla de la clase padre y las de sus
interfaces. Una variable de interfaz guarda el objeto y la tabla de esa interfaz,
así que llamar a `f.area()` cuesta lo mismo que en C++. Todo se traduce a C normal:
puedes verlo con `lich emit archivo.lich`.

## Resumen

| Quiero… | Escribo |
|---|---|
| definir una clase | `class Nombre` + campos + métodos |
| preparar al crear | `init(param: tipo)` |
| heredar | `class Hija is Padre` |
| contrato común | `interface X` + `class C is X` |
| llamar al padre | `super.metodo()` |
| comprobar el tipo | `obj is Clase` |
| convertir | `obj as Clase` |
| ocultar | `private campo: tipo` |
| liberar | `free(obj)` (llama a `deinit`) |
