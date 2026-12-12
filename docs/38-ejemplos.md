# Galería de ejemplos

Todos están en la carpeta `examples` de Lich. Ábrelos en tu editor o ejecútalos con `lich run examples/<carpeta>`.

| Ejemplo | Qué enseña | Módulos |
|---|---|---|
| `hola.lich` | el programa más pequeño | — |
| `juego_estrellas.lich` | bucle de juego, entrada, colisiones | `game` |
| `plataformas` | juego de plataformas con física y mapa de tiles | `game`, `physics`, `tilemap` |
| `poo_juego` | **juego con clases**: escenas, entidades, herencia | `scene`, `game` |
| `app_notas` | **app con pantallas** y navegación | `app`, `ui` |
| `escritorio` | interfaz inmediata: botones, deslizadores, textos | `ui` |
| `motor3d` | cubos 3D con cámara | `gfx` |
| `vulkan` | **Vulkan**: shaders SPIR-V, rectángulos, texto | `vulkan` |
| `servidor_web` | servidor HTTP con rutas | `web` |
| `tareas_cli` | programa de terminal con argumentos y archivo | `cli`, `fs`, `json` |
| `ffi_c` | llamar a una función de C | `extern` |
| `integraciones/raylib` | usar la librería raylib | `raylib` |
| `benchmark` | comparar la velocidad con C y Python | `bench` |

## Juego con clases (poo_juego)

![Esquiva](img/juego-escenas.png)

Una nave esquiva rocas. Muestra cómo dividir un juego en clases: `Nave` y `Roca`
heredan de `scene.Entity`, `Nivel` de `scene.Scene`, y el framework se encarga del
bucle, las colisiones y el dibujo por capas. Explicación completa en
[Frameworks de apps y de escenas](34-apps-y-escenas.md).

## App de notas (app_notas)

![Notas](img/app-notas.png)

Tres pantallas (lista, editor y ajustes) con navegación, avisos y tema guardado.

## Vulkan (vulkan)

![Vulkan](img/vulkan-demo.png)

Fondo de plasma con un shader SPIR-V generado por Lich, rectángulos animados por
GPU, texto y control con el teclado. Funciona sin el Vulkan SDK.

## Crear tus propios ejemplos

```powershell
lich new mi_juego -t game      # plantillas: app, game, platformer, topdown, web, desktop, engine, lib
cd mi_juego
lich run
```

> **Consejo:** si haces un ejemplo bonito, compártelo: abre un *pull request* en el
> repositorio de Lich añadiéndolo a `examples/` (ver [Mejorar Lich](22-mejorar-lich.md)).
