# Structs y enums

> **Nota:** los `struct` son **valores** (se copian al asignarlos), ideales para datos
> pequeños como vectores o colores. Para objetos con herencia, interfaces y
> constructores, usa `class`: ver [Clases y objetos](28-clases-y-objetos.md).

## struct

Un `struct` agrupa datos con nombre. Su disposición en memoria es idéntica a
la de un struct de C (ideal para motores y GPU).

```lich
struct Jugador
    nombre: str
    vida: i32 = 100            # valor por defecto
    x, y: f32                  # varios campos del mismo tipo
    inventario: [str]
```

### Construir

```lich
let a = Jugador("Ana")                       # por posición (el resto toma su defecto / cero)
let b = Jugador(nombre: "Bea", vida: 80)     # por nombre
let c = Jugador("Cris", 50, x: 10, y: 20)    # mezclado (posición primero)
let d = Jugador()                            # todo por defecto
```

Los campos se leen y escriben con `.`:

```lich
var j = Jugador("Ana")
j.vida -= 10
print(j.vida, j)       # print muestra todos los campos automáticamente
```

> Un `let` struct es inmutable: tampoco puedes cambiar sus campos.

### Métodos

Las funciones dentro del struct son **métodos**. Si su primer parámetro es
`self`, se llaman sobre un valor y pueden modificarlo:

```lich
struct Contador
    valor: i32

    fn incrementar(self)
        self.valor += 1

    fn es_par(self) -> bool => self.valor % 2 == 0

    fn nuevo() -> Contador => Contador(0)      # método estático (sin self)

fn main()
    var c = Contador.nuevo()
    c.incrementar()
    c.incrementar()
    print(c.valor, c.es_par())     # 2 true
```

`self` es un puntero al valor, así que los cambios son visibles fuera.

### Sobrecarga de operadores

Define cómo funcionan `+ - * / % == <` con tus tipos usando `op`:

```lich
struct Vec2
    x: f32
    y: f32

    op + (self, o: Vec2) -> Vec2 => Vec2(self.x + o.x, self.y + o.y)
    op * (self, k: f32) -> Vec2 => Vec2(self.x * k, self.y * k)
    op == (self, o: Vec2) -> bool => self.x == o.x and self.y == o.y
    op < (self, o: Vec2) -> bool => self.x * self.x + self.y * self.y < o.x * o.x + o.y * o.y

let v = Vec2(1, 2) + Vec2(3, 4) * 2     # Vec2(x: 7.0, y: 10.0)
```

`!=` se deriva de `==`; `>`, `<=` y `>=` se derivan de `<`.

### Texto personalizado

Si defines `fn to_str(self) -> str`, `print` y la interpolación lo usarán:

```lich
struct Carta
    valor: i32
    palo: str
    fn to_str(self) -> str => "{self.valor} de {self.palo}"
```

## enum

Un conjunto de valores con nombre:

```lich
enum Direccion
    Arriba
    Abajo
    Izquierda
    Derecha

enum Codigo
    Ok = 200
    NoEncontrado = 404

var d = Direccion.Arriba
if d == .Arriba => print("subiendo")         # .Variante cuando el tipo se conoce
print(d)                                     # Arriba
print(Codigo.NoEncontrado as i32)            # 404
```

Los enums son enteros de 32 bits: sirven de claves de mapas, se ordenan, se
comparan y funcionan con `match`.

## Alias de tipo

```lich
type Id = i64
type Callback = fn(i32) -> bool
type Tablero = [[u8]]
```

Un alias de un struct, una clase, una lista o un mapa sirve también para **crear
valores**, igual que el tipo original:

```lich
struct Punto
    x: int
    y: int

type Pos = Punto
type Puntos = [int]
type Edades = {str: int}

fn main()
    let p = Pos(1, 2)                  # igual que Punto(1, 2)
    let ps = Puntos(1, 2, 3)           # igual que [1, 2, 3]
    let e = Edades("ana" => 30)        # igual que {"ana": 30}
    print(p, ps, e)
```

Un alias de un número o de `str` no tiene constructor: para convertir usa `as`
(`5 as Id`).
