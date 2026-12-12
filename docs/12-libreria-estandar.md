# Librería estándar

Todos los módulos están escritos en Lich (carpeta `std/`): puedes leerlos,
aprender de ellos y mejorarlos.

| Módulo | Para qué |
|---|---|
| [`math`](#math) | matemáticas, vectores, matrices, rectángulos |
| [`os`](#os) | argumentos, entorno, procesos |
| [`time`](#time) | relojes, pausas, cronómetros |
| [`rand`](#rand) | números aleatorios |
| [`fs`](#fs) | archivos y carpetas |
| [`io`](#io) | entrada por consola |
| [`mem`](#mem) | memoria de bajo nivel |
| [`game`](13-framework-juegos.md) | ventanas, dibujo 2D, entrada, sonido |
| [`ui`](14-framework-escritorio.md) | interfaces de escritorio |
| [`gfx`](15-graficos-3d.md) | gráficos 3D y OpenGL |
| [`web`](16-framework-web.md) | servidor HTTP, JSON, cliente |
| [`raylib`](13-framework-juegos.md#otras-plataformas) | integración con raylib |
| [`json`](#json) | leer y escribir JSON |
| [`text`](#text) | constructor rápido de textos, tablas, formato |
| [`path`](#path) | rutas de archivos |
| [`term`](#term) | colores, cursor, teclas, menús, barras de progreso |
| [`cli`](#cli) | argumentos de programas de terminal |
| [`encoding`](#encoding-y-hash) / [`hash`](#encoding-y-hash) | base64, hex, URL / SHA-256, CRC32, FNV |
| [`datetime`](#datetime) | fechas y horas |
| [`thread`](#thread) | hilos, cerrojos, atómicos |
| [`process`](#process-y-log) / [`log`](#process-y-log) | ejecutar programas / registro de eventos |
| [`csv`](#csv) | hojas de cálculo |
| [`net`](#net) | sockets TCP y UDP |
| [`sprite` `physics` `tween` `tilemap` `particles`](13-framework-juegos.md#kit-para-juegos) | kit para juegos |
| [`scene`](34-apps-y-escenas.md) | **nuevo:** juegos con escenas y entidades (clases) |
| [`app`](34-apps-y-escenas.md) | **nuevo:** aplicaciones con pantallas y navegación |
| [`vulkan`](35-vulkan.md) | **nuevo:** gráficos Vulkan con shaders SPIR-V |
| [`data`](33-datos.md) | **nuevo:** tablas de datos (CSV, filtrar, agrupar, estadística) |
| [`stats`](33-datos.md) | **nuevo:** estadística y regresión |
| [`store`](33-datos.md) | **nuevo:** base de datos clave-valor en un archivo |
| [`python`](36-interoperabilidad.md) | **nuevo:** usar Python y sus librerías desde Lich |

Ejecuta `lich std` para ver la lista y `lich doc <módulo>` para la referencia
completa de cualquiera, generada de sus comentarios `##`.

## math

```lich
use math
```

**Constantes:** `PI`, `TAU`, `E`, `DEG` (grados→radianes).

**Funciones (f64):** `sqrt`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`,
`atan2(y, x)`, `pow(b, e)`, `exp`, `log`, `log10`, `log2`, `floor`, `ceil`,
`round`, `trunc`, `hypot(x, y)`, `fmod(a, b)`, `lerp(a, b, t)`, `sign(x)`,
`radians(g)`, `degrees(r)`, `approx(a, b)`, `smoothstep(e0, e1, x)`.

**`Vec2`** (`x, y: f32`) — crear con `math.v2(x, y)` o `math.Vec2(x, y)`.
Operadores `+ - * / ==`. Métodos: `dot`, `length`, `length2`, `distance`,
`normalized`, `rotated(rad)`, `angle`, `lerp(o, t)`, `neg`.

**`Vec3`** (`x, y, z: f32`) — `math.v3(...)`. Operadores `+ - * / ==`.
Métodos: `dot`, `cross`, `length`, `normalized`, `lerp`, `neg`.

**`Vec4`** (`x, y, z, w`) — operadores `+ *`.

**`Mat4`** (`m: [f32; 16]`, columna mayor como OpenGL) — `Mat4.identity()`,
`Mat4.translate(v)`, `Mat4.scale(v)`, `Mat4.rotate_x(rad)`,
`Mat4.rotate_y(rad)`, `Mat4.perspective(fov, aspecto, cerca, lejos)`,
`Mat4.look_at(ojo, objetivo, arriba)`, operador `*`, `transform(v)`.

**`Rect`** (`x, y, w, h`) — `contains(px, py)`, `overlaps(otro)`, `center()`.

```lich
let a = math.v2(3, 4)
print(a.length())                      # 5.0
let mvp = math.Mat4.perspective(1.0, 16.0 / 9, 0.1, 100) * math.Mat4.translate(math.v3(0, 0, -5))
```

## os

| Función | Descripción |
|---|---|
| `os.args() -> [str]` | argumentos (el primero es el programa) |
| `os.env(nombre) -> str` | variable de entorno (`""` si no existe) |
| `os.exit(código)` | termina el programa |
| `os.run(comando) -> i64` | ejecuta un comando del sistema |
| `os.platform() -> str` | `"windows"`, `"linux"`, `"macos"`, `"android"`, `"web"` |
| `os.is_windows() -> bool` | |
| `os.memory_used() -> i64` | bytes de RAM que usa el programa ahora (`-1` si el sistema no lo dice, p. ej. en macOS) |
| `os.memory_peak() -> i64` | máximo de RAM que ha usado desde que empezó |

## time

| Función | Descripción |
|---|---|
| `time.now() -> f64` | segundos de alta precisión (para medir) |
| `time.unix() -> i64` | segundos desde 1970 |
| `time.sleep(ms)` | pausa |
| `time.Stopwatch.start()` | cronómetro: `.seconds()`, `.ms()`, `.reset()` |

## rand

| Función | Descripción |
|---|---|
| `rand.int(a, b) -> i64` | entero en `[a, b)` |
| `rand.float() -> f64` | decimal en `[0, 1)` |
| `rand.range(a, b) -> f64` | decimal en `[a, b)` |
| `rand.chance(p) -> bool` | `true` con probabilidad `p` |
| `rand.seed(s)` | fija la semilla (secuencia reproducible) |
| `rand.bits() -> u64` | 64 bits aleatorios |

Generador: xoshiro256** (rápido y de alta calidad; no criptográfico).

## fs

| Función | Descripción |
|---|---|
| `fs.read(ruta) -> str` | contenido completo (`""` si no existe) |
| `fs.read_lines(ruta) -> [str]` | líneas |
| `fs.write(ruta, texto) -> bool` | crea/reemplaza |
| `fs.append(ruta, texto) -> bool` | añade al final |
| `fs.exists(ruta)`, `fs.remove(ruta)`, `fs.mkdir(ruta)` | |
| `fs.list(carpeta) -> [str]` | nombres de archivos |
| `fs.ext(ruta) -> str` | extensión (`"png"`) |

Los archivos binarios funcionan igual: un `str` puede contener cualquier byte.

## io

| Función | Descripción |
|---|---|
| `io.input(mensaje) -> str` | muestra un mensaje y lee una línea |
| `io.input_int(mensaje) -> i64` | igual, convertido a número |
| `io.read_line() -> str` | lee una línea |
| `io.read_all() -> str` | toda la entrada estándar |
| `io.flush()` | vacía la salida |

## mem

| Función | Descripción |
|---|---|
| `mem.alloc(n) -> *u8` | reserva `n` bytes a cero |
| `mem.free(p)` | libera |
| `mem.copy(dst, src, n)` | copia bytes |
| `mem.fill(dst, valor, n)` | rellena |
| `mem.equal(a, b, n) -> bool` | compara |
| `mem.temp_used() -> i64` | bytes usados por el arena temporal |

## json

```lich
use json
let v = json.parse(fs.read("config.json"))
print(v.get("titulo").as_str(), v.path("ventana.ancho").as_int())
for i in 0..v.get("niveles").len() => print(v.get("niveles").at(i).as_str())

var o = json.object()
o.set("nombre", json.str("Ana"))
o.set("puntos", json.int(120))
o.set("tags", json.str_array(["a", "b"]))
fs.write("guardado.json", o.pretty())
```

`Value`: `get(k)`, `at(i)`, `path("a.b.0")`, `has(k)`, `len()`, `as_str()`,
`as_int()`, `as_float()`, `as_bool()`, `str_or(d)`, `int_or(d)`, `is_null()`,
`is_object()`... `set(k, v)`, `push(v)`, `stringify()`, `pretty()`, `free()`.
Errores de lectura: `json.parse_error(texto)` devuelve el mensaje y la posición.

## text

```lich
var b = text.Builder()                 # acumula sin copias: O(n)
for i in 0..10000 => b.add("{i},")
let s = b.done()
print(text.table([["Nombre", "Edad"], ["Ana", "31"]]))
print(text.wrap(parrafo, 60), text.thousands(1234567), text.bytes_size(1536), text.duration(3725))
print(text.distance("gato", "pato"))   # 1 (Levenshtein)
```

## path

`join(a, b, ...)`, `dir`, `base`, `stem`, `ext`, `with_ext`, `normalize`,
`is_abs`, `abs`, `cwd`, `chdir`, `home`, `sep`.

## term

```lich
print(term.green("✓ listo"), term.bold("importante"), term.rgb("hola", 255, 120, 0))
if term.confirm("¿Continuar?") => ...
let nombre = term.ask("Nombre", "Ana")
let i = term.menu("Elige", ["Nuevo", "Abrir", "Salir"])   # con flechas
term.progress(0.42, "Copiando")
print(term.box("Mensaje\nimportante", " Aviso "))
let k = term.key()       # tecla sin Enter: term.KEY_UP, KEY_ENTER...
```

También: `clear`, `move(col, fila)`, `hide_cursor`, `width`, `height`,
`key_ready`, `spinner`, `strip`. Los colores se desactivan solos si la salida
no es una terminal o existe `NO_COLOR`.

## cli

```lich
var app = cli.App("convertir", "Convierte imágenes")
app.flag("verbose", "v", "muestra más información")
app.option("salida", "o", "carpeta de salida", "out")
app.positional("archivo", "imagen a convertir")
let a = app.parse()       # --help, --version y errores automáticos
print(a.pos(0), a.get("salida"), a.has("verbose"))
```

## encoding y hash

`encoding.base64`, `from_base64`, `hex`, `from_hex`, `url` ·
`hash.sha256(s)` (hex), `hash.crc32(s)`, `hash.fnv(s)`.

## datetime

```lich
let ahora = datetime.now()
print(ahora.format("%d/%m/%Y %H:%M"), ahora.weekday_name(), ahora.month_name())
let cita = datetime.date(2027, 1, 15, 10, 30)
print(cita.diff(ahora) / 86400, "días")
```

## thread

```lich
use thread

var total: i64 = 0
var cerrojo = thread.mutex()
fn trabajar(id: i64)
    thread.atomic_add(&total, 1)
    cerrojo.lock()
    # ... modificar listas o mapas compartidos ...
    cerrojo.unlock()

fn main()
    var hs: [thread.Thread] = []
    for i in 0..thread.cpu_count() => hs.push(thread.spawn(trabajar, i))
    for h in hs => h.join()
```

Cada hilo tiene su propio arena temporal para textos. Protege con un `Mutex`
lo que compartan varios hilos.

## process y log

```lich
let r = process.run("git --version")
if r.ok() => print(r.output.trim())
log.info("servidor listo")          # 10:04:13 INFO  servidor listo
log.set_file("app.log")
log.set_level(log.DEBUG)
```

Tres formas de lanzar otro programa:

| Función | ¿Espera? | Para qué |
|---|---|---|
| `process.run(orden) -> Result` | sí | capturar su salida (`r.output`) y su código (`r.code`) |
| `process.spawn(exe, args) -> i64` | sí | que use tu consola; devuelve el código de salida |
| `process.start(exe, args) -> Proc` | **no** | dejarlo en segundo plano mientras tu programa sigue |

Un `Proc` tiene `ok()` (¿se lanzó?), `running()` (¿sigue en marcha?, sin esperar),
`wait()` (espera y devuelve el código), `kill()` (lo detiene) y `pid`. Con
`process.start(exe, args, capture: true)` lo que escribe el programa no sale en tu
consola: `p.read()` devuelve lo nuevo sin esperar (para enseñar su progreso) y
`p.output()` todo lo escrito (completo tras `wait()`):

```lich
use process
use os

fn main()
    let exe = "cmd" if os.is_windows() else "sh"
    let args = ["/c", "ping -n 2 127.0.0.1 >nul"] if os.is_windows() else ["-c", "sleep 1"]
    let p = process.start(exe, args)
    if not p.ok() => panic("no se pudo lanzar $exe")
    var vueltas = 0
    while p.running() => vueltas += 1      # tu programa sigue trabajando
    print("terminó con el código {p.wait()} (pid {p.pid})")
```

## csv

`csv.parse(texto)` → `[[str]]` (admite comillas y comas dentro de campos);
`csv.write(filas)` → texto.

## net

```lich
let srv = net.listen(9000)            # TCP
let c = srv.accept()
c.send_line("hola")
let u = net.udp(9001)                 # UDP, ideal para juegos en red
u.nonblocking()
u.send_to("127.0.0.1", 9002, "x=10 y=20")
let p = u.recv()                      # p.data, p.host, p.port
```

## fs (ampliado)

Además de lo anterior: `is_dir`, `size`, `modified`, `rename`, `copy`,
`write_lines`, `walk(carpeta, "*.png")` (busca en subcarpetas).

## Módulos nuevos

| Módulo | Para qué | Capítulo |
|---|---|---|
| `sql` | SQLite, PostgreSQL y MySQL con la misma API | [Bases de datos](42-bases-de-datos.md) |
| `regex` | expresiones regulares (UTF-8, grupos con nombre, retrospección) | [Texto e imágenes](43-texto-e-imagenes.md) |
| `image` | PNG e iconos: cargar, crear, recortar, escalar, guardar | [Texto e imágenes](43-texto-e-imagenes.md) |
| `spirv` | construir shaders de GPU desde Lich | [Texto e imágenes](43-texto-e-imagenes.md) |
| `zip` | crear archivos .zip (`zip.Writer`: `add`, `add_file`, `add_dir`, `save`) | — |
| `process` | `process.run(orden)` con salida y código; `process.spawn(exe, args)`; `process.start(exe, args)` sin esperar | — |
| `audio` | grupos de volumen, música OGG/WAV en streaming, fundidos, bucles, tono, sonido posicional | [Juegos](13-framework-juegos.md#sonido-completo-audio) |
| `input` | controles por acciones, ejes, varios mandos, remapeo guardado | [Juegos](13-framework-juegos.md#controles-por-acciones-input) |
| `save` | partidas en ranuras, con versión, escritura segura y recuperación | [Juegos](13-framework-juegos.md#partidas-guardadas-save) |
| `res` | caché de recursos, carga en segundo plano y recarga en caliente | [Juegos](13-framework-juegos.md#recursos-res) |
| `loc` | textos en varios idiomas con parámetros y plurales | [Juegos](13-framework-juegos.md#idiomas-loc) |
| `nav` | A* con costes, línea de visión y campo de visión en rejillas | [Juegos](13-framework-juegos.md#navegación-nav) |
| `camera` | cámara 2D completa (suavizado, zona muerta, anticipación, límites, zoom a un punto, temblor, transiciones, pantalla dividida) y parallax | [Juegos](13-framework-juegos.md#cámara-completa-camera) |
| `anim` | animaciones fluidas: estados, fundidos, eventos por fotograma, estiramiento, Aseprite | [Juegos](13-framework-juegos.md#animaciones-fluidas-anim) |
| `seq` | secuencias de valores, esperas y llamadas | [Juegos](13-framework-juegos.md#secuencias-seq) |
| `light` | luces 2D con sombras de paredes: `light.Layer(ambient)`, `add`, `wall`, `move`, `camera`, `draw` | [Juegos](13-framework-juegos.md#luces-2d-light) |
| `pool` | casillas reutilizables para balas y partículas: `pool.Pool(500)`, `spawn()`, `release(i)`, `alive()`, `count()` | [Juegos](13-framework-juegos.md#sin-reservar-memoria-en-el-bucle) |
| `profile` | perfilador: `profile.zone("fisica")` … `.end()`, `profile.frame()`, `profile.report()`, `ms`, `p99_ms`, `calls` | [Rendimiento](19-rendimiento.md#perfilador-integrado-profile) |

`path.join` usa el separador del sistema en toda la ruta (en Windows, `\`).
