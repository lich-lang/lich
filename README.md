<p align="center">
  <img src="assets/brand/lich-banner.png" alt="Lich — Hermoso como Python, rápido como C" width="100%">
</p>

<p align="center">
  <a href="https://github.com/lich-lang/lich/releases/latest"><img alt="Versión" src="https://img.shields.io/github/v/release/lich-lang/lich?include_prereleases&label=versi%C3%B3n&color=7c5cff&style=flat-square"></a>
  <a href="https://github.com/lich-lang/lich/actions/workflows/tests.yml"><img alt="Pruebas" src="https://img.shields.io/github/actions/workflow/status/lich-lang/lich/tests.yml?branch=main&label=pruebas&style=flat-square"></a>
  <a href="LICENSE"><img alt="Licencia MIT" src="https://img.shields.io/badge/licencia-MIT-5fb38a?style=flat-square"></a>
  <a href="https://lich-lang.github.io/lich"><img alt="Documentación" src="https://img.shields.io/badge/docs-en%20espa%C3%B1ol-e8b04a?style=flat-square"></a>
  <img alt="Plataformas" src="https://img.shields.io/badge/Windows-x64%20%C2%B7%20ARM64-2a2a33?style=flat-square">
</p>

<h3 align="center">Un lenguaje de programación compilado, en español,<br>con la sintaxis limpia de Python y la velocidad de C.</h3>

<p align="center">
  <a href="https://github.com/lich-lang/lich/releases/latest"><b>Descargar</b></a> ·
  <a href="https://lich-lang.github.io/lich"><b>Documentación</b></a> ·
  <a href="docs/40-aprende-paso-a-paso.md">Aprende paso a paso</a> ·
  <a href="docs/39-chuleta.md">Chuleta</a> ·
  <a href="docs/38-ejemplos.md">Ejemplos</a> ·
  <a href="docs/22-mejorar-lich.md">Contribuir</a>
</p>

---

```lich
use scene
use game

class Jugador is scene.Entity
    fn update(self, dt: f64)
        if game.key_down(game.KEY_RIGHT) => self.x += 300 * dt
        if game.key_down(game.KEY_LEFT) => self.x -= 300 * dt
    fn draw(self) => game.rect(self.x, self.y, self.w, self.h, game.CYAN)

class Nivel is scene.Scene
    fn start(self) => self.add(Jugador(x: 100, y: 300))
    fn draw_ui(self) => game.text("Hola, Lich · {game.fps()} FPS", 16, 12, 22, game.WHITE)

fn main() => scene.run(Nivel(), 960, 540, "Mi juego")
```

```powershell
lich run juego.lich        # compila a código nativo y lo ejecuta
```

## Por qué Lich

| | |
|---|---|
| **Fácil de leer** | indentación en vez de llaves, sin `;`, interpolación `"Hola $nombre"`, errores y documentación **en español**, se escribe con **cualquier teclado** |
| **Rápido de verdad** | compila a C y de ahí a código nativo (GCC, Clang o Zig): sin máquina virtual ni recolector de basura — [×1,5 de C](docs/19-rendimiento.md), por delante de C# y JavaScript |
| **Para proyectos grandes** | clases, herencia, interfaces, clases abstractas, `private`, módulos, paquetes, versiones paralelas y entornos virtuales |
| **Baterías incluidas** | juegos 2D, escenas, interfaces y apps, 3D, **Vulkan**, web, **SQL**, **regex**, imágenes, datos y estadística, física, ZIP, Python… |
| **Errores que enseñan** | cada error dice qué pasa, dónde y **cómo arreglarlo**; `lich explain` lo explica con ejemplos |
| **Buenas herramientas** | extensión de **VS Code** (errores en vivo, depurador, pruebas), gramática **tree-sitter** para Scrakk Studio, Neovim, Helix y Zed, formateador, REPL, pruebas y benchmarks integrados |
| **Se lleva bien con todos** | usa bibliotecas de C y Python; tus bibliotecas Lich se usan desde Python, C#, C++ y Rust |

<table>
<tr>
<td width="50%"><img src="docs/img/vulkan-demo.png" alt="Vulkan"><br><sub><b>Vulkan</b>: formas suavizadas con shaders generados por Lich — <code>examples/vulkan</code></sub></td>
<td width="50%"><img src="docs/img/app-tareas.png" alt="Gestor de tareas"><br><sub><b>Apps</b> con secciones, diálogos y ajustes — <code>examples/app_tareas</code></sub></td>
</tr>
<tr>
<td><img src="docs/img/juego-escenas.png" alt="Juego con escenas"><br><sub><b>Juegos</b> con clases y escenas — <code>examples/poo_juego</code></sub></td>
<td><img src="docs/img/tree-sitter-lich.png" alt="Resaltado tree-sitter"><br><sub><b>Editores</b>: gramática tree-sitter para Scrakk Studio, Neovim, Helix y Zed</sub></td>
</tr>
</table>

## Motor 2D completo (nuevo en 0.2)

Todo lo necesario para hacer un juego 2D de principio a fin: dibujo por lotes con
shaders, luces y texto TTF; cámara, animaciones fluidas y partículas; física con giros,
bisagras y cuerdas; mapas de Tiled (también isométricos y hexagonales), A*, audio con
streaming, controles cambiables, menús, partidas guardadas y una consola de
depuración que graba y repite partidas. Empieza con `lich new mi_juego -t platformer`
y lee la [guía del motor 2D](docs/46-guia-motor-2d.md).

