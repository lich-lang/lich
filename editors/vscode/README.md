# Lich para Visual Studio Code

Soporte oficial del lenguaje **Lich**: hermoso como Python, rápido como C.

![Lich](icon.png)

## Qué incluye

* **Detecta Lich sola** — entorno virtual del proyecto (`.lich-env`), `PATH`,
  la instalación por defecto o una copia de desarrollo. La versión aparece en la
  barra de estado; haz clic para cambiarla.
* **Errores mientras trabajas** — al abrir y guardar, con el mensaje, la pista para
  arreglarlo y un enlace a la explicación completa (`E0201`…).
* **Autocompletado** — palabras clave, funciones integradas, módulos tras `use`,
  funciones de la librería estándar tras `math.`, `vk.`…, símbolos del archivo y
  miembros de tus clases tras `self.`.
* **Información al pasar el ratón** e **ir a la definición** (también en la librería estándar).
* **Esquema del archivo** (Outline) con clases, métodos, campos y funciones.
* **Ejecutar con un clic** (▶ arriba a la derecha, o `Ctrl+F5`), compilar en release
  (`Ctrl+Shift+B`), pruebas, formato (`lich fmt`).
* **Temas**: *Lich Gótico* (oscuro) y *Lich Pergamino* (claro).
* **Fragmentos**: `class`, `classis`, `interface`, `scenegame`, `appscreens`,
  `datatable`, `vulkanloop`, `gameloop`, `webapp`, `main`, `fn`, `for`…

## Comandos (Ctrl+Shift+P → «Lich»)

| Comando | Qué hace |
|---|---|
| Lich: Ejecutar archivo | `lich run` del archivo actual |
| Lich: Compilar (release) | ejecutable optimizado |
| Lich: Elegir versión de Lich | crea `.lich-version` en la carpeta |
| Lich: Crear entorno virtual | `.lich-env` con sus propios paquetes |
| Lich: Explicar un código de error | `lich explain E0xxx` |
| Lich: Abrir la documentación | documentación local (sin internet) |
| Lich: Volver a detectar Lich | tras instalar o cambiar de versión |

## Ajustes

* `lich.path` — ruta de `lich` si no está en el PATH.
* `lich.checkOnSave` — buscar errores al abrir/guardar (activado).

## Requisitos

Lich instalado (instalador oficial o `lich` en el PATH). La extensión no necesita
Node.js ni nada más.
