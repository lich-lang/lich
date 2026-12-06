# Primeros pasos

> **Para principiantes:** si nunca has programado, empieza por
> [Programar desde cero](00-programar-desde-cero.md) y usa **VS Code** con la extensión de Lich: escribe
> el código, pulsa [[F5]] y verás el resultado abajo.

## Hola, mundo

Crea `hola.lich`:

```lich
fn main()
    print("¡Hola, mundo!")
```

y ejecútalo (en VS Code basta con [[Ctrl+F5]]):

```powershell
lich run hola.lich
```

Todo programa empieza en `fn main()`. El cuerpo de la función es el bloque
**indentado** debajo (usa 4 espacios por nivel).

## Un proyecto

Para algo más grande crea un proyecto:

```
lich new mi_app                 # aplicación de consola
lich new mi_juego -t game       # juego 2D
lich new mi_web -t web          # servidor web
lich new mi_editor -t desktop   # aplicación de escritorio
lich new mi_motor -t engine     # base para motor 3D
lich new mi_lib -t lib          # biblioteca
```

Estructura generada:

```
mi_app/
├── lich.toml        # nombre, versión, dependencias
├── src/
│   └── main.lich     # punto de entrada
├── README.md
└── .gitignore
```

Dentro de la carpeta:

```
lich run              # compila (modo debug) y ejecuta
lich build --release  # ejecutable optimizado en build/release/
lich test             # ejecuta los bloques `test`
lich fmt              # formatea el código
```

## Un recorrido de 5 minutos

```lich
use math

# constantes y estructuras
const GRAVEDAD = 9.8

struct Planeta
    nombre: str
    radio_km: f64
    lunas: i32 = 0

    fn superficie(self) -> f64 => 4 * math.PI * self.radio_km * self.radio_km

enum Tipo
    Rocoso
    Gaseoso

fn clasificar(p: Planeta) -> Tipo
    if p.radio_km > 20000 => return Tipo.Gaseoso
    return Tipo.Rocoso

fn main()
    let tierra = Planeta("Tierra", 6371, lunas: 1)
    let jupiter = Planeta(nombre: "Júpiter", radio_km: 69911, lunas: 95)
    var sistema = [tierra, jupiter]
    sistema.push(Planeta("Marte", 3389.5, 2))

    for p in sistema
        let tipo = clasificar(p)
        print("{p.nombre:<8} {p.superficie():.0} km²  {tipo}  lunas: {p.lunas}")

    var total = 0
    for p in sistema => total += p.lunas
    print("Lunas en total: {total}")
    sistema.free()
```

Salida:

```
Tierra   510064472 km²  Rocoso  lunas: 1
Júpiter  61418738571 km²  Gaseoso  lunas: 95
Marte    144371391 km²  Rocoso  lunas: 2
Lunas en total: 98
```

Fíjate en:

* `let` crea un valor que **no cambia**; `var`, uno que sí.
* Los tipos se **infieren** (`let tierra = Planeta(...)`), pero puedes
  escribirlos (`var x: f32 = 0`).
* `"{expresión}"` inserta valores en el texto; `{x:.0}` da formato.
* `=>` permite escribir un bloque de una sola línea.
* Los structs se construyen con argumentos por posición o por nombre, y los
  campos con valor por defecto se pueden omitir.

## Siguiente paso

Lee [Sintaxis básica](04-sintaxis-basica.md) o salta directamente a los
frameworks: [juegos](13-framework-juegos.md), [escritorio](14-framework-escritorio.md),
[web](16-framework-web.md).
