# Referencia del lenguaje

## Palabras clave

Reservadas: `fn let var const struct enum if elif else while for in loop
break continue return match use from as and or not true false nil defer new
sizeof`

Contextuales (sólo especiales en su posición, puedes usarlas como nombres):
`extern pub type test link cinclude csource op by self _ class interface is init
deinit super private then every after repeat swap auto tweak bench inline export`

## Gramática (resumen EBNF)

```
modulo      = { declaracion } ;
declaracion = funcion | struct | clase | interfaz | enum | "const" NOMBRE [":" tipo] "=" expr
            | ("let" | "var") NOMBRE [":" tipo] ["=" expr]
            | "use" ruta ["as" NOMBRE] | "from" ruta "use" ("*" | nombres)
            | "extern" (funcion_firma | struct) | "type" NOMBRE "=" tipo
            | "test" TEXTO bloque | ("link" | "cinclude" | "csource") TEXTO ;
funcion     = "fn" NOMBRE "(" [parametros] ")" ["->" tipo] cuerpo ;
cuerpo      = bloque | "=>" sentencia_simple ;
parametros  = parametro { "," parametro } [ "," "..." ] ;
parametro   = "self" | NOMBRE ":" tipo ;
struct      = "struct" NOMBRE [ NL INDENT { campo | funcion | operador } DEDENT ] ;
campo       = ["private"] NOMBRE { "," NOMBRE } ":" tipo [ "=" expr ] ;
clase       = "class" NOMBRE [ "is" tipo { "," tipo } ] [ NL INDENT { campo | funcion | operador | init } DEDENT ] ;
init        = ("init" | "deinit") "(" [parametros] ")" cuerpo ;
interfaz    = "interface" NOMBRE NL INDENT { "fn" NOMBRE "(" "self" { "," parametro } ")" ["->" tipo] NL } DEDENT ;
operador    = "op" ("+"|"-"|"*"|"/"|"%"|"=="|"<") "(" parametros ")" ["->" tipo] cuerpo ;
enum        = "enum" NOMBRE NL INDENT { NOMBRE ["=" expr] } DEDENT ;
bloque      = NL INDENT { sentencia } DEDENT | "=>" sentencia_simple ;
sentencia   = ("let"|"var") NOMBRE [":" tipo] ["=" expr]
            | "if" expr bloque { "elif" expr bloque } [ "else" bloque ]
            | "while" expr bloque | "loop" bloque
            | "for" NOMBRE ["," NOMBRE] "in" (expr | rango) ["by" expr] bloque
            | "match" expr NL INDENT { patrones "=>" (sentencia_simple | NL bloque) } DEDENT
            | sentencia_simple ;
sentencia_simple = "return" [expr] | "break" | "continue" | "defer" sentencia_simple
            | expr [ op_asignacion expr ] ;
rango       = [expr] (".." | "..=") [expr] ;
tipo        = NOMBRE ["." NOMBRE] | "*" tipo | "[" tipo "]" | "[" tipo ";" expr "]"
            | "{" tipo ":" tipo "}" | "fn" "(" [tipos] ")" ["->" tipo]
            | "List" "<" tipo ">" | "Map" "<" tipo "," tipo ">" | "Array" "<" tipo "," expr ">" | "Ptr" "<" tipo ">" ;
```

## Tipos

| Forma | Ejemplo | Tamaño |
|---|---|---|
| entero | `i8 i16 i32 i64 u8 u16 u32 u64` | 1–8 bytes |
| decimal | `f32 f64` | 4 / 8 bytes |
| lógico | `bool` | 1 byte |
| texto | `str` | 24 bytes (puntero, longitud, propiedad) |
| texto C | `cstr` | 8 bytes |
| puntero | `*T`, `*void` | 8 bytes |
| lista | `[T]` | 32 bytes + datos |
| arreglo fijo | `[T; N]` | `N × sizeof(T)` |
| mapa | `{K: V}` | 64 bytes + datos |
| función | `fn(A, B) -> R` | 8 bytes |
| struct / enum | definidos por el usuario | enum = 4 bytes |

## Reglas de conversión implícita

* Constante numérica sin tipo → cualquier tipo numérico compatible.
* Entero → entero (cualquier tamaño) y entero → decimal.
* `f32` ↔ `f64`.
* `nil` → puntero, función o `cstr`.
* `*T` ↔ `*void`.
* `str` ↔ `cstr`.
* Todo lo demás requiere `as` (p. ej. decimal → entero, enum ↔ entero).

## Aritmética mixta

El resultado toma el tipo "más grande": `i32 + i64 → i64`,
`i32 + f32 → f32`, `f32 + f64 → f64`. Una constante con decimales junto a
un entero produce `f64`.

## Semántica de valores

* Asignar o pasar un struct copia sus campos.
* `str`, listas y mapas son cabeceras ligeras: copiarlas comparte el contenido.
* Los parámetros son inmutables; `self` es un puntero (los métodos pueden
  modificar el valor).

## Pánicos (errores de ejecución)

Detienen el programa con código 101 y muestran `archivo.lich:línea`:
índice fuera de rango, clave inexistente en un mapa, `pop()` de lista vacía,
`assert` fallido, `panic(...)`, función sin `return`.

## Convenciones de estilo

* `snake_case` para funciones y variables, `PascalCase` para tipos,
  `MAYUSCULAS` para constantes.
* 4 espacios por nivel. `lich fmt` aplica el estilo oficial.
* Comentarios `##` encima de cada declaración pública.
