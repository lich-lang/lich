"""Detección e invocación del compilador de C (GCC, Clang, Zig, TCC) y de
las plataformas de destino (Windows / Linux / macOS / Web en x64 y ARM64)."""
import hashlib
import os
import platform
import shutil
import subprocess
import sys

from .errors import LichError

HOME = os.path.join(os.path.expanduser("~"), ".lich")
IS_WIN = os.name == "nt"
EXE = ".exe" if IS_WIN else ""
LIB_EXT = ".dll" if IS_WIN else (".dylib" if sys.platform == "darwin" else ".so")

# nombre -> (triple de Zig/Clang, extensión del ejecutable, nota)
TARGETS = {
    "windows-x64": ("x86_64-windows-gnu", ".exe", "Windows 10/11 en PC Intel/AMD"),
    "windows-arm64": ("aarch64-windows-gnu", ".exe", "Windows on ARM (Snapdragon, Surface Pro X...)"),
    "linux-x64": ("x86_64-linux-gnu", "", "Linux en PC Intel/AMD"),
    "linux-arm64": ("aarch64-linux-gnu", "", "Linux ARM: Raspberry Pi 4/5, servidores ARM"),
    "macos-arm64": ("aarch64-macos", "", "Mac con Apple Silicon (M1/M2/M3/M4)"),
    "macos-x64": ("x86_64-macos", "", "Mac con Intel"),
    "wasm": ("wasm32-wasi", ".wasm", "WebAssembly (WASI): consola en el navegador o servidores"),
}
WINDOWS_ONLY_LIBS = {"opengl32", "gdi32", "winmm", "user32", "comdlg32", "ws2_32", "kernel32", "shell32"}


# ---------------------------------------------------------------- configuración global
def config_path():
    return os.path.join(HOME, "config.toml")


def load_config():
    """~/.lich/config.toml: preferencias globales (las escribe el instalador u 'lich config')."""
    out = {}
    try:
        for line in open(config_path(), encoding="utf-8"):
            line = line.split("#")[0].strip()
            if "=" in line:
                k, v = line.split("=", 1)
                out[k.strip()] = v.strip().strip('"')
    except OSError:
        pass
    return out


def save_config(cfg):
    os.makedirs(HOME, exist_ok=True)
    with open(config_path(), "w", encoding="utf-8", newline="\n") as f:
        f.write("# Configuración global de Lich (lich config)\n")
        for k, v in sorted(cfg.items()):
            f.write(f'{k} = "{v}"\n')


CONFIG_KEYS = {
    "cc": "compilador de C preferido (gcc, clang, zig, tcc)",
    "target": "plataforma por defecto de los ejecutables (p. ej. windows-arm64)",
    "color": "colores en la terminal (on/off)",
    "release_lto": "usar LTO en --release (on/off)",
}


# ---------------------------------------------------------------- plataforma
def host_arch():
    """Arquitectura REAL de la máquina (también bajo emulación x64 en Windows ARM)."""
    if IS_WIN:
        try:
            import ctypes
            proc, native = ctypes.c_ushort(), ctypes.c_ushort()
            k = ctypes.windll.kernel32
            if hasattr(k, "IsWow64Process2") and k.IsWow64Process2(k.GetCurrentProcess(), ctypes.byref(proc), ctypes.byref(native)):
                if native.value == 0xAA64:
                    return "arm64"
                if native.value == 0x8664:
                    return "x64"
        except Exception:
            pass
        if os.environ.get("PROCESSOR_ARCHITEW6432", os.environ.get("PROCESSOR_ARCHITECTURE", "")).upper() == "ARM64":
            return "arm64"
    m = platform.machine().lower()
    return "arm64" if m in ("arm64", "aarch64", "armv8l") else "x64"


def host_os():
    if IS_WIN:
        return "windows"
    return "macos" if sys.platform == "darwin" else "linux"


def host_target():
    return f"{host_os()}-{host_arch()}"


def target_os(target):
    return (target or host_target()).split("-")[0]


def exe_ext(target=None):
    if not target:
        return EXE
    return TARGETS.get(target, ("", "", ""))[1]


