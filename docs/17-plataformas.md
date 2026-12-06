# Plataformas: sistemas y procesadores

Lich genera C estándar, así que puede llegar a casi cualquier máquina.
`lich targets` muestra qué puedes compilar desde tu equipo.

## Estado por plataforma

| Plataforma | Consola, web, red, hilos | `game` / `ui` / `gfx` | Cómo |
|---|---|---|---|
| Windows x64 | ✅ | ✅ nativo (Win32 + OpenGL) | `lich build` |
| Windows ARM64 (Snapdragon, Surface) | ✅ | ✅ nativo | `lich build --target windows-arm64` (Zig o LLVM-MinGW) |
| Linux x64 | ✅ | ✅ con raylib | `lich build` en Linux o `--target linux-x64` |
| Linux ARM64 (Raspberry Pi 4/5) | ✅ | ✅ con raylib | `--target linux-arm64` |
| macOS Apple Silicon / Intel | ✅ | ✅ con raylib | `--target macos-arm64` / `macos-x64` |
| WebAssembly (WASI) | ✅ consola (sin hilos/procesos) | ⚠️ con raylib + Emscripten | `--target wasm` |
| Android / iOS | ⚠️ C generado + NDK / Xcode | ⚠️ con raylib | `lich emit` |

✅ listo · ⚠️ pasos manuales

> Las plataformas Linux, macOS, ARM64 y WebAssembly se compilan con el mismo
> código, pero en esta versión **sólo Windows x64 está probado de forma
> automática**. Si encuentras un problema en otra plataforma, repórtalo.

## Compilar para otra plataforma

```
lich build --target linux-arm64          # desde Windows, para una Raspberry Pi
lich build --target windows-arm64
lich build --target macos-arm64
lich build --target wasm
lich dist --target linux-x64             # .zip listo para distribuir
```

La compilación cruzada usa **Zig** (un solo ejecutable que contiene
compiladores para todas las plataformas):

```
winget install zig.zig          # Windows
brew install zig                # macOS
snap install zig --classic      # Linux
```

También puedes fijar la plataforma de destino en `lich.toml`
(`[profile.release] target = "linux-x64"`).

## Windows on ARM

`lich doctor` detecta si tu PC es ARM64 aunque Python o GCC se ejecuten
emulados, y te avisa si tu compilador genera código x64 (que funciona, pero
emulado y más lento). Para código ARM64 nativo instala Zig o
[LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw): Lich los prefiere
automáticamente en máquinas ARM64.

## Gráficos fuera de Windows

En Windows, `game`, `ui` y `gfx` usan un backend propio (Win32 + OpenGL), sin
dependencias. En Linux, macOS, Android y Web usan **el mismo código Lich**
sobre [raylib](https://www.raylib.com), que debes tener instalada:

```
sudo apt install libraylib-dev     # Debian/Ubuntu
brew install raylib                # macOS
```

Diferencias: la vibración de los mandos y el bucle de sonidos (`play_loop`)
no están disponibles sobre raylib, y las funciones OpenGL 1.1 directas de
`gfx` (`glBegin`...) sólo funcionan en Windows.

También puedes usar raylib en Windows compilando con `-DLICH_USE_RAYLIB`
(`[profile.release] cflags = ["-DLICH_USE_RAYLIB"]`).

## Bibliotecas para otros lenguajes

`lich build --lib` produce `.dll` (Windows), `.so` (Linux) o `.dylib`
(macOS) con su cabecera `.h`: ver [Funciones únicas](25-funciones-unicas.md#bibliotecas-para-otros-lenguajes).

## Obtener el C generado

```
lich emit -o programa.c
```

Ese archivo, junto con `runtime/lich_rt.c`, `lich_extra.c` y `lich_rt.h` (y
`lich_canvas.c`/`lich_net.c` si usas `game` o `web`), compila con cualquier
compilador de C11: es la vía para microcontroladores, consolas o sistemas
exóticos.
