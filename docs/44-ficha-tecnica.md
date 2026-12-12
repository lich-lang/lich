# Ficha técnica completa

Estado de Lich **0.2.0 Alpha.0**: todo lo que tiene, cómo funciona, lo que no tiene,
lo que está en marcha y sus limitaciones conocidas. Leyenda:

* ✅ **Hecho y probado** (tiene pruebas automáticas o se ha comprobado a mano).
* 🟡 **Hecho, con matices** (funciona pero con límites, o sin pruebas en todas las plataformas).
* 🔧 **En marcha** (empezado o con el diseño decidido).
* ❌ **No existe** todavía.

---

## 1. Identidad

| | |
|---|---|
| Nombre | **Lich** (antes Lyra y Orvyn) · creador original: **ThLicht** |
| Versión | `0.2.0 Alpha.0` (canal Alpha: puede haber cambios incompatibles) |
| Licencia | MIT, con `NOTICE` de créditos y reglas de nombre/logo para forks |
| Idioma | palabras clave en inglés corto; mensajes, documentación y librería comentada **en español** |
| Paradigma | imperativo y orientado a objetos, con toques funcionales (lambdas, `then`, `map`/`filter`) |
| Tipado | **estático** con **inferencia local** (`let x = 5` es `int`) |
| Ejecución | **compilado a C** y de ahí a código máquina nativo; sin máquina virtual |
| Memoria | sin recolector de basura: arena para temporales + liberación explícita o `auto` |
| Extensión | `.lich` · proyecto: `lich.toml` · bloqueo de paquetes: `lich.lock` |

---

## 2. Cómo está construido

```text
 .lich ─► lexer ─► tokens ─► parser ─► AST ─► codegen (tipos + C) ─► .c ─► gcc/clang/zig ─► ejecutable
                                                     ▲
                              runtime en C (textos, listas, mapas, errores, gráficos...)
```

| Parte | Lenguaje | Tamaño aprox. | Estado |
|---|---|---|---|
| Compilador de referencia (`compiler/lichc`) | Python 3.10+ | ~8 600 líneas | ✅ |
| Compilador en Lich (`compiler/lich`) | Lich | ~500 líneas (lexer) | 🔧 lexer ✅, parser y codegen ❌ |
| Runtime (`runtime/`) | C11 | ~5 100 líneas | ✅ |
| Librería estándar (`std/`) | Lich (+ C) | 56 módulos, ~12 900 líneas | ✅ |
| Herramientas (`tools/`) | Lich | 11 herramientas | ✅ |
| Extensión VS Code | JavaScript sin dependencias | ~850 líneas | ✅ |
| Gramática tree-sitter | JS + C + `.scm` | 8 consultas, 10 pruebas | ✅ |

**Detalles del compilador:**

* ✅ Todo el programa (con sus módulos) se genera como **una sola unidad de C**: el
  compilador de C puede optimizar entre módulos (inlining global).
* ✅ **Caché** de análisis y de ejecutables: si el código no cambia, `lich run` no recompila.
* ✅ Directivas `#line`: los errores de C y el depurador apuntan a tu `.lich`.
* ✅ Recoge **hasta 12 errores** antes de parar, cada uno con su ayuda.
* ✅ Compiladores de C: **GCC**, **Clang**, **Zig** (y **TCC** para compilar rapidísimo).
* 🟡 Necesita **Python** para compilar (los programas compilados no lo necesitan).

---

## 3. Sintaxis