def cc_arch(cmd):
    """Arquitectura para la que genera código un compilador (x64 / arm64)."""
    try:
        out = subprocess.run(cmd + ["-dumpmachine"], capture_output=True, text=True, timeout=20).stdout.strip()
    except Exception:
        return "?"
    return "arm64" if out.startswith(("aarch64", "arm64")) else ("x64" if out.startswith(("x86_64", "amd64")) else out)


# ---------------------------------------------------------------- compiladores
def find_cc(preferred=None):
    """Devuelve (tipo, comando base) del primer compilador de C disponible."""
    cands = []
    env = preferred or os.environ.get("LICH_CC") or load_config().get("cc")
    if env:
        cands.append(env)
    # en Windows ARM64 se prefiere un compilador que genere ARM64 nativo
    if IS_WIN and host_arch() == "arm64":
        cands += ["aarch64-w64-mingw32-clang", "clang"]
    cands += ["gcc", "clang", "cc", "zig", "tcc"]
    for name in cands:
        path = shutil.which(name)
        if path:
            base = os.path.basename(name).lower()
            if base.startswith("zig"):
                return "zig", [path, "cc"]
            if base.startswith("tcc"):
                return "tcc", [path]
            if "clang" in base:
                return "clang", [path]
            return "gcc", [path]
    return None, None


def cc_for_target(target, preferred=None):
    """Compilador capaz de generar código para `target` (None = esta máquina)."""
    if target and target not in TARGETS:
        raise LichError(f"plataforma desconocida '{target}'", hint="plataformas: " + ", ".join(TARGETS))
    kind, cmd = find_cc(preferred)
    if not target:
        return kind, cmd
    native_os = target_os(target) == host_os()
    if kind and kind != "zig" and native_os and cc_arch(cmd) == target.split("-")[1]:
        return kind, cmd            # el compilador local ya genera esa plataforma
    zig = shutil.which("zig")
    if zig:
        return "zig", [zig, "cc", "-target", TARGETS[target][0]]
    clang = shutil.which("clang")
    if clang and native_os:
        return "clang", [clang, f"--target={TARGETS[target][0]}"]
    raise LichError(f"no hay un compilador capaz de generar código para {target}",
                     hint="instala Zig (un solo ejecutable que compila para todas las plataformas): "
                          "winget install zig.zig   ·   https://ziglang.org/download/")


def can_build(target):
    """(posible, cómo) para `lich targets`."""
    try:
        kind, cmd = cc_for_target(target)
    except LichError:
        return False, ""
    if not kind:
        return False, ""
    return True, ("con Zig" if kind == "zig" else f"compilador local ({kind})")


def describe_cc():
    kind, cmd = find_cc()
    if not kind:
        return None
    try:
        out = subprocess.run(cmd + ["--version"], capture_output=True, text=True, timeout=20)
        first = (out.stdout or out.stderr).strip().splitlines()[0]
    except Exception:
        first = kind
    return f"{first}  ({cmd[0]}, genera {cc_arch(cmd)})"


def flags_for(kind, opts):
    f = []
    if kind != "tcc":
        f += ["-std=gnu11", "-pipe"]
    if opts.get("release"):
        f += ["-O3"] if kind != "tcc" else []
        if opts.get("lto") and kind in ("gcc", "clang", "zig"):
            f.append("-flto")
        if opts.get("native") and not opts.get("target"):
            f.append("-march=native")
    elif opts.get("debug"):
        f += ["-O0", "-g"]
    else:
        f += ["-O1"] if kind != "tcc" else []
    if opts.get("no_bounds"):
        f.append("-DLICH_NO_BOUNDS")
    if not opts.get("release") and kind != "tcc":
        f.append("-DLICH_TRACE")
    if target_os(opts.get("target")) != "windows" and opts.get("lib"):
        f.append("-fPIC")
    f.append("-w")
    return f


def _hash(*parts):
    h = hashlib.sha1()
    for p in parts:
        h.update(str(p).encode())
    return h.hexdigest()[:16]


