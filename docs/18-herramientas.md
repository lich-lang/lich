# Herramientas: la orden `lich`

Escribe `lich` sin nada para ver todas las órdenes agrupadas. Si te equivocas
al escribir una (`lich rnu`), te sugiere la correcta.

## Proyecto

| Orden | Descripción |
|---|---|
| `lich new <nombre> [-t plantilla]` | crea un proyecto (`app`, `game`, `platformer`, `topdown`, `web`, `desktop`, `engine`, `lib`) |
| `lich init` | convierte la carpeta actual en un proyecto |
| `lich run [archivo \| carpeta] [args]` | compila en modo debug y ejecuta (`--time` mide cuánto tarda) |
| `lich build [objetivo] [-o salida]` | genera un ejecutable |
| `lich check` | sólo busca errores y avisos (muy rápido) |
| `lich test` | ejecuta los bloques `test` |
| `lich bench` | mide el rendimiento de los bloques `bench` (en release) |
| `lich watch` | recompila y vuelve a ejecutar cada vez que guardas un `.lich` |
| `lich fmt [--check]` | formatea el código |
| `lich clean` | borra cachés y builds |

Los argumentos para tu programa van detrás: `lich run app.lich datos.txt -v`
(o tras `--` si chocan con opciones de lich: `lich run app.lich -- --release`).

## Aprender y explorar

| Orden | Descripción |
|---|---|
| `lich repl` | consola interactiva (`:ayuda`, `:codigo`, `:deshacer`, `:limpiar`, `:salir`) |
| `lich explain [código]` | explica un error con ejemplo incorrecto y corregido |
| `lich std` | lista la librería estándar |
| `lich doc <módulo> [-o archivo.md]` | referencia de un módulo (tuyo o de `std`) |
| `lich docs` | abre la documentación completa |

## Administrar

| Orden | Descripción |
|---|---|
| `lich task [nombre]` | tareas de `[scripts]` |
| `lich bump patch\|minor\|major` | versión del proyecto |
| `lich dist` | empaqueta la aplicación en un .zip |
| `lich build --lib` | biblioteca .dll/.so + .h con las funciones `@export` |
| `lich build --target <plataforma>` | compila para otro sistema o procesador |
| `lich targets` | plataformas disponibles |

## Paquetes

`lich add <nombre> <url-git>`, `lich remove <nombre>`, `lich list`,
`lich install`, `lich update`.

## Sistema

`lich doctor` (diagnóstico), `lich info` (datos del proyecto),
`lich version` (con su canal: ver [Versiones y canales](27-versiones-y-canales.md)), `lich upgrade`, `lich completions powershell|bash` (autocompletado:
`lich completions powershell >> $PROFILE`).

## Por dentro

`lich tokens archivo.lich`, `lich ast archivo.lich` y `lich emit [-o salida.c]`
muestran cada etapa del compilador. Ver [Cómo funciona por dentro](23-como-funciona.md).

## Versiones y entornos

| Orden | Qué hace |
|---|---|
| `lich versions` | versiones instaladas y cuál está en uso (y por qué) |
| `lich use <versión>` | fija la versión para esta carpeta (`.lich-version`) |
| `lich use <versión> --global` | versión por defecto del equipo |
| `lich which` | ruta exacta del `lich` en uso |
| `lich env create [--version X]` | entorno virtual del proyecto (`.lich-env`) |
| `lich env info` | versión, entorno, paquetes extra y Python en uso |
| `lich env remove` | borra el entorno virtual |
| `lich add -g nombre url` | paquete en el entorno global |
| `lich add --env nombre url` | paquete en el entorno virtual activo |

Ver [Versiones y entornos](32-versiones-y-entornos.md).

## Para editores

| Orden | Devuelve (JSON) |
|---|---|
| `lich check --json archivo.lich` | errores y avisos con línea, columna, pista y código |
| `lich ide symbols archivo.lich` | clases, funciones, campos y métodos del archivo |
| `lich ide std` | módulos de la librería estándar con funciones y documentación |
| `lich ide env` | versión, carpetas y entorno en uso |

