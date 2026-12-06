# Versiones y entornos

## Varias versiones a la vez

Puedes tener instaladas varias versiones de Lich y **no chocan**: cada una vive
en su propia carpeta y la orden `lich` elige cuál usar.

```text
%LOCALAPPDATA%\Programs\Lich\
├── bin\lich.exe                    ← lanzador común (en el PATH)
└── versions\
    ├── 0.1.0-alpha\                  ← cada versión completa y separada
    └── 0.2.0-alpha\
```

Instalar una versión más nueva o más vieja sólo añade su carpeta; desinstalar una
(desde *Aplicaciones* de Windows o el menú Inicio) sólo borra esa. Tu código no
cambia: es la orden `lich` la que elige la versión.

### ¿Qué versión se usa?

De más a menos prioritaria:

1. La variable `LICH_VERSION` (la pone un entorno virtual al activarse).
2. El archivo `.lich-version` más cercano (en la carpeta actual o las de encima).
3. La versión **global** (`~/.lich/config.toml`).
4. La más reciente instalada.

```powershell
lich versions                  # lista las instaladas y cuál está en uso (y por qué)
lich use 0.1                   # esta carpeta usará la 0.1 más nueva (crea .lich-version)
lich use 0.2.0-alpha --global  # versión por defecto para todo el equipo
lich which                     # ruta del lich en uso
```

`lich use` acepta la versión completa (`0.2.0-alpha`), un prefijo (`0.2`) o un canal
(`beta`, `stable`).

> **Consejo:** sube `.lich-version` a git: así todo tu equipo (y GitHub Actions)
> usa la misma versión del lenguaje.

## Entorno global

`~/.lich/global/packages` contiene paquetes disponibles para **todos** tus
proyectos:

```powershell
lich add -g utilidades https://github.com/usuario/utilidades
```

## Entornos virtuales

Un **entorno virtual** es una carpeta `.lich-env` dentro de tu proyecto con sus
propios paquetes (y, si quieres, su versión de Lich). Así dos proyectos pueden usar
versiones distintas de una librería sin pisarse.

```powershell
lich env create                     # crea .lich-env
lich env create --version 0.1       # ... y fija la versión de Lich del proyecto
lich add --env graficos https://github.com/usuario/graficos
lich env info                       # qué versión, entorno y paquetes se usan
lich env remove                     # borra el entorno
```

Activarlo en la terminal (opcional: Lich ya lo detecta solo en la carpeta del
proyecto):

| Terminal | Orden |
|---|---|
| PowerShell | `. .\.lich-env\activate.ps1` |
| cmd | `.lich-env\activate.bat` |
| bash / zsh | `source .lich-env/activate` |

Al activarlo, el prompt muestra `(lich proyecto)`; para salir: `lich-deactivate`
(PowerShell), `.lich-env\deactivate.bat` (cmd) u `lich_deactivate` (bash).

### Dónde se buscan los módulos

Cuando escribes `use algo`, Lich busca en este orden:

1. junto al archivo y en la raíz del proyecto,
2. `packages/` del proyecto (lo que añade `lich add`),
3. el entorno virtual activo (`.lich-env/packages`),
4. el entorno global (`~/.lich/global/packages`),
5. la librería estándar.

## Editores

* **VS Code** muestra en la barra de estado la versión y si hay entorno; con un clic
  eliges otra versión (crea `.lich-version`).
* Los editores usan `lich ide env` para saber exactamente qué Lich y qué carpetas están
  activas.
