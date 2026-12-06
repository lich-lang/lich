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

## Ventana y tiempo

| Función | Descripción |
|---|---|
| `open(w, h, título)` / `close()` | |
| `running() -> bool` | procesa eventos |
| `present()` | muestra lo dibujado |
| `width()`, `height()` | tamaño actual (la ventana es redimensionable) |
| `dt() -> f32` | duración del último fotograma |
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
let heroe = game.load_image("heroe.png")        # PNG (todos los tipos habituales) o BMP
heroe.draw(100, 100)
heroe.draw_ex(x, y, scale: 2, rotation: angulo, flip_x: mira_izquierda)   # centrada, rotada, en espejo
heroe.smooth(true)                               # suavizado (por defecto: píxeles nítidos)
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
