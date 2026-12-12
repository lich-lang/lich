# Framework de juegos: `game`

`game` abre ventanas, dibuja en 2D con aceleración por GPU (OpenGL), lee
teclado y ratón, muestra texto suavizado, carga imágenes y reproduce sonido.
**No necesita instalar nada**: usa lo que ya trae Windows.

```
lich new mi_juego -t game
```

## El bucle de juego

```lich
use game

fn main()
    game.open(800, 600, "Mi juego")       # ancho, alto, título
    while game.running()                  # false cuando se cierra la ventana
        let dt = game.dt()                # segundos desde el fotograma anterior
        # 1) actualizar lógica
        # 2) dibujar
        game.clear(game.DARK)
        game.text("Hola", 20, 20, 32, game.WHITE)
        game.present()                    # mostrar el fotograma
    game.close()
```

Multiplica las velocidades por `dt` para que el juego vaya igual en
cualquier equipo: `x += velocidad * dt`. La sincronización vertical está
activada (60 FPS típicos); `game.vsync(false)` la desactiva.

### Paso fijo, límite de FPS, pausa y cámara lenta

Con `dt` variable, la física cambia un poco según los FPS (un salto puede llegar más o
menos alto). `game.fixed_update(hz, funcion)` llama a tu función con un paso **siempre
igual** (1/hz segundos), las veces que haga falta para seguir al reloj. Para que se vea
suave entre dos pasos, dibuja en un punto intermedio con `game.alpha()`:

```lich
use game
use math

var x = 0.0
var prev_x = 0.0

fn actualizar(dt: f32)                # siempre 1/60 s
    prev_x = x
    x += 120 * dt
    if x > 640 => x = 0

fn main()
    game.open(640, 200, "Paso fijo")
    game.vsync(false)
    game.target_fps(144)              # límite preciso (0 = sin límite)
    while game.running()
        if game.key_pressed(game.KEY_P) => game.pause(not game.paused())
        game.time_scale(0.25 if game.key_down(game.KEY_SHIFT) else 1.0)   # cámara lenta
        game.fixed_update(60, actualizar)
        game.clear(game.DARK)
        game.circle(math.lerp(prev_x, x, game.alpha() as f64), 100, 12, game.CYAN)
        game.present()
    game.close()
```

* `fixed_update` hace como mucho 5 pasos por fotograma (si el equipo va muy lento, el
  juego se ralentiza en vez de congelarse). Llámalo una vez por fotograma.
* `game.pause(true)` deja `dt()` a 0; `game.time_scale(0.5)` va a media velocidad.
  `every` y `after` también se paran o van más lentos. Para menús que deben seguir
  funcionando usa `game.real_dt()`. `game.game_time()` es el tiempo de juego total.
* Como las lambdas aún no capturan variables locales, la función del paso fijo es una
  función normal que usa variables del módulo o los campos de tus objetos.

### Sin reservar memoria en el bucle

`game.allocations()` dice cuántas veces se reservó memoria del montón en el último
fotograma (también sale en `game.draw_profile`). Los textos temporales no cuentan: van
a una arena que se vacía sola en cada vuelta del bucle. Crear listas u objetos nuevos en
cada fotograma sí cuenta; para balas y partículas usa un **pool**, que reutiliza casillas:

```lich
use game
use pool

struct Bala
    x: f64
    y: f64

fn main()
    game.open(640, 360, "Balas")
    var libres = pool.Pool(200)
    var balas: [Bala] = []
    for i in 0..libres.cap => balas.push(Bala(0, 0))
    while game.running()
        if game.key_down(game.KEY_SPACE)
            let i = libres.spawn()            # -1 si no quedan casillas
            if i >= 0 => balas[i] = Bala(320, 340)
        game.clear(game.DARK)
        for i in libres.alive()
            balas[i].y -= 400 * game.dt()
            if balas[i].y < 0 => libres.release(i)    # se puede liberar dentro del for
            game.rect(balas[i].x, balas[i].y, 3, 8, game.YELLOW)
        game.text("{libres.count()} balas · {game.allocations()} reservas", 10, 10, 14, game.WHITE)
        game.present()
    game.close()
```

## Ventana y tiempo

| Función | Descripción |
|---|---|
| `open(w, h, título)` / `close()` | |
| `running() -> bool` | procesa eventos |
| `present()` | muestra lo dibujado |
| `width()`, `height()` | tamaño actual (la ventana es redimensionable) |
| `dt() -> f32` | duración del último fotograma (tiempo de juego: 0 en pausa) |
| `real_dt() -> f32`, `game_time() -> f64` | duración real del fotograma; tiempo de juego total |
| `fixed_update(hz, f)`, `alpha()`, `fixed_dt()` | paso fijo e interpolación |
| `target_fps(n)` | límite de FPS (0 = sin límite) |
| `pause(on)`, `paused()`, `time_scale(s)`, `get_time_scale()` | pausa y cámara lenta |
| `allocations() -> i64` | reservas de memoria en el último fotograma |
| `time() -> f64` | segundos desde `open` |
| `fps() -> i64`, `frame() -> i64` | |
| `set_title(t)`, `vsync(on)` | |

## Dibujo

Coordenadas en píxeles con origen arriba a la izquierda.

| Función | |
|---|---|
| `clear(color)` | fondo |
| `rect(x, y, w, h, color)` / `rect_lines(x, y, w, h, grosor, color)` | |
| `round_rect(x, y, w, h, radio, color)` | rectángulo redondeado |
| `circle(x, y, r, color)` / `circle_lines(x, y, r, grosor, color)` | |
| `line(x1, y1, x2, y2, grosor, color)` | |
| `triangle(x1, y1, x2, y2, x3, y3, color)` | |
| `text(s, x, y, tamaño, color)` | texto UTF-8 suavizado (Latin-1 + símbolos ♥ ★ ✓ → …) |
| `text_center(s, x, y, tamaño, color)` | centrado en `x` |
| `text_width(s, tamaño) -> f64` | |
| `polygon([x1, y1, x2, y2, ...], color)` | polígono relleno (también cóncavo) |
| `polyline(puntos, grosor, color, closed: false)` | línea de varios tramos con uniones redondas |
| `arc(x, y, r, desde, hasta, grosor, color)` | arco en grados (grosor 0 = sector relleno) |
| `bezier(x1, y1, cx1, cy1, cx2, cy2, x2, y2, grosor, color)` | curva de Bézier |
| `gradient(x, y, w, h, c1, c2, vertical: true)` | rectángulo con degradado |
| `radial_gradient(x, y, r, centro, borde)` | círculo con degradado |
| `blend(modo)` | `BLEND_NORMAL`, `BLEND_ADD`, `BLEND_MULTIPLY`, `BLEND_SCREEN` |
| `sort_begin()`, `sort_key(capa, y)`, `sort_end()` | dibujar ordenado por capa y por Y |

