# Escribir con cualquier teclado

En muchos teclados (español, latinoamericano, portátiles pequeños) símbolos como
`{ } [ ] | # @ ~` necesitan [[AltGr]] o ni siquiera aparecen. Lich ofrece una
alternativa **con letras o símbolos comunes** para cada uno. Las dos formas son
equivalentes: usa la que te resulte cómoda, incluso mezcladas.

| En vez de… | Puedes escribir | Ejemplo |
|---|---|---|
| `# comentario` | `// comentario` | `// esto es una nota` |
| `[1, 2, 3]` | `list(1, 2, 3)` | `let notas = list(7, 9, 10)` |
| `{"a": 1, "b": 2}` | `map("a" => 1, "b" => 2)` | `let edad = map("ana" => 30)` |
| `[int]` (tipo) | `List<int>` | `var xs: List<int> = list()` |
| `{str: int}` (tipo) | `Map<str, int>` | `var m: Map<str, int> = map()` |
| `[f32; 4]` (tipo) | `Array<f32, 4>` | `var v: Array<f32, 4>` |
| `*Nodo` (puntero) | `Ptr<Nodo>` | `var p: Ptr<Nodo> = nil` |
| `"Hola {nombre}"` | `"Hola $nombre"` | `"Vida: $jugador.vida"` |
| `"{a + b}"` | `"$(a + b)"` | `"Total: $(precio * 2)"` |
| `x \|> f \|> g` | `x then f then g` | `datos then limpiar then guardar` |
| `@inline fn` | `inline fn` | `inline fn doble(x: int) -> int => x * 2` |
| `@export fn` | `export fn` | `export fn sumar(a: int, b: int) -> int` |

Símbolos que **no** tienen alternativa porque están en todos los teclados sin
[[AltGr]]: `( ) " ' + - * / = < > . , : ! % &`.

## Indexar sin corchetes

Para leer o cambiar elementos de una lista también hay métodos:

```lich
fn main()
    var xs = list(10, 20, 30)
    print(xs.get(0))         // igual que xs[0]
    xs.set(1, 99)            // igual que xs[1] = 99
    print(xs.first(), xs.last())
```

## Interpolación con $

`$nombre` inserta una variable; `$objeto.campo` también sigue los puntos;
`$( ... )` admite cualquier expresión. Si necesitas un `$` literal, escríbelo como
`\$` o deja un espacio o número detrás (`"$5"` se queda tal cual).

```lich
fn main()
    let nombre = "Ana"
    let precio = 9.5
    print("Hola, $nombre")
    print("Doble: $(precio * 2)")
    print("Cuesta \$$precio")       // Cuesta $9.5
    print("{precio:.2} €")          // el formato (:.2) usa la forma con llaves
```

> **Consejo:** en VS Code, el autocompletado escribe por ti los
> nombres largos (`List`, `Map`, funciones…). Pulsa [[Ctrl+Espacio]] para verlo.

## Configurar tu teclado (opcional)

Si prefieres tener los símbolos a mano en Windows:

* **Español (España):** `{` = [[AltGr+']], `[` = [[AltGr+`]], `#` = [[AltGr+3]], `|` = [[AltGr+1]].
* **Latinoamericano:** `{` = [[AltGr+']] o la tecla junto a [[Enter]], `#` = [[Shift+3]].
* También puedes añadir la distribución *Inglés (EE. UU.) internacional* en
  Configuración → Hora e idioma → Idioma → Teclado y cambiar con [[Win+Espacio]].
