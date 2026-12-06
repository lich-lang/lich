# Instalación

## Windows (recomendado: instalador)

1. Ejecuta **`LichSetup-<versión>.exe`**. Funciona en Windows 10/11 x64 y ARM64,
   sin permisos de administrador. Hay tres ediciones con el mismo contenido:
   universal (detecta tu procesador), `-x64` y `-arm64`; y un `.zip` portátil.
2. Sigue el asistente. Opciones recomendadas: *Añadir 'lich' al PATH*, *Extensión de
   VS Code*, *Asociar archivos .lich* y *Usar esta versión por defecto*.
3. Al terminar, abre una terminal **nueva** y escribe:

```
lich doctor
```

`lich doctor` comprueba que todo esté listo y te dice qué falta.

### Requisitos

Lich necesita dos cosas en tu equipo:

| Requisito | Para qué | Cómo conseguirlo |
|---|---|---|
| **Python 3.10+** | ejecuta el compilador de Lich | <https://www.python.org/downloads/> (marca *Add to PATH*) |
| **Un compilador de C** | convierte el C generado en un `.exe` | GCC vía MSYS2, Clang o Zig |

Instalar GCC con MSYS2 (Windows):

```
winget install MSYS2.MSYS2
C:\msys64\usr\bin\bash -lc "pacman -S --noconfirm mingw-w64-ucrt-x86_64-gcc"
```

y añade `C:\msys64\ucrt64\bin` al PATH. Alternativa ligera: descarga
[Zig](https://ziglang.org/download/), descomprímelo, añádelo al PATH y define
`LICH_CC=zig`.

## Linux y macOS

```
git clone <tu-repositorio>/lich ~/.lich-lang
sudo apt install gcc python3        # Debian/Ubuntu   (macOS: xcode-select --install)
echo 'alias lich="python3 ~/.lich-lang/compiler/lich.py"' >> ~/.bashrc
```

> El framework `game` nativo funciona hoy en Windows. En Linux/macOS usa la
> integración `raylib` (ver [Juegos](13-framework-juegos.md#otras-plataformas)).

## Sin instalar nada (modo portátil)

Desde la carpeta de Lich:

```
python compiler/lich.py run examples/hola.lich
```

## Comprobar la instalación

```
lich version
lich new hola
cd hola
lich run
```

Deberías ver:

```
  ✓ compilado hola.exe [debug] en 0.9s
  ─────────────────────────────────────────
¡Hola desde hola! 👋
...
```

## Qué se instala

```text
%LOCALAPPDATA%\Programs\Lich\
├── bin\                lich.exe            (en el PATH)
└── versions\
    └── 0.2.0-alpha\    compilador, runtime, librería, documentación, ejemplos
```

Puedes instalar **varias versiones**: cada una va a su carpeta y no chocan. Elige
cuál usar con `lich use` (ver [Versiones y entornos](32-versiones-y-entornos.md)).
Si tenías Lich 0.1, el instalador la conserva movida a `versions\0.1.0-alpha`.

Instalación silenciosa (empresas, scripts):

```powershell
LichSetup.exe /S /arch=auto /type=full /nodefault /novscode
```

## Desinstalar

*Configuración → Aplicaciones → Lich <versión> → Desinstalar*, o el acceso del menú
Inicio. Se borra **sólo esa versión**; al quitar la última también se eliminan los
lanzadores, el PATH, los accesos y la extensión de VS Code.

## Actualizar

`lich upgrade` (si instalaste desde git) o ejecuta el instalador de la versión nueva: conserva tus proyectos. Consulta tu versión y su canal con `lich version`.
