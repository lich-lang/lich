# Gráficos 3D y motores: `gfx` + `math`

```
lich new mi_motor -t engine
```

## Alto nivel

```lich
use game
use gfx
use math

fn main()
    game.open(960, 600, "Motor")
    gfx.init3d()
    var angulo: f32 = 0
    while game.running()
        angulo += 60 * game.dt()
        let aspecto = game.width() as f32 / game.height() as f32
        gfx.begin3d(game.rgb(12, 14, 24), 60, aspecto)
        gfx.camera(math.v3(0, 1.5, 5), math.v3(0, 0, 0))
        gfx.grid(10, 1)
        gfx.cube(math.v3(0, 0.5, 0), 1, angulo, game.BLUE)
        gfx.sphere(math.v3(2, 0.5, 0), 0.5, game.ORANGE)
        gfx.end3d()
        game.text("{game.fps()} FPS", 12, 12, 18, game.WHITE)    # interfaz 2D encima
        game.present()
    game.close()
```

| Función | |
|---|---|
| `begin3d(fondo, fov_grados, aspecto)` / `end3d()` | entra y sale del modo 3D |
| `camera(ojo, objetivo)` | |
| `cube(pos, tamaño, ángulo, color)` | |
| `sphere(pos, radio, color)` | |
| `line(a, b, color)`, `triangle(a, b, c, color)` | |
| `grid(n, separación)` | rejilla en el suelo |

## OpenGL directo

Para construir tu propio motor, `gfx` expone OpenGL 1.1 (`glBegin`,
`glVertex3f`, `glColor4f`, `glMatrixMode`, `glLoadMatrixf`, `glPushMatrix`,
`glTranslatef`, `glRotatef`, `glEnable`...), y `gfx.load_matrix(m)` carga una
`math.Mat4`:

```lich
let proy = math.Mat4.perspective(1.0, aspecto, 0.1, 100)
gfx.glMatrixMode(gfx.GL_PROJECTION)
gfx.load_matrix(proy)
gfx.glBegin(gfx.GL_TRIANGLES)
gfx.glColor3f(1, 0, 0)
gfx.glVertex3f(0, 1, 0)
gfx.glVertex3f(-1, -1, 0)
gfx.glVertex3f(1, -1, 0)
gfx.glEnd()
```

## Hacia un motor moderno

Lich tiene todo lo necesario para un motor serio: structs con la misma
disposición que en C (para subirlos a la GPU), punteros, arreglos fijos,
`mem` para buffers y llamada directa a C. Para OpenGL 3.3+/Vulkan:

1. Declara las funciones modernas con `extern fn` (o integra
   [glad](https://glad.dav1d.de/) con `csource`).
2. Usa `math.Mat4` para tus matrices y pásalas con `m.m.ptr`.
3. Guarda tus vértices en `[f32]` y pásalos con `.ptr`.

Consulta `ROADMAP.md`: un módulo `gpu` (OpenGL 3.3 con shaders) está planificado.