```lich
use game

fn main()
    game.open(480, 240, "Formas")
    while game.running()
        game.clear(game.DARK)
        game.polygon([60.0, 20, 100, 90, 60, 70, 20, 90], game.GREEN)         # flecha (cóncava)
        game.polyline([140.0, 80, 180, 30, 220, 80, 260, 30], 6, game.YELLOW)
        game.arc(330, 60, 40, 0, 270, 6, game.ORANGE)
        game.bezier(20, 200, 120, 120, 220, 260, 320, 180, 3, game.WHITE)
        game.gradient(340, 130, 120, 90, game.BLUE, game.PURPLE)
        game.blend(game.BLEND_ADD)                                            # luz que suma
        game.radial_gradient(400, 175, 60, game.rgba(255, 200, 80, 200), game.rgba(255, 200, 80, 0))
        game.blend(game.BLEND_NORMAL)
        game.present()
    game.close()
```

**Orden por capa y por Y.** En una vista cenital, lo que está más abajo en la pantalla
debe taparse delante. Entre `sort_begin()` y `sort_end()` todo se guarda y se dibuja
ordenado: primero por capa y, dentro de la capa, por `y` (a igual clave, en el orden en
que lo pediste):

```lich
use game

struct Cosa
    x: f64
    y: f64
    color: u32

fn main()
    game.open(320, 200, "Orden")
    let cosas = [Cosa(100, 120, game.RED), Cosa(110, 100, game.BLUE), Cosa(130, 140, game.GREEN)]
    while game.running()
        game.clear(game.DARK)
        game.sort_begin()
        for c in cosas
            game.sort_key(0, c.y)                       # capa 0, ordenadas por y
            game.rect(c.x, c.y - 40, 40, 40, c.color)
        game.sort_end()
        game.present()
    game.close()
```

## Texto con formato y fuentes

`game.text_ex` añade a `text` fuentes `.ttf`/`.otf`, alineación, ajuste de línea,
contorno, sombra, color por trozo y efecto de máquina de escribir. Devuelve el alto que
ocupa (`text_ex_height` y `text_ex_width` miden sin dibujar):

```lich
use game

fn main()
    game.open(480, 200, "Texto")
    var letras = 0
    while game.running()
        letras += 1
        game.clear(game.DARK)
        game.text_ex("Has encontrado [c=FFD166]oro[/c] y [c=4CD7F0]una llave[/c]. El texto largo se parte solo en líneas.",
                     20, 20, size: 18, width: 300, align: game.ALIGN_CENTER, outline: 1, visible: letras)
        game.text_ex("Sombra", 20, 140, size: 32, shadow: 3, color: game.YELLOW)
        game.present()
    game.close()
```

* `let f = game.load_font("pixel.ttf", 16, sharp: true)` carga una fuente (con `sharp`
  se dibuja sin suavizado, para fuentes de píxeles) y se usa con `font: f`.
* `[c=RRGGBB]…[/c]` (o `RRGGBBAA`) cambia el color de un trozo; se pueden anidar. `[[`
  escribe un corchete.
* Con `width` mayor que 0 las líneas se parten a ese ancho y `align` alinea dentro de
  la caja `[x, x + width]`; con `width` 0, `x` es el borde izquierdo, el centro o el
  borde derecho.
* `text_ex` aplica el **kerning** de la fuente (las parejas como "AV" o "To" se
  acercan); `text` no, para no mover el texto de los programas que ya existen.
* Con raylib, las fuentes se cargan con `LoadFontEx`, el alto de línea es 1,25 veces
  el tamaño y no hay kerning.

## Colores

Los colores son `u32` en formato `0xRRGGBBAA`:

```lich
game.rgb(255, 120, 0)          # opaco
game.rgba(0, 0, 0, 128)        # semitransparente
game.hsv(200, 0.8, 1.0)        # tono, saturación, brillo
game.fade(game.RED, 0.5)       # misma tinta, 50% de opacidad
game.mix(game.RED, game.BLUE, 0.3)
```

Predefinidos: `WHITE`, `BLACK`, `GRAY`, `DARK`, `RED`, `GREEN`, `BLUE`,
`YELLOW`, `ORANGE`, `PURPLE`, `PINK`, `CYAN`, `TRANSPARENT`.

## Entrada

| Función | |
|---|---|
| `key_down(k)` | se mantiene pulsada |
| `key_pressed(k)` / `key_released(k)` | sólo en el fotograma en que cambia |
| `mouse_x()`, `mouse_y()` | posición |
| `mouse_down(b)`, `mouse_pressed(b)`, `mouse_released(b)` | `MOUSE_LEFT`, `MOUSE_RIGHT`, `MOUSE_MIDDLE` |
| `wheel() -> f32` | rueda del ratón |
| `typed() -> str` | texto escrito en este fotograma |

Teclas: `KEY_A`…`KEY_Z`, `KEY_0`…`KEY_3`, `KEY_LEFT/RIGHT/UP/DOWN`,
`KEY_SPACE`, `KEY_ENTER`, `KEY_ESCAPE`, `KEY_SHIFT`, `KEY_CTRL`, `KEY_ALT`,
`KEY_TAB`, `KEY_BACKSPACE`, `KEY_DELETE`, `KEY_F1`…`KEY_F5`, `KEY_F11`,
`KEY_F12`, `KEY_HOME`, `KEY_END`, `KEY_PAGE_UP`, `KEY_PAGE_DOWN`.

## Imágenes y sprites

```lich
let heroe = game.load_image("heroe.png")        # PNG, BMP o JPG (en Windows también GIF y TIF)
heroe.draw(100, 100)
heroe.draw_ex(x, y, scale: 2, rotation: angulo, flip_x: mira_izquierda)   # centrada, rotada, en espejo
heroe.draw_ex(x, suelo, origin_y: 1, flip_y: false, tint: game.RED)      # (x, y) son sus pies; tinte rojo
heroe.smooth(true)                               # suavizado (por defecto: píxeles nítidos)
game.default_filter(true)                        # o suave para todas las que cargues desde aquí
marco.draw_9slice(x, y, 300, 120, 8)             # panel estirado sin deformar sus esquinas de 8 px
heroe.draw_scaled(100, 100, 64, 64, game.WHITE)
heroe.draw_part(0, 0, 32, 32, x, y, 64, 64)      # un cuadro de una hoja de sprites

# imágenes generadas por código
var px: [u32] = []
for i in 0..(16 * 16) => px.push(game.hsv(i as f32 * 1.4, 0.7, 1))
let degradado = game.image_from_pixels(16, 16, px)
```