def compile_object(kind, cmd, src, flags, include_dirs):
    """Compila (con caché) un .c del runtime a objeto."""
    st = os.stat(src)
    cache = os.path.join(HOME, "cache", "obj")
    os.makedirs(cache, exist_ok=True)
    key = _hash(" ".join(cmd), " ".join(flags), src, st.st_mtime, st.st_size,
                *[os.stat(os.path.join(d, f)).st_mtime for d in include_dirs for f in os.listdir(d)
                  if f.endswith((".h", ".c"))])
    obj = os.path.join(cache, f"{os.path.splitext(os.path.basename(src))[0]}-{key}.o")
    if os.path.isfile(obj):
        return obj
    args = cmd + flags + [f"-I{d}" for d in include_dirs] + ["-c", src, "-o", obj]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        raise LichError(f"falló la compilación de {os.path.basename(src)}:\n{r.stderr.strip()}")
    return obj


def platform_links(links, csources, target):
    """Bibliotecas de enlace según el sistema de destino."""
    tos = target_os(target)
    if tos == "windows":
        return list(links)
    out = [l for l in links if l not in WINDOWS_ONLY_LIBS]
    uses_canvas = any(os.path.basename(s) in ("lich_canvas.c", "lich_audio.c") for s in csources)
    if uses_canvas:
        out = ["raylib"] + out
        if tos == "linux":
            out += ["GL", "X11", "dl", "rt"]
    if tos in ("linux", "macos"):
        out += ["m", "pthread"]
    return list(dict.fromkeys(out))


def build(c_file, out, runtime_dir, csources, links, opts):
    target = opts.get("target")
    kind, cmd = cc_for_target(target, opts.get("cc"))
    if not kind:
        raise LichError("no se encontró un compilador de C",
                         hint="instala GCC (MSYS2/MinGW), Clang o Zig y vuelve a intentarlo. Ejecuta 'lich doctor' para más ayuda.")
    tos = target_os(target)
    if tos == "wasm" and any(os.path.basename(s) in ("lich_canvas.c", "lich_audio.c", "lich_net.c") for s in csources):
        raise LichError("los módulos game, ui, gfx, web y net aún no están disponibles para WebAssembly (WASI)",
                         hint="para juegos en el navegador usa 'use raylib' compilando con Emscripten (docs/17-plataformas.md)")
    flags = flags_for(kind, dict(opts, target=target))
    inc = list(dict.fromkeys([runtime_dir] + [os.path.dirname(s) for s in csources]))
    rt_sources = [os.path.join(runtime_dir, "lich_rt.c"), os.path.join(runtime_dir, "lich_extra.c")]
    user_sources = []
    for s in csources:
        if os.path.normcase(os.path.dirname(s)) == os.path.normcase(runtime_dir):
            rt_sources.append(s)
        else:
            user_sources.append(s)
    if kind == "tcc":
        objs = rt_sources
    else:
        objs = [compile_object(kind, cmd, s, flags, [runtime_dir]) for s in rt_sources]
    args = cmd + flags + [f"-I{d}" for d in inc] + [c_file] + objs + user_sources + ["-o", out]
    args += list(opts.get("cflags", []))
    if opts.get("lib"):
        args.append("-shared")
        if tos == "windows" and kind != "zig":
            args.append("-Wl,--out-implib," + os.path.splitext(out)[0] + ".lib")
    if tos == "windows" and opts.get("gui"):
        args.append("-mwindows")
    if tos == "windows" and opts.get("release") and kind == "gcc" and not opts.get("lib"):
        args.append("-static")
    for lib in platform_links(links, csources, target):
        args.append(f"-l{lib}")
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        msg = (r.stderr or r.stdout).strip()
        lines = msg.splitlines()
        if len(lines) > 40:
            msg = "\n".join(lines[:40]) + "\n..."
        hint = ("si el error apunta a un archivo .lich, revisa esa línea; si no, puede ser un fallo del "
                "compilador de Lich: repórtalo con 'lich build --emit-c'")
        if "raylib" in msg:
            hint = "fuera de Windows, game/ui/gfx usan raylib: instálala (apt install libraylib-dev · brew install raylib)"
        raise LichError("el compilador de C rechazó el código generado:\n" + msg, hint=hint)
    return out
