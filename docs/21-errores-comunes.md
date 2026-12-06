# Errores: cómo leerlos y resolverlos

## Códigos de error

Cada error tiene un código (`E0201`) y cada aviso otro (`W0001`).
`lich explain E0201` muestra la explicación completa con un ejemplo
incorrecto y su corrección; `lich explain` sin nada lista todos los códigos.

| Rango | Tipo |
|---|---|
| `E00xx` | sintaxis (indentación, paréntesis, textos sin cerrar) |
| `E01xx` | nombres (no definidos, duplicados, módulos) |
| `E02xx` | tipos (incompatibles, decimales, condiciones) |
| `E03xx` | funciones (argumentos, return, llamadas) |
| `E04xx` | mutabilidad y control (`let`, `break` fuera de bucle) |
| `E05xx` | structs y memoria |
| `E06xx` | clases e interfaces (privados, herencia, interfaces incompletas) |
| `E09xx` | herramientas (compilador de C, archivos) |
| `W0001` | variable sin usar · `W0002` código inalcanzable · `W0003` match incompleto |

Lich muestra **todos los errores** de una vez (hasta 12). Cada uno es una caja
con el código y su título, el mensaje, el archivo y la línea, el código con la
línea anterior y la siguiente como contexto, la columna señalada con `^` y, si es
posible, **cómo arreglarlo**:

```text
╭─ ERROR E0201  Tipos incompatibles
│  Tipos incompatibles: el valor es str pero se esperaba i32
│
│  juego.lich · línea 4, columna 21
│     3 │ fn main()
│     4 │     let vidas: i32 = "tres"
│       │                      ^ aquí
│
│  ✔ Cómo arreglarlo: convierte el texto con .to_int() o .to_float()
╰─ Más ayuda: lich explain E0201
```

> **Consejo:** en VS Code los mismos errores aparecen subrayados en
> el código mientras escribes, con la pista al pasar el ratón.

## Formatos de los mensajes

Lich muestra los errores al estilo de los compiladores modernos: código, título,
la línea con el fallo subrayado, una nota y una **ayuda** con el arreglo:

```text
error[E0201]: tipos incompatibles
   ┌─ juego.lich:12:15
   │
12 │     let vida: int = "cien"
   │                     ^^^^^^ es un str, se esperaba un int
   │
   = ayuda: convierte el texto a número con .to_int()
   = más información: lich explain E0201
```

Para herramientas e integración continua hay otros dos formatos (opción
`--error-format=` o variable `LICH_ERROR_FORMAT`, o `error_format` en la
configuración):

| Formato | Para qué | Ejemplo |
|---|---|---|
| `human` (por defecto) | personas | el de arriba |
| `short` | editores, `grep`, tareas de VS Code | `juego.lich:12:15: error[E0201]: tipos incompatibles…` |
| `github` | GitHub Actions (anotaciones en el PR) | `::error file=juego.lich,line=12,col=15,title=error[E0201]::…` |

`lich explain E0201` muestra la explicación completa con un ejemplo incorrecto y el
corregido.


## Errores durante la ejecución (pánicos)

En modo debug (`lich run`), un pánico muestra **la traza de llamadas**:

```
pánico en juego.lich:1
  división entre cero
  traza (la llamada más reciente primero):
    dividir   juego.lich:1
    calcular  juego.lich:6
    main      juego.lich:11
```

Además de los índices fuera de rango y las claves inexistentes, se detectan:
división entera entre cero, acceso a un puntero `nil` o liberado, y
recursión infinita (desbordamiento de pila).

## Errores comunes y cómo resolverlos

Los mensajes de Lich siempre incluyen el archivo, la línea, la columna, el
código señalado y casi siempre una **pista**:

```
error: no se puede modificar 'x': es inmutable (let)
  --> juego.lich:3:5
    |
  3 |     x = 6
    |     ^
  pista: declárala con 'var x = ...' si necesitas cambiarla
```

| Mensaje | Causa | Solución |
|---|---|---|
| `indentación inconsistente` | mezcla de niveles | usa siempre 4 espacios (`lich fmt`) |
| `no se puede modificar 'x'` | `x` es `let` | usa `var` |
| `tipos incompatibles: ... es entero pero se esperaba str` | número donde va texto | `"{n}"` o `n.to_str()` |
| `perderías decimales` | decimal → entero | `valor as i32` |
| `la condición debe ser bool` | `if n` con un número | `if n != 0` |
| `'x' no está definido` (¿quisiste decir...?) | errata o falta `use` | corrige el nombre / añade `use modulo` |
| `no se puede inferir el tipo de una lista vacía` | `var xs = []` | `var xs: [i32] = []` |
| `interpolación '{' sin cerrar` | llave suelta en un texto | escribe `{{` para una llave literal o usa `r"..."` |
| `el struct X no define el operador '+'` | operación no definida | añade `op + (self, o: X) -> X` |
| `'f' espera 2 argumentos pero recibió 1` | llamada incompleta | revisa la firma mostrada en la pista |
| `no se encontró el módulo` | `use` de algo inexistente | revisa la ruta o instala el paquete |
| `no se encontró un compilador de C` | falta GCC/Clang/Zig | ejecuta `lich doctor` |

## Errores de ejecución

```
pánico en src/main.lich:14
  índice 10 fuera de rango (la lista tiene 3 elementos)
```

Revisa la línea indicada. Para los mapas usa `m.get(k, defecto)` o
`m.has(k)` si la clave puede no existir.

## "Mi juego va lento"

* ¿Compilaste con `--release`?
* ¿Creas y liberas listas dentro del bucle principal? Reutilízalas con
  `clear()`.
* ¿Imprimes por consola cada fotograma? `print` es lento comparado con dibujar.