## Cámara 2D

```lich
game.camera_begin(jugador.x, jugador.y, zoom: 2, rotation: 0)
# ... dibuja el mundo: se ve centrado en el jugador ...
game.camera_end()
game.text("HUD", 10, 10, 20, game.WHITE)          # la interfaz va fuera de la cámara
let mx = game.world_x(game.mouse_x(), game.mouse_y())   # ratón → coordenadas del mundo
```

Lo que queda fuera de la cámara no se dibuja (no cuesta GPU). Para no gastar tampoco
tu propio tiempo en ello, pregunta antes con `game.visible(x, y, w, h)` o usa los
bordes de lo que se ve: `game.view_left()`, `view_top()`, `view_right()`,
`view_bottom()`. `game.draw_calls()`, `vertices()`, `texture_switches()` y `culled()`
dicen lo que costó dibujar el último fotograma (ver [Rendimiento](19-rendimiento.md#cómo-dibuja-game)).

## Resolución virtual, lienzos y efectos de pantalla

Para pixel art: `game.virtual_size(320, 180)` dibuja el juego a 320x180 y lo amplía a la
ventana por un número entero (píxeles cuadrados y nítidos), con bandas negras si sobra
sitio. `width()`, `height()`, el ratón y la cámara usan ya el tamaño virtual.

Un **lienzo** (`game.Canvas`) es una imagen en la que se puede dibujar: minimapas,
capas que se dibujan una vez, efectos.

```lich
use game

fn main()
    game.open(960, 540, "Pixel art")
    game.virtual_size(320, 180)
    let mini = game.Canvas(80, 45)
    while game.running()
        mini.begin()
        game.clear(game.BLACK)
        game.circle(40, 22, 10, game.GREEN)
        mini.end()
        game.clear(game.DARK)
        game.circle(160, 90, 30, game.RED)
        mini.draw(236, 4)
        game.screen_vignette(0.5)          # bordes más oscuros
        game.present()
    game.close()
```

| Efecto | |
|---|---|
| `screen_fade(color, cantidad)` | cubre la pantalla (0 nada, 1 todo); se queda hasta que lo cambies |
| `screen_flash(color, segundos)` | destello que se desvanece solo |
| `screen_vignette(fuerza)` | oscurece los bordes |
| `screen_pixelate(n)` | bloques de n x n píxeles (1 = normal) |

## Shaders 2D

Un shader cambia el color de cada píxel de lo que se dibuja mientras está activo. Se
escribe en GLSL como una función `effect`; tiene `time` (segundos de juego) y `texel`
(tamaño de un píxel de la textura), y las variables `uniform` que declares se cambian
con `set`, `set_vec2` y `set_color`. Si no compila, el programa se para con el mensaje
de GLSL y la línea.

```lich
use game

fn main()
    game.open(320, 200, "Shader")
    let onda = game.shader("""
        uniform float fuerza;
        vec4 effect(vec4 color, sampler2D tex, vec2 uv) {
            vec4 c = texture2D(tex, uv) * color;
            return vec4(c.rgb * (0.7 + 0.3 * sin(time * 4.0 + uv.x * fuerza)), c.a);
        }""")
    onda.set("fuerza", 40)
    let borde = game.shader_outline(game.WHITE)       # incluidos: shader_outline, shader_dissolve, shader_water
    while game.running()
        game.clear(game.DARK)
        game.use_shader(onda)
        game.rect(40, 60, 240, 80, game.CYAN)
        game.use_shader(nil)
        game.present()
    game.close()
```

`shader_dissolve()` desaparece por píxeles con `s.set("amount", 0..1)`;
`shader_water(fuerza)` ondula y tiñe de azul (mejor sobre lienzos o imágenes grandes).
Con raylib, el mismo código funciona: Lich le añade la cabecera de GLSL 330.

## Luces 2D: `light`

```lich
use game
use light

fn main()
    game.open(480, 300, "Luces")
    var luz = light.Layer(ambient: 0x181828FF)        # color de lo que no ilumina nada
    luz.add(150, 150, 200, game.rgb(255, 220, 150))  # x, y, radio, color
    luz.wall(250, 100, 30, 100)                      # tapa la luz y proyecta sombra
    while game.running()
        game.clear(game.rgb(70, 90, 70))
        game.rect(250, 100, 30, 100, game.rgb(120, 80, 60))
        luz.move(0, game.mouse_x() as f64, game.mouse_y() as f64)
        luz.draw()                                   # después de la escena, fuera de la cámara
        game.present()
    game.close()
```

Si el mundo usa cámara, dale la misma a la capa: `luz.camera(x, y, zoom)`. Las luces
que no se ven no cuestan nada; las que no tocan ninguna pared se suman todas de una
vez, y sólo las que proyectan sombra se dibujan aparte (cada una en un lienzo con sus
sombras). Con 20 luces sin paredes, el fotograma tarda unos 0,5 ms.

## Cámara completa: `camera`

`game.camera_begin` es una cámara sencilla. El módulo `camera` añade todo lo que hace
que una cámara "se sienta bien", y va igual a cualquier FPS:

```lich
use game
use camera

var x = 100.0

fn main()
    game.open(640, 360, "Cámara")
    var cam = camera.Camera2D(zoom: 2, smooth: 0.12)
    cam.deadzone(30, 20)              # no se mueve por pasitos pequeños
    cam.lookahead(50)                 # mira hacia donde vas
    cam.limits(0, 0, 2000, 400)       # no enseña fuera del nivel
    while game.running()
        x += 150 * game.dt()
        if game.key_pressed(game.KEY_SPACE) => cam.shake(6, 0.3)
        if game.key_pressed(game.KEY_Z) => cam.zoom_to(3, x, 200, 0.4)
        cam.follow(x, 200)
        cam.update(game.dt())
        game.clear(game.DARK)
        cam.begin()
        for i in 0..40 => game.rect(i as f64 * 50, 220, 25, 25, game.GRAY)
        game.circle(x, 200, 8, game.CYAN)
        cam.end()
        game.present()
    game.close()
```

| | |
|---|---|
| `follow(x, y)`, `set(x, y)` | seguir un punto con suavizado (`smooth`: 0..1 por cada 1/60 s) o colocarla de golpe |
| `deadzone(w, h)`, `lookahead(px)` | zona muerta y anticipación |
| `limits(x0, y0, x1, y1)` | no salir del nivel (si el nivel es más pequeño que la vista, lo centra) |
| `zoom_to(z, px, py, s)` | zoom manteniendo quieto en pantalla el punto (px, py) |
| `shake(fuerza, s)` | temblor suave que se apaga solo |
| `move_to(x, y, s, ease)` | transición (ignora `follow` mientras dura) |
| `viewport(x, y, w, h)` | pantalla dividida: la cámara dibuja sólo en ese rectángulo |
| `to_world_x/y(sx, sy)` | de pantalla (ratón) a mundo |

`scene.Scene` tiene un campo `camera`: si le pones una `camera.Camera2D`, la escena la
actualiza y dibuja con ella (y `follow(entidad)` usa su suavizado).

**Parallax.** `camera.Parallax` dibuja capas de fondo que se mueven más despacio que el
mundo y se repiten sin fin: `fondo.add(imagen, factor: 0.2, y: 100)` (0 = quieta como
el cielo, 1 = con el mundo; `speed_x` para nubes que van solas) y `fondo.draw(cam)`
antes de `cam.begin()`.

## Animaciones fluidas: `anim`

```lich
use game
use anim

fn main()
    game.open(320, 200, "Animación")
    var px: [u32] = []
    for i in 0..(64 * 16) => px.push(game.hsv((i % 64 * 5) as f32, 0.6, 1))
    var a = anim.Animator(game.image_from_pixels(64, 16, px), 16, 16)
    a.add("andar", row: 0, frames: 4, fps: 8)
    a.play("andar")
    while game.running()
        if game.key_pressed(game.KEY_SPACE) => a.squash(0.3)
        a.update(game.dt())
        game.clear(game.DARK)
        a.draw(160, 150, scale: 4, origin_y: 1)
        game.present()
    game.close()
```

Qué lo hace fluido aunque la animación tenga 12 fotogramas o menos:

* **Fundido entre fotogramas** (`blend`, 0..1, por defecto 0.35): en la última parte
  de cada fotograma el siguiente aparece poco a poco. 0 = cortes secos (pixel art puro).
* **Fundido entre animaciones** (`fade`, por defecto 0,08 s): al pasar de "correr" a
  "saltar" no hay corte.
* **Tiempo continuo**: el fotograma sale del tiempo exacto, no de contar fotogramas del
  juego; va igual a 30, 60 o 144 FPS, y respeta la duración de cada fotograma.
* **Estiramiento** (`squash(cantidad)`): un muelle amortiguado deforma el sprite y lo
  devuelve con un pequeño rebote (saltar: positivo; aterrizar: negativo).
* `speed` cambia la velocidad (por ejemplo, según lo rápido que corre el personaje).

| | |
|---|---|
| `Animator(imagen, ancho, alto)` | hoja en rejilla |
| `anim.from_aseprite("x.json")` | atlas de Aseprite o TexturePacker: cada etiqueta es una animación, con sus duraciones y sentido (adelante, atrás, ida y vuelta); admite hojas recortadas |
| `add(nombre, row, frames, fps, col, looped, pingpong, next, durations)` | `next`: a qué animación pasa al acabar |
| `on_frame(nombre, fotograma, f)` | llama a `f` al llegar a ese fotograma (pasos, golpes); no se salta ninguno aunque haya tirones |
| `play(nombre, restart, fade)`, `current()`, `frame()`, `done()` | |
| `draw(x, y, scale, rotation, flip_x, flip_y, tint, origin_x, origin_y)` | |
| `clip.refresh()` | vuelve a calcular los tiempos si cambias a mano la `dur` de un fotograma (añadir o quitar fotogramas se detecta solo) |

Cada animación guarda sus tiempos acumulados y busca el fotograma con una búsqueda
binaria, sin reservar memoria: 5 000 personajes animados con fundido se actualizan y
dibujan en 1,4 ms por fotograma (escena h del banco, en `19-rendimiento.md`).

## Secuencias: `seq`

Encadenan animaciones de valores, esperas y llamadas sin llevar tú los tiempos. Como
las lambdas aún no capturan variables, la secuencia anima **valores con nombre** que
lees con `value`:

```lich
use game
use seq
use tween

var sonido = 0

fn campana() => sonido += 1

fn main()
    game.open(320, 200, "Secuencia")
    var intro = seq.Sequence()
    intro.tween("y", -40, 80, 0.8, tween.out_back)
         .wait(0.5)
         .call(campana)
         .tween("alpha", 1, 0, 0.6)
         .also()
         .to("y", 140, 0.6)
    while game.running()
        intro.update(game.dt())
        game.clear(game.DARK)
        game.text_center("LICH", 160, intro.value("y"), 32, game.fade(game.WHITE, intro.value("alpha", 1) as f32))
        game.present()
    game.close()
```

`also()` hace que el paso siguiente vaya a la vez que el anterior; `repeat(n)` la
repite (-1 = siempre); `move(entidad, x, y, s)` y `fade(entidad, alpha, s)` animan
entidades de `scene` directamente.

## Emisores de partículas

Además de `particles.System`, hay **emisores** configurables con curvas de color y de
tamaño a lo largo de la vida de cada partícula, colisión opcional y presets:

```lich
use game
use particles

fn main()
    game.open(480, 300, "Partículas")
    var fuego = particles.Emitter(120, 250, particles.fire())
    var cfg = particles.sparks()
    cfg.floor_y = 260                         # rebotan en el suelo
    var chispas = particles.Emitter(340, 120, cfg)
    while game.running()
        if game.key_pressed(game.KEY_SPACE) => chispas.burst(60)
        fuego.update(game.dt())
        chispas.update(game.dt())
        game.clear(game.DARK)
        fuego.draw()
        chispas.draw()
        game.present()
    game.close()
```

Presets: `fire`, `smoke`, `sparks`, `rain`, `explosion`, `magic`, `snow`. En la
configuración: `rate`, `life`, `speed`, `angle`, `spread`, `gravity`, `drag`,
`colors` y `sizes` (curvas), `spin`, `image`, `square`, `streak` (rayas), `blend`,
`area_w/area_h` (zona de nacimiento), `floor_y`, `solid` (una función `fn(x, y) -> bool`,
por ejemplo con un tilemap) y `bounce`.

## Mundo físico: `physics.World`

`physics.Body` sigue sirviendo para lo sencillo. `physics.World` es un mundo completo:
formas variadas, gravedad, rejilla espacial (miles de cuerpos), capas, disparadores,
eventos, rayos y personajes con buen tacto.

```lich
use game
use physics

fn main()
    game.open(640, 360, "Física")
    var mundo = physics.World(gravity: 1100)
    mundo.add_box(0, 330, 640, 30, is_static: true)                          # suelo
    mundo.add_polygon([0.0, 0, 160, 0, 160, -80], x: 420, y: 330, is_static: true)   # rampa
    mundo.add_box(220, 250, 100, 8, is_static: true, one_way: true)          # se atraviesa desde abajo
    let heroe = mundo.add_capsule(60, 200, 14, 28)
    let meta = mundo.add_box(600, 220, 20, 20, trigger: true)
    var pj = physics.Platformer(mundo, heroe, speed: 200, jump: 420)
    while game.running()
        let dir = (1.0 if game.key_down(game.KEY_RIGHT) else 0.0) - (1.0 if game.key_down(game.KEY_LEFT) else 0.0)
        if game.key_pressed(game.KEY_DOWN) => pj.drop()
        pj.update(dir, game.key_pressed(game.KEY_SPACE), game.key_down(game.KEY_SPACE), game.dt())
        mundo.step(game.dt())
        for e in mundo.events()
            if e.kind == physics.ENTER and e.b == meta => print("¡meta!")
        game.clear(game.DARK)
        for c in mundo.bodies
            game.rect_lines(c.left(), c.top(), c.right() - c.left(), c.bottom() - c.top(), 1, game.GRAY)
        game.present()
    game.close()
```

| | |
|---|---|
| `add_box`, `add_circle`, `add_capsule`, `add_polygon` | formas (polígonos convexos, por ejemplo rampas); `is_static`, `one_way`, `trigger`, `bullet` |
| `add_grid(casillas, w, h, tw, th)` | casillas sólidas unidas en rectángulos (para mapas) |
| `c.layer`, `c.mask` | capas: dos cuerpos chocan si la capa de cada uno está en la máscara del otro |
| `step(dt)` | avanza (en pasos de como mucho 1/60 s) |
| `events()` | `ENTER`, `STAY`, `EXIT` de los disparadores (y de los cuerpos con `report: true`) |
| `raycast(x1, y1, x2, y2, mask)` | `Hit`: `hit`, `x`, `y`, `nx`, `ny`, `t`, `body` |
| `query_circle`, `query_rect`, `query_point` | cuerpos en una zona |
| `c.on_ground`, `c.on_wall_left/right` | contactos del último paso |
| `Platformer(mundo, cuerpo)` | coyote time, memoria de salto, salto de altura variable, `drop()` para bajar de plataformas, `just_jumped` y `just_landed` |
| `TopDown(mundo, cuerpo)` | 8 direcciones, aceleración, se desliza junto a las paredes |

* En las **rampas** un personaje parado no resbala: en suelos que se pueden pisar se le
  empuja en vertical.
* Los cuerpos `bullet` se mueven **por barrido**: no atraviesan paredes aunque vayan muy
  rápido.
* El rozamiento se combina como en Box2D (raíz del producto): un cuerpo con
  `friction = 0` se desliza por todo.

### Giros y uniones

Los cuerpos no giran salvo que lo pidas con `rotates: true`: así los personajes y lo que
ya tenías siguen igual. Un cuerpo que gira tiene `angle` (grados, como el giro de
`game`) y `spin` (grados por segundo), y su momento de inercia se calcula solo según su
forma y su `mass`.

```lich
use game
use physics

fn main()
    game.open(800, 450, "Giros")
    var mundo = physics.World(gravity: 900)
    mundo.add_box(0, 420, 800, 30, is_static: true)
    let caja = mundo.add_box(100, 100, 32, 32, rotates: true)     # vuelca al caer
    caja.set_angle(30)
    let bola = mundo.add_circle(400, 120, 12, rotates: true)
    mundo.add_rope(bola, nil, 100, x: 400, y: 20)                  # péndulo de cuerda
    let lampara = mundo.add_box(600, 120, 20, 20, rotates: true)
    mundo.add_spring(lampara, nil, 80, stiffness: 60, damping: 3, x: 610, y: 20)
    // un puente: tablas unidas por bisagras, con los extremos clavados al mundo
    var anterior: physics.Collider = nil
    for i in 0..8
        let tabla = mundo.add_box(200 + i as f64 * 40, 300, 40, 8, rotates: true)
        if anterior == nil
            mundo.add_hinge(tabla, nil, 200, 304)
        else
            mundo.add_hinge(anterior, tabla, 200 + i as f64 * 40, 304)
        anterior = tabla
    mundo.add_hinge(anterior, nil, 520, 304)
    while game.running()
        mundo.step(game.dt())
        game.clear(game.DARK)
        for c in mundo.bodies
            var puntos: [f64] = []
            var k = 0
            while k < c.verts.len
                puntos.push(c.x + c.verts[k])
                puntos.push(c.y + c.verts[k + 1])
                k += 2
            if c.shape == physics.SHAPE_CIRCLE
                game.circle_lines(c.x, c.y, c.radius, 1, game.YELLOW)
            else
                game.polyline(puntos, 1, game.GREEN, closed: true)
        for j in mundo.joints => game.line(j.ax(), j.ay(), j.bx(), j.by(), 1, game.ORANGE)
        game.present()
    game.close()
```

| | |
|---|---|
| `rotates: true` en `add_box`, `add_circle`, `add_capsule`, `add_polygon` | el cuerpo gira al chocar (en los polígonos, x, y pasa a ser su centro de masas) |
| `c.angle`, `c.spin`, `c.set_angle(grados)`, `c.angular_damping` | ángulo, velocidad de giro y freno del giro (0,05 por defecto) |
| `add_hinge(a, b, x, y)` | bisagra en el punto (x, y) del mundo; `b = nil` la clava al mundo |
| `add_rope(a, b, largo, x, y)` | cuerda entre los centros (o hasta (x, y) si `b = nil`): no se estira más de `largo` |
| `add_spring(a, b, largo, stiffness, damping, x, y)` | muelle que tira hacia `largo` |
| `j.ax()`, `j.ay()`, `j.bx()`, `j.by()`, `remove_joint(j)` | puntos de anclaje (para dibujarlos) y quitar una unión |
| `mundo.joint_iterations` | vueltas para las uniones (4 por defecto; más = cadenas más rígidas) |

`c.verts` son los vértices ya girados (relativos a `c.x, c.y`): sirven para dibujar la
forma tal cual está. Los cuerpos unidos siguen chocando entre sí; si no quieres que se
toquen, ponlos en capas que no se vean (`layer`/`mask`). Para mover un cuerpo **fijo**
girado, usa `set_angle` antes del primer `step`.

## Mapas de Tiled

`tilemap.load_tiled("nivel.json")` carga mapas del editor [Tiled](https://www.mapeditor.org)
exportados como JSON: capas de casillas (también dentro de grupos), capas de objetos,
varios tilesets (también externos `.tsj`), casillas volteadas, casillas animadas y
propiedades.

```lich
var mapa = tilemap.load_tiled("nivel.json")
mapa.add_to_world(mundo, "suelo")         # colisiones (las casillas con one_way = true, plataformas)
let inicio = mapa.object("jugador")       # x, y, w, h, type, prop("vidas")
mapa.autotile("suelo", 1, mode: 16)       # cada casilla elige su pieza según sus vecinas (16 o 47)
# cada fotograma, dentro de la cámara:
mapa.update(dt)                           # casillas animadas
mapa.draw()
```

El mapa se dibuja **por trozos** de 32x32 casillas: cada trozo se pinta una vez en un
lienzo y luego se dibuja entero (las casillas animadas, aparte). `mapa.set(capa, x, y,
gid)` cambia una casilla y rehace sólo su trozo.

**Formatos.** Se leen las capas en CSV y en base64, sin comprimir o comprimidas con
zlib o gzip (zstd no: si lo usas, el error te dice que elijas otra). Los **mapas
infinitos** se recortan a la zona que tiene casillas y se mueven para empezar en
(0, 0); `mapa.origin_x` y `mapa.origin_y` dicen cuántos píxeles se movieron (los
objetos se mueven con el mapa).

**Proyecciones.** Además de los ortogonales, se dibujan mapas **isométricos**,
**escalonados** y **hexagonales** (`mapa.orientation`), en el orden de Tiled y sólo
las casillas que se ven. Para pasar de casilla a píxel y al revés en cualquier
proyección:

```lich
let centro = mapa.to_screen(3, 2)                 # Point: centro de la casilla (3, 2)
let c = mapa.to_cell(game.mouse_x(), game.mouse_y())   # Cell: casilla bajo el ratón
if mapa.inside(c.x, c.y) => print(mapa.get("suelo", c.x, c.y))
```

`add_to_world` sólo funciona con mapas ortogonales; en los demás, crea los cuerpos con
`physics.add_polygon` a partir de `to_screen`.

## Navegación: `nav`

```lich
use nav

fn main()
    var rejilla = nav.Grid(20, 12)
    for y in 0..10 => rejilla.set_blocked(8, y, true)
    rejilla.set_cost(3, 3, 5)                       # barro: el camino lo evita si puede
    let camino = rejilla.find(1, 1, 18, 1)          # [x, y, x, y, ...]
    print("pasos: $(camino.len / 2)")
    print("¿se ve? $(rejilla.line_of_sight(1, 1, 18, 1))")
    print("casillas visibles: $(rejilla.fov(1, 1, 6).len)")
```

`nav.from_tilemap(mapa, "suelo")` y `nav.from_text_map(mapa, '#')` crean la rejilla de un
mapa. A* tarda unos 3 ms en una rejilla de 256x256 con un 25 % de paredes; el campo de
visión de radio 20, unos 0,015 ms.

## Sonido completo: `audio`

`game.load_sound` y `game.tone` siguen sirviendo para lo sencillo. El módulo `audio` añade
grupos de volumen, música en streaming (OGG y WAV), fundidos, bucles con punto de
inicio, variación de tono y sonido según la posición:

```lich
use game
use audio

fn main()
    game.open(480, 200, "Sonido")
    let salto = audio.tone(330, 0.25, wave: 1, decay: 10)      # o audio.load("salto.wav")
    audio.listener(240, 100)
    while game.running()
        if game.key_pressed(game.KEY_SPACE) => salto.play(pitch_var: 0.1)
        if game.mouse_pressed(game.MOUSE_LEFT) => salto.play_at(game.mouse_x(), game.mouse_y())
        if game.key_pressed(game.KEY_M) => audio.group_volume("efectos", 0.2)
        game.clear(game.DARK)
        game.present()
    game.close()
```

* `audio.load(ruta, group)` carga un WAV u OGG entero (efectos); `audio.stream(ruta,
  group, looped, loop_start)` abre música que se lee mientras suena (`play(fade_in:)`,
  `stop(fade_out:)`, `fade_to`, `time`, `length`); `audio.crossfade(vieja, nueva, s)`.
* `play(volume, pan, pitch, pitch_var, looped, fade_in)` y `play_at(x, y)` devuelven una
  `Voice` (`stop`, `fade_to`, `fade_out`, `volume`, `pitch`, `move`, `playing`, `time`).
* `group_volume("musica", 0.5)`, `master(v)`, `listener(x, y)`, `falloff(cerca, lejos)`.
* El mezclador interpola entre muestras (suena limpio al cambiar el tono), hace el
  paneo con potencia constante y tiene un limitador suave para que muchas voces juntas
  no se rompan. En Windows, si el dispositivo de audio por defecto no responde, usa la
  primera salida real que funcione.

## Controles por acciones: `input`

```lich
use game
use input

fn main()
    game.open(480, 200, "Controles")
    input.bind("saltar", game.KEY_SPACE, game.PAD_A)
    input.bind_axis("mover", game.KEY_LEFT, game.KEY_RIGHT, game.AXIS_LX, deadzone: 0.2)
    input.load("controles.json")                  # los que el jugador cambió la otra vez
    var x = 240.0
    while game.running()
        x += input.axis("mover") * 200 * game.dt()
        if game.key_pressed(game.KEY_C) => input.listen("saltar")
        if input.listening()
            game.clear(game.DARK)
            game.text("Pulsa la nueva tecla de saltar...", 20, 90, 18, game.WHITE)
            game.present()
            if not input.listening() => input.save("controles.json")
            continue
        game.clear(game.DARK)
        game.circle(x, 120, 10, game.CYAN)
        game.text("Saltar: " + input.describe("saltar"), 10, 10, 16, game.WHITE)
        game.present()
    game.close()
```

`down`, `pressed` y `released` preguntan por acciones; `player: 1..3` usa los demás
mandos. Ratón relativo (apuntar, girar la cámara): `game.mouse_lock(true)` y
`game.mouse_dx()` / `game.mouse_dy()`.

## Partidas guardadas: `save`

```lich
use save

struct Partida
    nivel: i64
    monedas: i64

fn main()
    save.game_name("MiJuego")
    var p = Partida(3, 120)
    save.write(1, to_json(p), version: 2)
    var s = save.read(1)
    if s.ok
        p = from_json(Partida, s.data)
        print("nivel {p.nivel} (versión de la partida: {s.version}, recuperada: $(s.recovered))")
    for r in save.slots() => print("ranura $(r.slot)")
```

Cada partida se escribe primero en un archivo temporal que se obliga a llegar al disco,
se comprueba, la anterior pasa a ser copia `.bak` y lleva una suma de control: si una
partida está dañada, `read` recupera la copia (`recovered` = true).

## Recursos: `res`

`res.image`, `res.sound`, `res.text` y `res.data` (JSON) guardan lo cargado en una caché.
`res.preload([...])` carga en segundo plano (las imágenes y los textos en otro hilo; el
juego sólo sube a la GPU unas pocas imágenes por fotograma) y `res.progress()` sirve para
una pantalla de carga. Con `res.hot_reload(true)`, si cambias una imagen, un sonido o un
JSON mientras el juego está abierto, se recarga (las imágenes conservan su id: todo lo
que las usa ve la nueva); `res.changed(ruta)` avisa una vez. Llama a `res.update()` en
cada fotograma.

## Entidades: etiquetas, grupos, orden y componentes

En `scene`, cada entidad puede tener varias etiquetas (`e.tags = ["enemigo", "volador"]`),
un orden de actualización (`e.order`) y componentes (clases que heredan de
`scene.Component` con `update(e, dt)` y `draw(e)`). `escena.group("enemigo")` devuelve
las entidades con esa etiqueta; la lista se rehace una vez por fotograma sin reservar
memoria.

```lich
e.add(Parpadeo(), "parpadeo")
let p = e.component("parpadeo") as Parpadeo
for m in escena.group("enemigo") => m.vx *= -1
```

## Idiomas: `loc`

```lich
use loc

fn main()
    loc.load_json("es", r"""{"menu": {"jugar": "Jugar"}, "hola": "¡Hola, {nombre}!", "vidas": {"one": "{n} vida", "other": "{n} vidas"}}""")
    loc.load_json("en", r"""{"menu": {"jugar": "Play"}, "hola": "Hello, {nombre}!", "vidas": {"one": "{n} life", "other": "{n} lives"}}""")
    loc.language("en")
    print(loc.t("menu.jugar"), loc.t("hola", ["nombre", "Ana"]), loc.plural("vidas", 3))
```

`loc.load_dir("idiomas")` carga cada `.json` de una carpeta como un idioma;
`loc.system_language()` dice el del sistema; lo que falte se toma del idioma de reserva
y, si tampoco está, se ve `[clave]` (y `loc.missing()` lo lista).

## Ventana

`game.fullscreen(true)`, `game.toggle_fullscreen()` (p. ej. con F11),
`game.show_cursor(false)`, `game.resize(1280, 720)`.

## Mandos (Xbox / XInput)

```lich
if game.pad_connected(0)
    x += game.pad_axis(0, game.AXIS_LX) * 300 * dt
    if game.pad_pressed(0, game.PAD_A) => saltar()
    if chocado => game.pad_vibrate(0, 0.5, 0.5)
```

Botones: `PAD_A`, `PAD_B`, `PAD_X`, `PAD_Y`, `PAD_LB`, `PAD_RB`, `PAD_START`,
`PAD_BACK`, `PAD_UP/DOWN/LEFT/RIGHT`. Ejes: `AXIS_LX`, `AXIS_LY`, `AXIS_RX`,
`AXIS_RY` (−1..1) y gatillos `AXIS_LT`, `AXIS_RT` (0..1).

## Sonido (mezclador)

Varios sonidos a la vez, con volumen, paneo, tono y bucle:

```lich
let salto = game.load_sound("salto.wav")          # WAV 8/16/24 bits, mono o estéreo
let musica = game.load_sound("musica.wav")
let pista = musica.play_loop(0.5)                 # devuelve una Voice
salto.play()                                      # volumen 1
salto.play(volume: 0.7, pan: -0.5, pitch: 1.2)
pista.volume(0.2)
pista.stop()
game.master_volume(0.8)

# efectos sin archivos: onda 0 seno, 1 cuadrada (retro), 2 sierra, 3 ruido
let moneda = game.tone(880, 0.15, wave: 1)
let explosion = game.tone(80, 0.6, wave: 3, decay: 4)
```

## Diálogos y portapapeles

```lich
let ruta = game.open_file_dialog("Abrir nivel", "Niveles|*.json|Todos|*.*")
let destino = game.save_file_dialog("Guardar como")
game.message("Lich", "¡Partida guardada!")
if game.ask_yes_no("Salir", "¿Seguro?") => break
game.set_clipboard("texto")
```

## Kit para juegos

| Módulo | Para qué |
|---|---|
| `sprite` | animaciones de hojas de sprites: `sprite.Anim(hoja, 32, 32, fila: 1, cuadros: 6, fps: 12)`, `update(dt)`, `draw(x, y, escala, rotacion, espejo)` |
| `physics` | cuerpos con gravedad y fricción (`Body`, `update`, `overlaps`, `resolve` con rebote, `on_ground`), colisiones (`aabb`, `circles`, `circle_rect`, `point_in_rect`), `distance`, `angle_to`, `approach` |
| `tween` | suavizados: `out_quad`, `in_out_cubic`, `out_back`, `out_elastic`, `out_bounce`... y `Tween(desde, hasta, duracion)` |
| `tilemap` | mapas de casillas desde texto: `from_text`, `get/set`, `solid_at`, `rect_hits`, `draw_colors`, `draw_tiles` |
| `particles` | explosiones y chispas: `System`, `burst`, `spray`, `update(dt, gravedad)`, `draw` |

```lich
use physics
var jugador = physics.Body(x: 100, y: 0, w: 24, h: 32)
let suelo = physics.Body(x: 0, y: 500, w: 800, h: 40)
# en el bucle:
jugador.update(dt, gravedad: 1200)
jugador.resolve(suelo)
if jugador.on_ground and game.key_pressed(game.KEY_SPACE) => jugador.vy = -600
```

## Medir qué cuesta cada parte

El módulo `profile` mide zonas de código por fotograma y `game.draw_profile(x, y)` las
muestra encima del juego (más detalles en [Rendimiento](19-rendimiento.md#perfilador-integrado-profile)):

```lich
use game
use profile

fn main()
    game.open(640, 360, "Perfil")
    while game.running()
        let f = profile.zone("logica")
        // ... mover cosas ...
        f.end()
        game.clear(game.DARK)
        game.draw_profile(10, 10)
        game.present()
        profile.frame()
    game.close()
    print(profile.report())
```

## Menús y HUD: `menu`

Menús de juego que se manejan con teclado (flechas, WASD, Intro, Esc), mando (cruceta,
stick, A, B) o ratón (pasar por encima, clic, arrastrar), con un resaltado que se
desliza suavemente. Cada elemento tiene un nombre y se consulta por él:

```lich
use game
use menu
use audio

fn main()
    game.open(960, 540, "Menú")
    var m = menu.Menu(title: "Pausa")
    m.button("seguir", "Seguir")
    m.label("Sonido")
    m.slider("musica", "Música", 0.8)
    m.toggle("pantalla", "Pantalla completa", false)
    m.choice("idioma", "Idioma", ["Español", "English"], 0)
    m.button("salir", "Salir")
    var vida = 100.0
    var rastro = 100.0
    var abierto = true
    while game.running()
        let dt = game.dt() as f64
        if abierto
            m.update(dt)
            if m.clicked("seguir") or m.back() => abierto = false
            if m.changed("musica") => audio.group_volume("musica", m.value("musica"))
            if m.changed("pantalla") => game.fullscreen(m.checked("pantalla"))
            if m.clicked("salir") => break
        elif game.key_pressed(game.KEY_ESCAPE)
            abierto = true
        if game.key_pressed(game.KEY_H) => vida -= 20
        rastro = menu.follow(rastro, vida, 40, dt)
        game.clear(game.DARK)
        menu.bar(20, 20, 240, 16, vida, 100, game.RED, ghost: rastro)
        if abierto => m.draw()
        game.present()
    game.close()
```

| Función | Qué hace |
|---|---|
| `menu.Menu(title, x, y, theme)` | menú centrado en (x, y), o en la pantalla si son negativos |
| `button`, `slider(id, texto, valor, min, max, step)`, `toggle`, `choice`, `label` | elementos |
| `update(dt)` / `draw()` | leer la entrada y dibujar |
| `clicked(id)`, `changed(id)`, `back()` | qué pasó en este fotograma |
| `value(id)`, `checked(id)`, `selected(id)`, `selected_text(id)` | valores actuales |
| `enable(id, on)`, `focused()`, `focus` | desactivar elementos y saber o poner el foco |
| `menu.Theme(...)` | colores, tamaño de letra, alto de fila, ancho y márgenes |
| `menu.bar(x, y, w, h, valor, max, color, back, ghost)` | barra de vida o energía; `ghost` muestra lo que se acaba de perder |
| `menu.follow(actual, objetivo, velocidad, dt)` | hace bajar poco a poco el `ghost` |
| `menu.Grid(cols, filas, celda)` | rejilla con foco para inventarios: `update`, `draw`, `clicked()`, `focus`, `cell_x(i)`, `cell_y(i)`, `move(dx, dy)` |

El mando que se usa es el primero (0). Mantener pulsada una dirección repite el paso
tras un momento, como en las consolas.

## Depuración dentro del juego: `debug`

Ver las formas de colisión, los caminos y los valores del juego mientras juegas, una
consola con órdenes propias y grabar una partida para repetirla igual (muy útil para
reproducir un fallo):

```lich
use game
use physics
use debug

var vida = 100

fn cmd_vida(args: [str]) -> str
    if args.len == 0 or not args[0].is_number() => return "uso: vida N"
    vida = args[0].to_int()
    return "vida = $vida"

fn main()
    game.open(800, 450, "Depurar")
    var mundo = physics.World(gravity: 900)
    mundo.add_box(0, 420, 800, 30, is_static: true)
    let caja = mundo.add_box(380, 100, 32, 32)
    debug.key(game.KEY_F1)                     // F1: mostrar u ocultar
    debug.console(game.KEY_F2)                 // F2 (o la tecla º / `): consola
    debug.command("vida", "vida N: cambia la vida", cmd_vida)
    while game.running()
        if not debug.console_open() and game.key_pressed(game.KEY_SPACE)
            caja.vy = -400                     // no salta mientras escribes en la consola
        mundo.step(game.dt())
        game.clear(game.DARK)
        debug.draw_world(mundo)                // dentro de la cámara, si hay
        debug.watch("caja y", "{caja.y:.1}")
        debug.watch("vida", "$vida")
        debug.draw()                           // panel, valores y consola, al final
        game.present()
    game.close()
```

| Función | Qué hace |
|---|---|
| `debug.draw_world(mundo)` | formas de colisión: estáticas en gris, dinámicas en verde, disparadores en amarillo, y una raya con la velocidad |
| `debug.draw_path(camino, celda)` | un camino de `nav.find` sobre casillas de `celda` píxeles |
| `debug.watch(nombre, valor)` | muestra un valor en el panel durante este fotograma |
| `debug.draw()` | dibuja el panel de rendimiento, los valores vigilados y la consola |
| `debug.key(tecla)` | tecla que muestra u oculta todo; `debug.visible` dice si se ve |
| `debug.console(tecla)` | activa la consola (F2 por defecto); `console_open()`, `show_console(on)` |
| `debug.command(nombre, ayuda, f)` | orden nueva: `f(args: [str]) -> str` devuelve lo que se muestra |
| `debug.run("orden args")` | ejecuta una orden desde el código; `debug.log(texto)` escribe en la consola |
| `debug.record(archivo)` / `debug.replay(archivo)` / `debug.stop()` | graba y repite la entrada |
| `debug.recording()`, `replaying()`, `frames()` | estado de la grabación |

La consola trae de serie `ayuda`, `fps`, `pausa`, `lento 0.5`, `grabar archivo`,
`repetir archivo`, `parar` y `limpiar`; las flechas ↑ ↓ recorren lo ya escrito.

**Grabar y repetir.** `debug.record` guarda en cada fotograma el teclado, el ratón, los
mandos, las letras escritas y el dt real, y pone una semilla nueva en `rand` que también
guarda. `debug.replay` hace que el juego reciba esa entrada (la ventana sigue
respondiendo), con el mismo dt y la misma semilla: si el juego usa `game.dt()` y
`rand`, la partida sale idéntica. Llama a `record`/`replay` antes de crear nada al
azar. Al acabar la grabación vuelve la entrada real. Sólo en Windows por ahora (con
raylib devuelven `false`).

## Ejemplo completo

`examples/juego_estrellas.lich` es un juego entero (nave, estrellas,
meteoritos, partículas, puntuación, vidas y reinicio) en ~120 líneas.

## Probar sin pantalla

Variables de entorno útiles para pruebas automáticas:

* `LICH_MAX_FRAMES=90` cierra la ventana tras 90 fotogramas.
* `LICH_SCREENSHOT=captura.bmp` guarda el último fotograma.

## Otras plataformas

El backend nativo de `game` es Win32 + OpenGL. Para Linux, macOS, Android o
Web usa la integración con [raylib](https://www.raylib.com):

```lich
use raylib as rl

fn main()
    rl.InitWindow(800, 450, "Hola raylib")
    rl.SetTargetFPS(60)
    while not rl.WindowShouldClose()
        rl.BeginDrawing()
        rl.ClearBackground(rl.RAYWHITE)
        rl.DrawText("¡Hola desde Lich!", 190, 200, 20, rl.DARKGRAY)
        rl.EndDrawing()
    rl.CloseWindow()
```

Requiere tener raylib instalada (ver cabecera de `std/raylib.lich`).
