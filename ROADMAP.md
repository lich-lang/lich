# Hoja de ruta

Las propuestas detalladas están en [docs/evolucion](docs/evolucion/README.md).
Cada versión recorre los canales Alpha → Beta → RC → Stable (ver [versiones y canales](docs/27-versiones-y-canales.md)).

El lenguaje se llamó Lyra y después Orvyn; como **Lich** la numeración empieza en 0.1.0.

## 0.1.0 — Lich ✅ (Alpha)
- [x] Nombre, emblema e identidad de Lich (generada con herramientas en Lich)
- [x] Lenguaje: clases, herencia, interfaces, `?.`/`??`, contratos, `prop`, abstractas, JSON automático,
      `main` con argumentos con tipo, `embed`, cadenas de métodos en varias líneas
- [x] Funciones únicas: unidades, every/after, tweak, in, `then`, auto, bench, atributos
- [x] Librería: `sql` (SQLite, PostgreSQL, MySQL), `regex`, `image`, `spirv`, `zip`, apps con secciones y diálogos
- [x] Vulkan con formas suavizadas y shaders generados en Lich; texto Unicode en ventanas
- [x] Editores: VS Code (errores, pruebas, depurador, tareas, renombrar) y gramática tree-sitter
      (Scrakk Studio, Neovim, Helix, Zed)
- [x] Todas las herramientas del proyecto escritas en Lich; lexer autohospedado
- [x] Versiones paralelas, entornos, instalador x64/ARM64 limpio, documentación sin conexión

## 0.1.x — hacia Stable
- [ ] Pruebas automáticas reales en Linux, macOS y Windows ARM64 (CI)
- [ ] Probar el backend raylib en Linux/macOS y el objetivo WebAssembly
- [ ] Parser escrito en Lich (fase 2 del autohospedaje)

## 0.2.0 — Motor 2D y rendimiento
- [x] Fase 0: banco `tools/bench_juego.lich` (6 escenas) con línea base en docs/19
- [x] Fase 0: corregidos `prop` como valor temporal, asignar `var` de otro módulo, alias `type` como
      constructor; nuevo `process.start` (no bloquea), `os.memory_used/peak`
- [x] Fase 0: perfilador integrado `profile` (zonas por fotograma, `game.draw_profile`)
- [x] Fase 1: renderizador por lotes (buffers de vértices, atlas, sin límites fijos, recorte, contadores)
- [x] Fase 2: bucle de juego y memoria (paso fijo, limitador de FPS, arena por fotograma, pools, time_scale)
- [x] Fase 3: dibujo 2D (sprites completos, mezclas, formas, lienzos, shaders, luces, texto TTF, JPEG, pixel art)
- [x] Fase 4: cámara y animación (Camera2D, parallax, animaciones JSON, secuencias, emisores)
- [x] Fase 5: física y mundo (formas, capas, raycast, rejilla espacial, controlador, Tiled, A*)
- [x] Fase 6: sonido, entrada, datos y organización (OGG, acciones, guardado, recursos, recarga en caliente)
- [x] Cierre: auditoría completa ([estado del motor 2D](docs/45-estado-motor-2d.md)), `anim` sin reservas, plantillas `platformer` y `topdown`, fragmentos de VS Code, errores más claros
- [x] Lo que faltaba del motor: depuración en el juego (`debug`), física con giros y uniones, menús y HUD (`menu`), Tiled completo
- [ ] Probar `input` con teclas y mandos reales (`tools/probar_entrada.lich`)

## 0.3 — tipos más potentes
- [ ] Genéricos en funciones, structs y clases ([LEP-0001](docs/evolucion/LEP-0001-genericos.md))
- [ ] Enums con datos, `Option[T]`, `Result[T, E]` ([LEP-0003](docs/evolucion/LEP-0003-enums-con-datos.md))
- [ ] Servidor de lenguaje (LSP) estándar para cualquier editor
- [ ] Vulkan: texturas, buffers de vértices y ventana en Linux/macOS

## 0.4 — memoria y gráficos
- [ ] Destructores automáticos y propiedad ([LEP-0004](docs/evolucion/LEP-0004-destructores.md))
- [ ] Lambdas con captura ([LEP-0002](docs/evolucion/LEP-0002-closures.md))
- [ ] Canales entre hilos (`chan`)
- [ ] Módulo `gpu`: OpenGL 3.3 con shaders, buffers y texturas

## 0.5 — plataformas
- [ ] Backend nativo de `game` para Linux (X11/Wayland) y macOS (Cocoa) sin raylib
- [ ] HTTPS en el cliente y el servidor
- [ ] Registro central de paquetes

## 1.0 — Stable / LTS
- [ ] Compilador escrito en Lich (autoalojado) y distribuido como un único ejecutable
- [ ] Especificación formal del lenguaje y estabilidad garantizada
- [ ] Depurador integrado y perfilador