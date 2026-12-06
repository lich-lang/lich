# Vulkan

Vulkan es la API gráfica moderna de alto rendimiento (la de los motores de juego
actuales). El módulo `vulkan` te da acceso a ella **sin instalar el SDK**: Lich
carga el controlador de tu tarjeta gráfica al ejecutar.

![Demo de Vulkan](img/vulkan-demo.png)

## Lo básico

```lich
use vulkan as vk

fn main()
    print(vk.devices())                    // GPUs con Vulkan
    if not vk.open(900, 560, "Hola Vulkan")
        print("No se pudo:", vk.error())    // explica el motivo
        return
    while vk.running()                      // Esc o cerrar la ventana para salir
        if vk.begin(vk.rgb(16, 16, 22))     // limpia la pantalla
            vk.rect(100, 100, 200, 120, vk.VIOLET)
            vk.text(20, 20, "GPU: $(vk.gpu()) · {vk.fps():.0} FPS", 18, vk.WHITE)
            vk.end()                        // muestra el fotograma
    vk.close()
```

`vk.begin` devuelve `false` cuando no se puede dibujar (por ejemplo, con la ventana
minimizada): en ese caso, simplemente salta ese fotograma.

| Función | Qué hace |
|---|---|
| `available()` / `error()` / `devices()` | comprobar Vulkan, motivo de error, lista de GPUs |
| `open(w, h, título)` / `running()` / `close()` | ventana con Vulkan |
| `begin(color)` / `end()` | empezar y mostrar cada fotograma |
| `rect(x, y, w, h, color)` | rectángulo relleno (la GPU lo dibuja directamente) |
| `text(x, y, texto, tamaño, color)` | texto |
| `vsync(on)` | sincronización vertical (activada por defecto) |
| `width()` `height()` `dt()` `time()` `fps()` `gpu()` | información |
| `key(código)` `mouse_x()` `mouse_y()` `mouse_down(b)` | entrada |
| `pipeline(vert, frag)` / `draw(id, vértices)` / `param(i, v)` | shaders propios |
| `plasma()` | efecto incluido (fondo animado), sin SDK |

Los colores usan el formato `0xRRGGBBAA` de `game` (`vk.rgb(r, g, b)` los crea).

## Formas suavizadas

Además de `vk.rect` y `vk.text`, el módulo dibuja formas con **bordes suavizados
(antialiasing) y transparencia**, calculadas en la GPU:

![Vulkan con formas suavizadas](img/vulkan-demo.png)

```lich
use vulkan as vk

fn main()
    if not vk.available() or not vk.open(640, 400, "Formas")
        print("Sin Vulkan:", vk.error())
        return
    while vk.running()
        if vk.begin(vk.rgb(16, 16, 22))
            vk.round_rect(40, 40, 260, 140, 18, vk.rgba(124, 92, 255, 200))    // relleno translúcido
            vk.round_rect(40, 40, 260, 140, 18, vk.WHITE, 2)                    // sólo el borde
            vk.circle(420, 200, 70, vk.rgba(255, 255, 255, 120))
            vk.circle(420, 200, 90, vk.VIOLET, 4)                               // anillo
            vk.line(40, 300, 600, 360, 6, vk.RED)
            vk.end()
    vk.close()
```

| Función | Dibuja |
|---|---|
| `vk.rect(x, y, w, h, color)` | rectángulo (opaco: el camino más rápido; con alfa usa la GPU) |
| `vk.round_rect(x, y, w, h, radio, color, grosor = 0)` | rectángulo redondeado (o su borde si grosor > 0) |
| `vk.circle(x, y, r, color, grosor = 0)` | círculo (o anillo) |
| `vk.line(x1, y1, x2, y2, grosor, color)` | línea gruesa con extremos redondeados |
| `vk.rgba(r, g, b, a)` | color con transparencia |

Sus shaders no vienen del Vulkan SDK: **los genera Lich al abrir la ventana** con el
módulo `spirv` (distancias con signo para la forma y un borde de un píxel
suavizado). Las formas usan los parámetros 0–16; si usas `vk.param` para tus propios
shaders, fija tus valores justo antes de cada `vk.draw`.


## Shaders propios

Para dibujar con tus propios shaders, escríbelos en GLSL y compílalos a SPIR-V con
`glslc`, que viene con el [Vulkan SDK](https://vulkan.lunarg.com/):

```text
// fondo.vert — triángulo que cubre toda la ventana
#version 450
layout(location = 0) out vec2 uv;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
```

```text
// fondo.frag — recibe 32 números de Lich en "pc.p"
#version 450
layout(push_constant) uniform P { vec4 p[8]; } pc;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
    float t = pc.p[0].x;                       // vk.param(0, tiempo)
    color = vec4(uv.x * 0.5, uv.y * 0.5, 0.5 + 0.5 * sin(t), 1.0);
}
```

```powershell
glslc fondo.vert -o fondo.vert.spv
glslc fondo.frag -o fondo.frag.spv
```

```lich
use vulkan as vk

fn main()
    if not vk.open(800, 600, "Shaders") => return
    let fondo = vk.pipeline("fondo.vert.spv", "fondo.frag.spv")
    if fondo < 0 => print(vk.error())
    while vk.running()
        if vk.begin(vk.BLACK)
            vk.param(0, vk.time())       // pc.p[0].x en el shader
            vk.draw(fondo, 3)            // 3 vértices = el triángulo de pantalla completa
            vk.rect(20, 20, 60, 60, vk.WHITE)
            vk.end()
    vk.close()
```

* Los shaders reciben **32 números** (`vk.param(0..31, valor)`) como *push
  constants* de 128 bytes: `pc.p[0].x` es el parámetro 0, `pc.p[0].y` el 1…
  `pc.p[1].x` el 4, etc.
* `vk.draw(id, n)` dibuja `n` vértices como triángulos; generas las posiciones en el
  shader con `gl_VertexIndex` (sin buffers).
* `vk.pipeline_words(vert, frag)` acepta el SPIR-V ya cargado en listas `List<u32>`;
  así funciona `vk.plasma()`, cuyo SPIR-V genera Lich (con el módulo `spirv` de la librería estándar; ver `tools/spirv_builtin.lich`).

## Compatibilidad

| Sistema | Estado |
|---|---|
| Windows x64 y ARM64 | ventana, dibujo y shaders (probado en GPU Qualcomm Adreno) |
| Linux / macOS (MoltenVK) | `available()`, `devices()` e `error()`; la ventana Vulkan llegará más adelante — usa `game` mientras tanto |

> **Nota:** si `vk.available()` devuelve `false`, actualiza el controlador de tu
> tarjeta gráfica (NVIDIA, AMD, Intel o Qualcomm incluyen Vulkan).

## ¿game o vulkan?

* **`game`** es más sencillo y completo (imágenes, sonido, 3D básico, mandos):
  ideal para la mayoría de juegos.
* **`vulkan`** es para cuando quieres la GPU al máximo, shaders propios o aprender
  cómo funcionan los motores gráficos modernos.