<table>
<tr>
<td width="50%"><img src="docs/img/motor-cueva.png" alt="Plataformas"><br><sub><b>Plataformas</b> con física, autotiles y A* — <code>examples/cueva.lich</code></sub></td>
<td width="50%"><img src="docs/img/motor-dibujo2d.png" alt="Luces y sombras"><br><sub><b>Luces y sombras</b>, shaders y texto — <code>examples/dibujo2d.lich</code></sub></td>
</tr>
<tr>
<td><img src="docs/img/motor-giros.png" alt="Física con giros"><br><sub><b>Física con giros</b>, bisagras, cuerdas y muelles</sub></td>
<td><img src="docs/img/motor-menu.png" alt="Menús y HUD"><br><sub><b>Menús y HUD</b> con teclado, mando y ratón</sub></td>
</tr>
</table>

| 10 000 sprites | 5 000 personajes animados | 5 000 cuerpos chocando | Reservas por fotograma |
|---|---|---|---|
| **~2 000 FPS** (×28 desde 0.1) | **~750 FPS** | **~320 FPS** | **0** |

<sub>Medido con <code>tools/bench_juego.lich</code> en un portátil con GPU integrada (Adreno X1-45). Detalles en <a href="docs/19-rendimiento.md">Rendimiento</a>.</sub>

## Lo que hace único a Lich

```lich
tweak VELOCIDAD = 320                   // cámbialo con el programa abierto: se aplica al instante

## Herramienta de terminal completa: --opciones, tipos, errores y --help automáticos.
fn main(archivo: str, veces: int = 1, verbose: bool = false)
    every 2s => guardar()               // temporizadores sin variables
    let giro = 45deg                    // números con unidades: s ms deg % mb…
    let plantilla = embed("base.html")  // un archivo dentro del .exe
    let arma = jugador?.arma?.nombre ?? "manos"
    let titulo = leer(archivo)
        .trim()                         // cadenas de métodos en varias líneas
        .upper()
    let top = puntos then ordenar then primeros_tres
```

Y además: contratos `requires`/`ensures` gratis en `--release`, JSON automático con
`to_json`/`from_json`, `bench` y `test` integrados, `dbg()` y **shaders de GPU escritos
en Lich** sin el Vulkan SDK. → [Funciones únicas](docs/25-funciones-unicas.md) ·
[Lich moderno](docs/41-lenguaje-moderno.md)

## Instalación

**Windows 10/11 (x64 y ARM64)** — descarga `LichSetup-<versión>.exe` desde
[**Releases**](https://github.com/lich-lang/lich/releases/latest) y sigue el asistente.
Instala el compilador, la extensión de VS Code, el paquete para Scrakk Studio y la
documentación sin conexión. No necesita permisos de administrador y varias versiones
pueden convivir.

```powershell
lich doctor                  # comprueba que todo está listo
lich new mi_juego -t game    # plantillas: app, game, platformer, topdown, web, desktop, engine, lib
cd mi_juego
lich run
```

**Desde el código fuente** (cualquier sistema, con Python 3.10+ y un compilador de C):

```sh
git clone https://github.com/lich-lang/lich
python lich/compiler/lich.py run lich/examples/hola.lich
```

Más detalles en [Instalación](docs/02-instalacion.md).

## Aprende

| | |
|---|---|
| 🌱 [Programar desde cero](docs/00-programar-desde-cero.md) | si nunca has programado |
| 🎓 [Aprende Lich paso a paso](docs/40-aprende-paso-a-paso.md) | 14 pasos con ejercicios, pistas y soluciones |
| 📖 [Documentación completa](https://lich-lang.github.io/lich) | 44 capítulos, con buscador; también sin conexión con `lich docs` |
| ✍️ [Cuaderno de ejercicios](docs/37-ejercicios.md) | práctica con soluciones |
| 📄 [Chuleta](docs/39-chuleta.md) | todo el lenguaje en una página |

## El proyecto

```text
compiler/    compilador (lichc, en Python) y compilador escrito en Lich (en marcha)
runtime/     código C que acompaña a cada programa
std/         librería estándar, escrita en Lich
tools/       herramientas del proyecto, todas escritas en Lich
docs/        documentación (Markdown → web sin conexión)
editors/     extensión de VS Code, gramática tree-sitter y paquete para Scrakk
installer/   instalador de Windows y lanzador lich.exe
examples/    programas de ejemplo y banco de rendimiento
tests/       batería de pruebas
```

Cómo funciona por dentro: [Cómo funciona Lich](docs/23-como-funciona.md) ·
Hoja de ruta: [ROADMAP.md](ROADMAP.md)

## Estado

Lich está en **Alpha** (`0.2.0`): el lenguaje y la librería pueden cambiar entre
versiones. Probado en Windows x64 y ARM64; la compilación cruzada a Linux, macOS y
WebAssembly funciona pero todavía no tiene pruebas automáticas en esas plataformas.
El compilador de referencia está escrito en Python y se está reescribiendo en Lich.

## Contribuir

¡Toda ayuda cuenta, sepas programar o no: corregir una errata, proponer una idea,
añadir un ejemplo o un módulo! Empieza por [Cómo mejorar Lich](docs/22-mejorar-lich.md).
Las ideas grandes se discuten como propuestas en [docs/evolucion](docs/evolucion/README.md).

```powershell
lich run tools/run_tests.lich     # antes de enviar un cambio
```

## Licencia y créditos

Lich es software libre con licencia **[MIT](LICENSE)**: puedes usarlo, modificarlo y
distribuirlo, también en proyectos comerciales, **conservando el aviso de copyright**.
Los programas que escribas con Lich son tuyos. Si publicas una versión modificada,
mantén [`LICENSE`](LICENSE) y [`NOTICE`](NOTICE), indica que se basa en Lich y usa
otro nombre y logotipo.

**Creado por ThLicht.** © 2026 ThLicht y los colaboradores de Lich.
