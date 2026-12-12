# Guía del motor 2D

Lich trae un motor 2D completo: con él se puede hacer un juego de plataformas, de vista
cenital, de puzles o de acción de principio a fin, sin escribir C y sin instalar nada
más. Esta guía es el mapa: qué módulo usar para cada cosa y dónde está explicado.

![Plataformas con física, autotiles y un murciélago que busca con A* (examples/cueva.lich)](img/motor-cueva.png)

## Empezar en un minuto

```powershell
lich new mi_juego -t platformer     # o -t topdown para vista cenital
cd mi_juego
lich run
```

Las dos plantillas ya traen física, cámara, animación y controles cambiables. A partir
de ahí, cambia el nivel (es un texto con `#`, `=`, `*`...) y el dibujo del personaje.

## Qué módulo usar

| Quiero... | Módulo | Capítulo |
|---|---|---|
| abrir una ventana, dibujar, leer teclado, ratón y mando | `game` | [Framework de juegos](13-framework-juegos.md) |
| organizar el juego en escenas y entidades | `scene` | [Apps y escenas](34-apps-y-escenas.md) |
| una cámara que sigue al jugador, con temblor y parallax | `camera` | [Cámara completa](13-framework-juegos.md#cámara-completa-camera) |
| animar sprites (también de Aseprite) con fluidez | `anim` | [Animaciones fluidas](13-framework-juegos.md#animaciones-fluidas-anim) |
| encadenar movimientos, esperas y llamadas | `seq`, `tween` | [Secuencias](13-framework-juegos.md#secuencias-seq) |
| fuego, humo, chispas, lluvia... | `particles` | [Emisores](13-framework-juegos.md#emisores-de-partículas) |
| choques, gravedad, rampas, giros, bisagras, cuerdas | `physics` | [Mundo físico](13-framework-juegos.md#mundo-físico-physicsworld) |
| mapas del editor Tiled | `tilemap` | [Mapas de Tiled](13-framework-juegos.md#mapas-de-tiled) |
| que los enemigos encuentren el camino o te vean | `nav` | [Navegación](13-framework-juegos.md#navegación-nav) |
| luces y sombras | `light` | [Luces 2D](13-framework-juegos.md#luces-2d-light) |
| música y efectos con volumen por grupos | `audio` | [Sonido completo](13-framework-juegos.md#sonido-completo-audio) |
| controles que el jugador puede cambiar | `input` | [Controles por acciones](13-framework-juegos.md#controles-por-acciones-input) |
| menús, barras de vida e inventarios | `menu` | [Menús y HUD](13-framework-juegos.md#menús-y-hud-menu) |
| guardar la partida | `save` | [Partidas guardadas](13-framework-juegos.md#partidas-guardadas-save) |
| cargar recursos en segundo plano y recargarlos al editarlos | `res` | [Recursos](13-framework-juegos.md#recursos-res) |
| traducir el juego | `loc` | [Idiomas](13-framework-juegos.md#idiomas-loc) |
| ver colisiones, valores y una consola; grabar y repetir | `debug` | [Depuración](13-framework-juegos.md#depuración-dentro-del-juego-debug) |
| saber qué parte del fotograma es lenta | `profile` | [Rendimiento](19-rendimiento.md) |
| reutilizar balas y partículas sin reservar memoria | `pool` | [Framework de juegos](13-framework-juegos.md) |

## Un juego completo en 40 líneas

Un personaje que corre y salta por un nivel de texto, con cámara, monedas que se
recogen y un menú de pausa:

```lich
use game
use physics
use camera
use menu

const NIVEL = """
##############################
#............................#
#....*.........*......*......#
#...=====....=====...=====...#
#.P..........................#
##############################"""

fn main()
    game.open(960, 540, "Mi juego")
    var mundo = physics.World(gravity: 1400)
    let filas = NIVEL.trim().lines()
    var heroe: physics.Collider = nil
    for y in 0..filas.len
        for x in 0..filas[y].len
            let c = filas[y][x]
            let px = x as f64 * 32
            let py = y as f64 * 32
            if c == '#' => mundo.add_box(px, py, 32, 32, is_static: true)
            if c == '=' => mundo.add_box(px, py, 32, 8, is_static: true, one_way: true)
            if c == '*' => mundo.add_circle(px + 16, py + 16, 8, trigger: true).tag = "moneda"
            if c == 'P' => heroe = mundo.add_capsule(px, py, 20, 30)
    var pj = physics.Platformer(mundo, heroe)
    var cam = camera.Camera2D(smooth: 0.12)
    var pausa = menu.Menu(title: "Pausa")
    pausa.button("seguir", "Seguir")
    pausa.button("salir", "Salir")
    var en_pausa = false
    var monedas = 0
    while game.running()
        let dt = game.dt() as f64
        if game.key_pressed(game.KEY_ESCAPE) => en_pausa = not en_pausa
        if en_pausa
            pausa.update(dt)
            if pausa.clicked("seguir") => en_pausa = false
            if pausa.clicked("salir") => break
        else
            let dir = (1.0 if game.key_down(game.KEY_RIGHT) else 0.0) - (1.0 if game.key_down(game.KEY_LEFT) else 0.0)
            pj.update(dir, game.key_pressed(game.KEY_SPACE), game.key_down(game.KEY_SPACE), dt)
            mundo.step(dt)
            for e in mundo.events()
                if e.kind == physics.ENTER and e.b.tag == "moneda"
                    monedas += 1
                    mundo.remove(e.b)
        cam.follow(heroe.x, heroe.y)
        cam.update(dt)
        game.clear(game.rgb(24, 26, 40))
        cam.begin()
        for c in mundo.bodies
            if not c.active => continue
            let color = game.YELLOW if c.tag == "moneda" else (game.CYAN if c == heroe else game.rgb(70, 80, 110))
            game.rect(c.left(), c.top(), c.right() - c.left(), c.bottom() - c.top(), color)
        cam.end()
        game.text("Monedas: $monedas", 10, 10, 18, game.WHITE)
        if en_pausa => pausa.draw()
        game.present()
    game.close()
```

## Galería

| | |
|---|---|
| ![Luces, sombras y texto TTF (examples/dibujo2d.lich)](img/motor-dibujo2d.png) | ![Cámara, parallax y animación de 12 fotogramas (examples/camara_animacion.lich)](img/motor-camara-animacion.png) |
| Luces, sombras, shaders y texto: `examples/dibujo2d.lich` | Cámara suave, parallax y animación: `examples/camara_animacion.lich` |
| ![Física con giros, un puente de bisagras, cuerdas y muelles](img/motor-giros.png) | ![Menú de pausa, barras de vida y rejilla de inventario](img/motor-menu.png) |
| Física con giros y uniones (`physics`) | Menús y HUD (`menu`) |
| ![Consola y formas de colisión](img/motor-debug.png) | ![Mapa isométrico de Tiled](img/motor-isometrico.png) |
| Depuración: formas, valores y consola (`debug`) | Mapas isométricos y hexagonales (`tilemap`) |

## Rendimiento

Todo el motor está medido con `tools/bench_juego.lich` (nueve escenas) y no reserva
memoria en cada fotograma. En un portátil con GPU integrada:

| Escena | FPS |
|---|---|
| 10 000 sprites en movimiento | ~2 000 |
| 20 000 partículas | ~510 |
| 5 000 personajes animados con fundido | ~750 |
| 5 000 cuerpos que chocan | ~320 |
| 1 000 cuerpos que giran y un puente de bisagras | ~250 |

Las tablas completas, con el antes y el después de cada mejora, están en
[Rendimiento](19-rendimiento.md).

## Lo que aún falta

El motor cubre los juegos 2D de plataformas, vista cenital, puzles y acción. Quedan
fuera, por ahora, exportar a web y móvil, un editor visual propio y la reproducción de
vídeo. El detalle está en [Estado del motor 2D](45-estado-motor-2d.md).