| Característica | Detalle | Estado |
|---|---|---|
| Bloques por indentación | 4 espacios (tab = 4); sin llaves ni `;` | ✅ |
| Bloque de una línea | `if x > 0 => print(x)` | ✅ |
| Comentarios | `//` o `#`; documentación con `##` encima de la declaración | ✅ |
| Continuación de línea | tras operador final (`+ - * / and or , = ?? |>`…), dentro de `( ) [ ] { }`, con `\` al final, o empezando por `.metodo(` | ✅ |
| Sintaxis para cualquier teclado | `list(1, 2)` en vez de `[...]`, `map("a" => 1)` en vez de `{...}`, `List<int>` en vez de `[int]`, `//` en vez de `#` | ✅ |
| Interpolación | `"Hola $nombre"`, `"$obj.campo"`, `"$(expr)"`, `"{expr}"`, `"{x:.2}"` con formato | ✅ |
| Textos crudos | `r"C:\ruta\{sin}"` | ✅ |
| Textos multilínea | `"""..."""` con sangría común eliminada | ✅ |
| Escapes | `\n \t \r \0 \\ \" \' \{ \} \$ \e \a \b \xHH \u{HHHH}` y `{{ }}` | ✅ |
| Números | `1_000_000`, `0xFF`, `0b1010`, `0o17`, `1.5e3` | ✅ |
| **Números con unidades** | `2s 500ms 1.5min 2h 90deg 1rad 50% 4kb 2mb 1gb` (se convierten al compilar) | ✅ |
| Caracteres | `'a'` es un byte (`u8`); sólo ASCII | 🟡 |
| Nombres con acentos | `let año = 2026`, `fn mañana()` | ✅ |

**Palabras reservadas:** `fn let var const struct enum if elif else while for in loop
break continue return match use from as and or not true false nil defer new sizeof`.

**Palabras contextuales** (sólo especiales en su sitio; puedes usarlas como nombres):
`class interface is extends implements init deinit super self private priv pub prop op
abstract extern type test bench link cinclude csource every after repeat swap auto tweak
then by requires ensures inline noinline hot cold unchecked export`.

---

## 4. Tipos

| Tipo | Detalle | Estado |
|---|---|---|
| Enteros | `i8 i16 i32 i64 u8 u16 u32 u64`, alias `int` (=i64), `uint`, `byte`, `usize`, `isize` | ✅ |
| Decimales | `f32 f64`, alias `float` (=f64) | ✅ |
| `bool`, `void` | | ✅ |
| `str` | UTF-8, inmutable; `ptr + len + propiedad` (24 bytes) | ✅ |
| `cstr` | texto de C (`const char*`), para interoperar | ✅ |
| Listas | `[T]` / `List<T>`: crecen solas, índices comprobados | ✅ |
| Arreglos fijos | `[T; N]` / `Array<T, N>`, en la pila | ✅ |
| Mapas | `{K: V}` / `Map<K, V>`: direccionamiento abierto; claves enteras o de texto | ✅ |
| Punteros | `*T` / `Ptr<T>`, `*void`, `&x`, `*p` | ✅ |
| Funciones | `fn(i32, i32) -> i32` | ✅ |
| `struct` | por valor (se copian), métodos, propiedades, operadores | ✅ |
| `class` | por referencia, herencia, `nil` posible | ✅ |
| `enum` | enteros con nombre, `.Variante` abreviado | ✅ |
| `interface` | contrato de métodos (punteros gruesos) | ✅ |
| Alias | `type Puntos = [i64]`; sirven de constructor: `Puntos(1, 2)`, `type Pos = Punto` → `Pos(1, 2)` | ✅ |
| **Genéricos de usuario** | `fn primero<T>(...)`, `struct Caja<T>` | ❌ ([LEP-0001](evolucion/LEP-0001-genericos.md)) |
| **Enums con datos** / `Option` / `Result` | como en Rust | ❌ ([LEP-0003](evolucion/LEP-0003-enums-con-datos.md)) |
| Tuplas | `(a, b)` como tipo | ❌ |
| Conversión | implícita entre enteros, entero→decimal, `f32`↔`f64`, `str`↔`cstr`, `nil`→puntero/clase; el resto con `as` | ✅ |

---

## 5. Expresiones y operadores

| Operadores | Estado |
|---|---|
| `+ - * / % **` (potencia), `- ~ & *` unarios | ✅ |
| `== != < > <= >=` (no encadenables: el compilador lo explica) | ✅ |
| `and or not`, `in`, `not in` (rangos, listas, mapas, textos) | ✅ |
| Bits `& | ^ << >>` | ✅ |
| Asignación `= += -= *= /= %= **= &= |= ^= <<= >>=` | ✅ |
| Rangos `a..b`, `a..=b`, `..b`, `a..`, con `by paso` en `for` | ✅ |
| `x if cond else y` (condicional en expresión) | ✅ |
| `a ?? b` (valor por defecto), `a?.b` y `a?.metodo()` (navegación segura) | ✅ |
| `datos then f then g` / `|>` (tubería) | ✅ |
| `x as T` (conversión), `obj is Clase`, `obj is not Clase` | ✅ |
| Lambdas `fn(x: int) => x * 2` | 🟡 **no capturan variables locales** |
| `==` entre listas | ✅ |
| `sizeof(T)`, `new T(...)` | ✅ |
| Sobrecarga de operadores `op + - * / % == <` | ✅ |
| Operador ternario `?:` de C, `!`, `&&`, `||` | ❌ a propósito (el compilador sugiere `not`, `and`, `or`) |

---

## 6. Control de flujo

| | Estado |
|---|---|
| `if` / `elif` / `else` (`else if` da un error con sugerencia) | ✅ |
| `while`, `loop` (infinito), `for x in ...`, `for i, x in lista`, `for k, v in mapa` | ✅ |
| `break`, `continue`, `return` | ✅ |
| `match` con valores, varios patrones (`1, 2 =>`), rangos (`3..9 =>`), enums (`.Rojo =>`), `else`/`_` | ✅ |
| `defer` (se ejecuta al salir del bloque) | ✅ |
| **`every 2s => ...` / `after 500ms => ...`** (temporizadores sin variables) | ✅ |
| **`repeat 3 => ...`**, **`swap a, b`** | ✅ |
| `match` con desestructuración de datos | ❌ (llega con los enums con datos) |
| Excepciones `try/catch` | ❌ por diseño: errores con `panic` o valores de retorno |
| `async/await`, corrutinas | ❌ |

---

## 7. Funciones

| | Estado |
|---|---|
| Parámetros con tipo, valores por defecto, argumentos con nombre (`f(x, alto: 3)`) | ✅ |
| Cuerpo de una línea `=> expr` con tipo de retorno deducido | ✅ |
| Variádicas sólo para `extern` de C (`...`) | 🟡 |
| Recursión | ✅ |
| **Contratos** `requires cond, "msg"` y `ensures cond` (`result`); activos en debug, gratis en release | ✅ |
| **`main` con argumentos con tipo**: analiza la línea de órdenes, opciones `--nombre`, banderas, `--help` y errores automáticos | ✅ |
| Funciones dentro de funciones | ❌ (el compilador sugiere una lambda) |
| Sobrecarga por tipos (dos `fn f` distintas) | ❌ |
| Atributos `@inline @noinline @hot @cold @unchecked @export` (o como palabras) | ✅ |

---

## 8. Programación orientada a objetos

| | Estado |
|---|---|
| `class` con campos, valores por defecto, métodos | ✅ |
| Constructor `init(...)`, destructor `deinit()` (con `free(obj)`) | ✅ |
| Construcción `Clase(a, b)` o con nombres `Clase(x: 1)` | ✅ |
| Herencia simple `class Perro is Animal` y llamada al padre con `super` | ✅ |
| Interfaces múltiples `class C is Base, Dibujable` | ✅ |
| Despacho virtual (sólo cuando hay redefinición: sin coste si no) | ✅ |
| **Métodos abstractos** (sin cuerpo) y comprobación de que las hijas los escriben | ✅ |
| **Propiedades calculadas** `prop area -> f64 => ...` (sólo lectura) | ✅ |
| `private` / `pub` en campos y métodos | ✅ |
| `obj is Clase` y conversión segura `obj as Clase` | ✅ |
| Métodos y propiedades en `struct` | ✅ |
| Herencia múltiple de clases | ❌ (se usan interfaces) |
| Métodos estáticos / de clase | ❌ (se usan funciones del módulo) |
| Genéricos en clases | ❌ |

---

## 9. Memoria

| | Estado |
|---|---|
| Textos y listas temporales en una **arena** que se libera sola | ✅ |
| `free(x)` para listas, mapas, objetos y punteros | ✅ |
| **`auto x = ...`**: se libera al salir del bloque | ✅ |
| Índices comprobados (error claro, no memoria corrupta); `--no-bounds` o `@unchecked` los quita | ✅ |
| Desbordamiento de pila detectado con mensaje | ✅ |
| Detección de acceso a `nil` con mensaje y traza | ✅ |
| Recolector de basura / conteo de referencias | ❌ por diseño |
| Destructores automáticos y propiedad (estilo Rust) | ❌ ([LEP-0004](evolucion/LEP-0004-destructores.md)) |
| Comprobación de «usar después de liberar» al compilar | ❌ |

---

## 10. Módulos, proyectos y paquetes

| | Estado |
|---|---|
| `use math`, `use vulkan as vk`, `from os use args, env`, `from m use *` | ✅ |
| Módulos propios: un archivo = un módulo; carpetas con `mod.lich` | ✅ |
| Proyecto `lich.toml`: nombre, versión, entrada, dependencias, perfiles debug/release, `[scripts]`, recursos | ✅ |
| Paquetes desde git: `lich add <nombre> <url>`, versiones fijadas en `lich.lock`, `tag` | ✅ |
| Entornos **virtuales** (`.lich-env`) y **global** (`~/.lich/global`) | ✅ |
| **Varias versiones de Lich instaladas a la vez** (`lich use`, `.lich-version`) | ✅ |
| Registro central de paquetes (como crates.io / PyPI) | ❌ |
| Asignar desde fuera a una variable `var` de otro módulo (`ajustes.volumen = 80`) | ✅ (`let`/`const` dan un error claro) |

---

## 11. Funciones únicas (lo que distingue a Lich)

| | Qué hace | Estado |
|---|---|---|
| `tweak VELOCIDAD = 320` | constante que **se cambia editando el código con el programa abierto** (modo debug) | ✅ |
| `every` / `after` | temporizadores en una línea | ✅ |
| Unidades | `2s`, `90deg`, `50%`, `4mb` | ✅ |
| `then` | tuberías legibles | ✅ |
| `dbg(expr)` | imprime archivo, línea, expresión, valor y tipo, y devuelve el valor | ✅ |
| `bench "nombre"` | medición de rendimiento integrada (`lich bench`) | ✅ |
| `test "nombre"` | pruebas integradas (`lich test`, `--filter`) | ✅ |
| `main` con argumentos | herramienta de terminal completa sin librerías | ✅ |
| `embed("archivo")` | archivo dentro del ejecutable | ✅ |
| JSON automático | `to_json(x)` / `from_json(Tipo, texto)` para cualquier tipo | ✅ |
| Contratos | `requires` / `ensures` | ✅ |
| Shaders en Lich | módulo `spirv`: SPIR-V sin Vulkan SDK | ✅ |
| Errores en español | con ayuda, códigos y `lich explain` | ✅ |
| Sintaxis para cualquier teclado | alternativas sin `{ } [ ] #` | ✅ |

---

## 12. Errores y diagnóstico

* ✅ **41 códigos de error** (`E0001`–`E0903`) con título, explicación, ejemplo incorrecto
  y corregido (`lich explain E0201`).
* ✅ Formato tipo compiladores modernos: línea subrayada, `= nota:`, `= ayuda:` con el
  arreglo y sugerencias «¿quisiste decir…?».
* ✅ Tres formatos: `human`, `short` (editores) y `github` (anotaciones en Actions).
* ✅ Errores en ejecución (*pánicos*) con archivo, línea de Lich y **traza de llamadas**
  (modo debug), código de salida 101.
* ✅ Avisos (`aviso[W...]`) además de errores.
* 🟡 Algunos errores del compilador de C pueden aparecer si Lich genera C inválido (es un
  fallo de Lich: se reporta con `lich build --emit-c`). No hay casos conocidos abiertos
  (el de operar sobre el resultado de una `prop` se corrigió en 0.1.1).

---

## 13. Librería estándar (56 módulos)

| Área | Módulos | Lo que incluye |
|---|---|---|
| Básicos | `math` `rand` `time` `datetime` | vectores Vec2/Vec3/Vec4, Mat4, Rect, interpolación; xoshiro256**; cronómetros; fechas con formato |
| Texto | `text` `regex` `encoding` `hash` | constructor de textos, tablas, ajuste de línea; regex con UTF-8, grupos con nombre y retrospección; base64, hex, URL; SHA-256, CRC32, FNV-1a |
| Archivos y sistema | `fs` `path` `os` `process` `io` `log` `zip` | archivos, carpetas, recorrido; rutas; entorno; procesos; entrada; registro; .zip |
| Terminal | `term` `cli` | colores, menús, barras de progreso; argumentos |
| Datos | `json` `csv` `data` `stats` `store` `sql` | JSON; CSV; tablas tipo DataFrame; estadística; clave-valor en archivo; **SQLite, PostgreSQL, MySQL** |
| Imágenes | `image` | PNG (leer y escribir), ICO, recortar, escalar, mezclar |
| Juegos 2D | `game` `scene` `sprite` `tilemap` `physics` `particles` `tween` `profile` `pool` `light` `camera` `anim` `seq` `nav` `audio` `input` `save` `res` `loc` `debug` `menu` | ventana, dibujo, texto Unicode, entrada, mandos, sonido, cámara; escenas y entidades; animaciones; mapas; física; partículas; suavizados; perfilador por zonas; pools de casillas; luces y sombras 2D; cámara completa y parallax; animaciones fluidas; secuencias; mundo físico; Tiled; A*; audio con grupos y streaming; controles por acciones; partidas; recursos; idiomas; depuración con consola y grabación; menús y HUD |
| Interfaces | `ui` `app` | interfaz inmediata (botones, campos, listas, pestañas, desplazamiento); apps con pantallas, secciones, diálogos y ajustes |
| 3D | `gfx` | OpenGL: modelos OBJ, formas, luces, niebla, cámaras |
| GPU moderna | `vulkan` `spirv` | Vulkan 2D: rectángulos, texto, formas suavizadas, shaders propios |
| Red | `net` `web` | TCP/UDP; servidor HTTP con rutas, cliente HTTP |
| Concurrencia | `thread` | hilos, cerrojos, operaciones atómicas |
| Bajo nivel | `mem` | memoria cruda para motores y FFI |
| Interop | `python` `raylib` | usar Python y sus librerías; raylib |

**Limitaciones de la librería:**

* 🟡 `vulkan` es **sólo 2D** (rectángulos, formas, texto, shaders a pantalla completa): no
  hay buffers de vértices, texturas ni 3D. Ventana sólo en Windows.
* 🟡 `gfx` usa OpenGL clásico (listas de visualización), no shaders modernos.
* 🟡 `game`, `ui`, `app` usan OpenGL + GDI en Windows; en Linux/macOS necesitan raylib.
* ✅ `game` dibuja por lotes (buffers de vértices, con respaldo para OpenGL 1.1), con atlas
  automático de imágenes y letras, sin límite de imágenes ni de tamaños de letra, y recorta
  lo que no se ve. Contadores: `game.draw_calls()`, `vertices()`, `texture_switches()`,
  `culled()` (sólo en Windows) y `allocations()`.
* ✅ Bucle de juego: paso fijo con interpolación (`fixed_update`, `alpha`), límite de FPS
  preciso (`target_fps`), pausa y cámara lenta que también respetan `every`/`after`.
* ✅ Dibujo 2D: origen y volteo de sprites, orden por capa y por Y, cuatro modos de mezcla,
  polígonos, arcos, Bézier, degradados, 9-slice, lienzos, resolución virtual con escalado
  entero, efectos de pantalla, shaders 2D (propios e incluidos), luces con sombras (`light`)
  y texto con fuentes TTF, ajuste de línea, contorno, sombra y color por trozo.
* ✅ Cámara y animación: `camera` (suavizado independiente de los FPS, zona muerta,
  anticipación, límites, zoom a un punto, temblor, transiciones, pantalla dividida y
  parallax), `anim` (fundido entre fotogramas y animaciones, eventos, estiramiento,
  Aseprite), `seq` (secuencias) y emisores de partículas con curvas y presets.
* ✅ Física y mundo: `physics.World` (cajas, círculos, cápsulas, polígonos, rampas,
  plataformas de un sentido, capas, disparadores, eventos, rayos, consultas, barrido para
  balas, rejilla espacial), controladores `Platformer` y `TopDown`, mapas de Tiled con
  trozos precargados, autotiles y casillas animadas, y `nav` (A*, línea y campo de visión).
* ✅ Sonido, entrada y datos: `audio` (grupos, OGG/WAV en streaming, fundidos, bucles con
  inicio, tono, posición), `input` (acciones, ejes, varios mandos, remapeo guardado, ratón
  relativo), `save` (ranuras, versión, escritura segura), `res` (caché, carga en segundo
  plano, recarga en caliente), entidades con grupos y componentes, y `loc` (idiomas).
* 🟡 Física: las formas no giran (sin rotación de cuerpos ni articulaciones).
* 🟡 Con raylib: el orden por capa/Y no se aplica (se dibuja en orden de llegada),
  `BLEND_SCREEN` se aproxima con suma de colores, los lienzos no se anidan y los JPG
  dependen de cómo se compiló raylib.
* 🟡 `sql`: SQLite se prueba en cada versión; PostgreSQL y MySQL usan sus bibliotecas
  oficiales pero no tienen pruebas automáticas.
* 🟡 `image` sólo lee PNG (no JPEG ni WebP); `game.load_image` sí abre JPG (y en Windows GIF y TIF).
* 🟡 `zip` guarda sin comprimir (método *store*) y no descomprime.
* 🟡 `web` y `net`: sin HTTPS/TLS.
* ✅ `process.start` lanza programas en segundo plano (`running`, `wait`, `kill`); `process.spawn` sigue esperando a que terminen.
* ❌ Canales entre hilos (`chan`), `async`.

---

## 14. Interoperabilidad

| | Estado |
|---|---|
| Llamar a C: `extern fn`, `extern struct`, `link "lib"`, `cinclude "x.h"`, `csource "x.c"` | ✅ |
| Usar Python y sus librerías (`numpy`, `pandas`...) desde Lich | ✅ (necesita Python instalado) |
| **Bibliotecas Lich para otros lenguajes**: `lich build --lib` crea `.dll/.so` + `.h` y envoltorios para **Python, C#, C++** (y uso desde Rust) | ✅ |
| Llamar a C++ directamente | ❌ (a través de una capa en C) |

---

## 15. Plataformas

| Destino | Estado |
|---|---|
| Windows x64 | ✅ probado (también en GitHub Actions) |
| Windows ARM64 (Snapdragon) | ✅ probado (nativo con Zig) |
| Linux x64 / ARM64 | 🟡 compila (con Zig); comprobación de tipos en CI; sin pruebas de ejecución |
| macOS ARM64 / x64 | 🟡 compila (con Zig); sin pruebas |
| WebAssembly | 🟡 compila programas de consola (WASI); los gráficos necesitan una capa propia en JavaScript |
| Android / iOS | ❌ |

---

## 16. Herramientas

**Orden `lich`:** `new` (plantillas *app, game, platformer, topdown, web, desktop, engine, lib*), `init`, `run`,
`build` (`--release`, `--debug`, `--native`, `--no-bounds`, `--target`, `--lib`, `--lto`,
`--cc`, `--emit-c`), `check` (`--json`, `--error-format`), `test` (`--filter`), `bench`,
`watch`, `fmt`, `clean`, `repl`, `explain`, `std`, `doc`, `docs`, `task`, `bump`, `dist`,
`targets`, `versions`, `use`, `which`, `env`, `add`, `remove`, `list`, `install`, `update`,
`doctor`, `info`, `version`, `upgrade`, `config`, `prepare`, `completions`, `tokens`,
`ast`, `emit`, `ide`.

| Herramienta | Estado |
|---|---|
| Formateador `lich fmt` | ✅ |
| REPL `lich repl` | ✅ |
| Recompilar al guardar `lich watch` | ✅ |
| Documentación sin conexión `lich docs` (44 capítulos, buscador, tema claro/oscuro) | ✅ |
| Autocompletado de la terminal (PowerShell, bash) | ✅ |
| Depurador propio | ❌ (se usa gdb a través de VS Code) |
| Perfilador | ✅ módulo `profile`: zonas por fotograma, `report()` y `game.draw_profile()` |
| Servidor de lenguaje LSP estándar | ❌ (VS Code usa `lich ide` / `check --json`) |

---

## 17. Editores

| Editor | Lo que tiene | Estado |
|---|---|---|
| **VS Code** | resaltado, errores en vivo con arreglos rápidos, autocompletado (std, miembros, módulos), información al pasar el ratón, ir a definición, esquema, símbolos del proyecto, referencias, **renombrar** (local o global), ayuda de firmas, **CodeLens** (ejecutar/depurar/probar), **explorador de pruebas**, **tareas** con detección de errores, **depuración con gdb**, versiones y entornos en la barra de estado, temas Gótico y Pergamino, fragmentos | ✅ (depurador sin prueba completa) |
| **Scrakk Studio** | paquete de idioma tree-sitter: colores, ámbitos, símbolos, plegado, sangría, inyecciones (SQL, Python, JSON), objetos de texto, paréntesis de colores | ✅ generado (sin probar dentro de Scrakk) |
| Neovim, Helix, Zed | la misma gramática tree-sitter (instrucciones en [Editores](31-editores.md)) | 🟡 |
| IDE propio | — | ❌ retirado a propósito |

---

## 18. Rendimiento

Medido con el mismo programa en 5 lenguajes (ARM64 nativo, mejor de 3): Lich queda a
**×1,52 de C** en el total, **por delante de JavaScript (×1,87) y C# (×2,06)**; Python a
×39,6. Al nivel de C en llamadas a funciones, cálculo numérico y ordenación; más lento
(×2–5) en listas, textos y mapas por las comprobaciones de seguridad. Detalle en
[Rendimiento](19-rendimiento.md).

Para juegos 2D, `tools/bench_juego.lich` mide seis escenas (sprites, rectángulos, textos,
partículas, colisiones y un mapa grande) en FPS, tiempo medio, percentil 99 y memoria.
En Windows ARM64 con GPU Adreno X1-45, el renderizador por lotes de 0.2.0 (atlas
automático y recorte de lo que no se ve) pasa de 73 a más de 1 400 FPS con 10 000
sprites, de 136 a ~500 con 5 000 textos y de 32 a ~2 500 con un mapa de 500x500.

---

## 19. Calidad y pruebas

* ✅ 55 pruebas automáticas: programas con salida esperada, 15 errores de compilación
  esperados, 13 ejemplos que deben compilar y las pruebas de cada módulo de `std`.
* ✅ 87 ejemplos de la documentación se compilan en cada versión (`check_docs`).
* ✅ El lexer escrito en Lich produce los mismos tokens que el de Python en los 90 archivos
  del proyecto (`selfhost`).
* ✅ La gramática tree-sitter analiza sin errores todo el código del proyecto.
* ✅ GitHub Actions: pruebas en Windows y comprobación de tipos en Linux en cada cambio;
  publicación automática de instaladores al subir una etiqueta.

---

## 20. Instalación y distribución

* ✅ Instalador de Windows (universal, x64 y ARM64) sin permisos de administrador; versión
  portátil; varias versiones conviven; desinstalación por versión.
* ✅ Instala la extensión de VS Code, el paquete para Scrakk y la documentación.
* ✅ `lich dist` empaqueta una app (ejecutable + recursos) en un .zip.
* 🟡 Necesita un compilador de C (GCC/MSYS2 o Zig) y Python: el instalador ayuda a
  conseguirlos, pero no los incluye.
* ❌ Instaladores para Linux y macOS; paquetes en winget/Homebrew.

---

## 21. Limitaciones y rarezas conocidas (resumen)

1. El compilador depende de **Python** (autohospedaje en marcha).
2. **Sin genéricos** de usuario ni **enums con datos**.
3. **Las lambdas no capturan** variables locales.
4. Listas y mapas son **cabeceras**: una copia hecha antes de que el original crezca no ve
   los elementos nuevos.
5. Un `{` o `$` seguido de texto dentro de un texto se interpreta como interpolación si
   parece una expresión: usa `\{`, `\$` o un texto crudo `r"..."`.
6. En `main(...)`, los parámetros **con valor por defecto** son opciones `--nombre`; sólo
   los que no tienen valor son posicionales.
7. Gráficos de ventana y Vulkan sólo en **Windows**; Vulkan sólo **2D**.
8. Sin HTTPS, `zip` sin compresión (JPEG ya se carga en `game`).
9. Plataformas distintas de Windows **sin pruebas de ejecución automáticas**.

---

## 22. En marcha y hoja de ruta

| Versión | Contenido |
|---|---|
| **0.1.x** (ahora) | pruebas automáticas en Linux/macOS, parser escrito en Lich (fase 2), arreglos que lleguen de los usuarios |
| 0.2 | lambdas con captura, `image` con JPEG, más Vulkan (texturas, vértices) |
| 0.3 | **genéricos**, **enums con datos**, `Option`/`Result`, servidor LSP estándar |
| 0.4 | destructores automáticos y propiedad, canales entre hilos, módulo `gpu` (OpenGL 3.3) |
| 0.5 | backend gráfico nativo en Linux y macOS, HTTPS, registro de paquetes |
| **1.0** | compilador **autohospedado** en un solo ejecutable, especificación formal, versión Stable |

Las propuestas detalladas están en [docs/evolucion](evolucion/README.md) y la hoja de ruta
en `ROADMAP.md`.
