# Módulos y paquetes

## Módulos

Cada archivo `.lich` es un módulo. Para usar otro:

```lich
use math                     # math.sqrt(2), math.Vec2(1, 2)
use juego.fisica             # archivo juego/fisica.lich → se usa como fisica.xxx
use web as w                 # con alias: w.App()
from math use Vec2, v2       # importa nombres sueltos: Vec2(1, 2)
from game use *              # importa todo lo público
```

Lich busca el módulo, en este orden:

1. Junto al archivo que lo importa.
2. En la carpeta del punto de entrada del proyecto (`src/`) y en la raíz.
3. En `packages/` (paquetes instalados).
4. En la librería estándar (`std/`).

Una carpeta puede ser un módulo si contiene `mod.lich` o `<carpeta>.lich`.

### Visibilidad

Todo lo declarado en un módulo es accesible con `modulo.nombre`. Por
convención, los nombres que empiezan por `_` son **internos**: no se importan
con `from x use *` y no deberían usarse desde fuera.

### Cambiar variables de otro módulo

Las variables declaradas con `var` en un módulo se pueden leer **y cambiar** desde
fuera con `modulo.nombre`. Las declaradas con `let` o `const` sólo se leen: el
compilador da un error claro si intentas cambiarlas.

```lich
use math

var nivel = 1        # en tu módulo 'ajustes' sería:  ajustes.nivel = 2

fn main()
    nivel += 1
    print(nivel, math.PI)
    # math.PI = 3   -> error: no se puede modificar 'math.PI': es constante en el módulo 'math'
```

Si una variable sólo debe cambiar de una forma controlada (por ejemplo, un volumen
entre 0 y 100), sigue siendo buena idea ofrecer una función que la cambie.

### Orden e inicialización

El orden de las declaraciones no importa. Las variables globales de cada
módulo se inicializan antes de `main`, primero las de los módulos de los que
dependes.

## Proyectos: `lich.toml`

```toml
[package]
name = "mi_juego"
version = "1.2.0"
entry = "src/main.lich"
description = "Un juego de plataformas"
authors = ["Ana <ana@ejemplo.com>"]
license = "MIT"
lich = ">=0.1"            # versión mínima de Lich (se comprueba al compilar)

[build]
gui = true                 # sin ventana de consola en Windows
links = ["sqlite3"]        # bibliotecas de C adicionales
assets = ["assets"]        # carpetas que 'lich dist' incluye junto al ejecutable
memory = "auto"            # opcional: memoria automática (ver capítulo 26)

[profile.release]
lto = true
bounds = true
native = false

[scripts]
servidor = "lich run src/servidor.lich"
publicar = "lich dist && echo listo"

[dependencies]
fisica2d = "https://github.com/usuario/fisica2d.git"
ui_extra = { git = "https://github.com/usuario/ui_extra.git", tag = "v1.2" }
```

## Administrar el proyecto

| Orden | Qué hace |
|---|---|
| `lich task` / `lich task servidor` | lista / ejecuta las tareas de `[scripts]` |
| `lich bump patch\|minor\|major` | sube la versión del proyecto |
| `lich dist [--target ...]` | compila en release y empaqueta ejecutable + `assets` + README en `dist/nombre-versión-plataforma.zip` |
| `lich info` | resumen del proyecto (archivos, líneas, paquetes) |

## Paquetes

Un paquete es simplemente un repositorio git con archivos `.lich` (en la raíz
o en `src/`).

```
lich add fisica2d https://github.com/usuario/fisica2d.git
lich install          # descarga todo lo listado en [dependencies]
```

Los paquetes se guardan en `packages/` y se importan con `use fisica2d`.

### Versiones fijadas: `lich.lock`

Cada `lich add` / `lich install` anota en `lich.lock` el commit exacto de cada
paquete. Súbelo a git: así cualquier persona que haga `lich install` obtiene
**exactamente** las mismas versiones. `lich update` las actualiza y `lich list`
muestra el commit de cada una.

### Publicar tu paquete

1. `lich new mi_paquete -t lib`
2. Escribe tus funciones en `src/mi_paquete.lich` (con bloques `test`).
3. Sube la carpeta a GitHub/GitLab.
4. Comparte la URL: otros la añaden con `lich add`.