Las usan la [extensión de VS Code](30-vscode.md) y los [editores con tree-sitter](31-editores.md);
también sirven para integrar Lich en cualquier otro editor.

## Bibliotecas para otros lenguajes

`lich build archivo.lich --lib` genera la biblioteca nativa (`.dll`/`.so`), su `.h` y
envoltorios para Python (`.py`), C# (`.cs`) y C++ (`.hpp`). Ver
[Interoperabilidad](36-interoperabilidad.md).

## Opciones de compilación

| Opción | Efecto |
|---|---|
| (ninguna) | modo debug rápido de compilar (`-O1`), comprobaciones activas |
| `--release` | optimización máxima (`-O3`) y ejecutable estático en Windows |
| `--debug` | sin optimizar, con símbolos para depuradores (gdb/lldb) |
| `--native` | optimiza para tu procesador exacto (`-march=native`) |
| `--no-bounds` | quita la comprobación de índices (más rápido, menos seguro) |
| `--gui` | aplicación de ventana sin consola (Windows) |
| `--cc <compilador>` | `gcc`, `clang`, `zig`, `tcc` |
| `--emit-c <archivo>` | guarda el C generado |
| `--target <plataforma>` | `windows-x64`, `windows-arm64`, `linux-x64`, `linux-arm64`, `macos-arm64`, `macos-x64`, `wasm` |
| `--lto` | optimización entre módulos |

Lich guarda en caché lo ya compilado (`~/.lich/cache`): si nada cambió, no
recompila.

## Pruebas

```lich
fn sumar(a: i32, b: i32) -> i32 => a + b

test "sumar números"
    assert(sumar(2, 3) == 5)
    assert(sumar(-1, 1) == 0, "los opuestos suman cero")
```

```
lich test
  ✓ sumar números

  1/1 pruebas pasaron
```

Un fallo muestra el archivo, la línea y la condición. Las pruebas no se
incluyen en los ejecutables normales.

## Depuración

* Los errores de ejecución muestran la **línea de Lich** que falló.
* `lich build --debug` + `gdb programa.exe`: el depurador muestra tu código
  `.lich` (Lich emite directivas `#line`).
* `print` acepta cualquier valor, incluidos structs y colecciones.

## Editor

La extensión de VS Code (`editors/vscode`) aporta resaltado de sintaxis,
interpolación coloreada, autoindentación, plegado y fragmentos (`main`, `fn`,
`struct`, `match`, `gameloop`, `webapp`, `test`...). El instalador puede
instalarla automáticamente.

## Variables de entorno

| Variable | |
|---|---|
| `LICH_CC` | compilador de C por defecto |
| `NO_COLOR` | desactiva colores |
| `LICH_MAX_FRAMES`, `LICH_SCREENSHOT` | pruebas automáticas de `game` |

## Herramientas del proyecto (escritas en Lich)

Todas las herramientas con las que se construye Lich están escritas en Lich y se
ejecutan con `lich run tools/<nombre>.lich`:

| Herramienta | Qué hace |
|---|---|
| `run_tests.lich` | ejecuta la batería de pruebas (tests/ y las pruebas de std/) |
| `check_docs.lich` | compila cada ejemplo de la documentación |
| `selfhost.lich` | compara el lexer escrito en Lich con el del compilador |
| `build_docs.lich` | genera la documentación web sin conexión |
| `build_vsix.lich` | empaqueta la extensión de VS Code |
| `build_grammar.lich` | compila la gramática tree-sitter y arma el paquete para Scrakk |
| `make_logo.lich` | genera iconos, logotipos y banners desde el arte original |
| `spirv_builtin.lich` | genera y verifica los shaders SPIR-V incluidos |
| `benchmarks.lich` | compara el rendimiento con C, C#, JavaScript y Python |
| `release.lich` | publica una versión (números, documentación, instaladores, git) |
| `lep.lich` | crea una propuesta de mejora del lenguaje (LEP) |
