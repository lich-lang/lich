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