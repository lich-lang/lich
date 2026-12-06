"""Versiones paralelas y entornos de Lich.

Disposición de una instalación (varias versiones conviven sin chocar):

    %LOCALAPPDATA%\\Programs\\Lich\\
        bin\\lich.exe                 <- lanzador: elige la versión y la ejecuta
        versions\\0.1.0-alpha\\       <- cada versión, completa y separada
        versions\\0.2.0-beta\\

¿Qué versión se usa? (de más a menos prioritaria)
    1. la variable LICH_VERSION (la pone un entorno activado)
    2. el archivo .lich-version más cercano (lich use 0.2  en un proyecto)
    3. la versión global (lich use 0.2 --global  ->  ~/.lich/config.toml)
    4. la más reciente instalada

Entornos:
    * global  ~/.lich/global/packages   paquetes disponibles en todos los proyectos
    * virtual .lich-env/                carpeta del proyecto con sus paquetes y su versión
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HOME = os.path.join(os.path.expanduser("~"), ".lich")
ENV_DIR = ".lich-env"
PIN_FILE = ".lich-version"


# ------------------------------------------------------------------ versiones
def install_root():
    """Carpeta común de la instalación (la que contiene versions/), o None si es una copia suelta."""
    parent = os.path.dirname(ROOT)
    if os.path.basename(parent).lower() == "versions":
        return os.path.dirname(parent)
    return None


def slug_of(text):
    """'0.2.0 Beta.1' -> '0.2.0-beta.1'   ·   '0.2.0 Alpha.0' -> '0.2.0-alpha'"""
    m = re.match(r"^(\d+\.\d+\.\d+)\s+([A-Za-z-]+)\.(\d+)$", text.strip())
    if not m:
        return text.strip().replace(" ", "-").lower()
    return f"{m.group(1)}-{m.group(2).lower()}" + (f".{m.group(3)}" if m.group(3) != "0" else "")


def _vkey(slug):
    nums = [int(x) for x in re.findall(r"\d+", slug)[:4]]
    order = ["canary", "pre-alpha", "alpha", "beta", "rc", "stable", "lts", "eol"]
    ch = next((i for i, c in enumerate(order) if f"-{c}" in slug), 5)
    return nums[:3] + [ch] + nums[3:]


def installed_versions():
    """[(slug, carpeta)] de más nueva a más antigua."""
    root = install_root()
    out = []
    if root:
        vd = os.path.join(root, "versions")
        for d in os.listdir(vd):
            p = os.path.join(vd, d)
            if os.path.isfile(os.path.join(p, "VERSION")):
                out.append((d, p))
    else:
        out.append((slug_of(open(os.path.join(ROOT, "VERSION"), encoding="utf-8").read()), ROOT))
    out.sort(key=lambda x: _vkey(x[0]), reverse=True)
    return out


def current_slug():
    return slug_of(open(os.path.join(ROOT, "VERSION"), encoding="utf-8").read())


def find_upward(name, start=None, want_dir=False):
    d = os.path.abspath(start or os.getcwd())
    while True:
        p = os.path.join(d, name)
        if (os.path.isdir(p) if want_dir else os.path.isfile(p)):
            return p
        nd = os.path.dirname(d)
        if nd == d:
            return None
        d = nd


def read_config():
    cfg = {}
    p = os.path.join(HOME, "config.toml")
    if os.path.isfile(p):
        for line in open(p, encoding="utf-8"):
            m = re.match(r'^\s*([\w.-]+)\s*=\s*"?([^"#]*)"?', line)
            if m:
                cfg[m.group(1)] = m.group(2).strip()
    return cfg


def write_config(key, value):
    os.makedirs(HOME, exist_ok=True)
    p = os.path.join(HOME, "config.toml")
    lines = open(p, encoding="utf-8").read().splitlines() if os.path.isfile(p) else ["# Configuración global de Lich"]
    lines = [l for l in lines if not re.match(rf"^\s*{re.escape(key)}\s*=", l)]
    if value is not None:
        lines.append(f'{key} = "{value}"')
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def selection():
    """(versión pedida, de dónde sale) según las reglas de prioridad."""
    v = os.environ.get("LICH_VERSION")
    if v:
        return v, "variable LICH_VERSION" + (" (entorno activado)" if os.environ.get("LICH_ENV") else "")
    pin = find_upward(PIN_FILE)
    if pin:
        return open(pin, encoding="utf-8").read().strip(), f"archivo {pin}"
    g = read_config().get("default_version")
    if g:
        return g, "versión global (~/.lich/config.toml)"
    return None, "la más reciente instalada"


def match_version(req, versions):
    """'0.2' elige la más nueva que empiece por 0.2; 'beta' la beta más nueva."""
    if not req:
        return versions[0] if versions else None
    req = slug_of(req) if " " in req else req.lower()
    for slug, path in versions:
        if slug == req:
            return slug, path
    for slug, path in versions:
        if slug.startswith(req) or (req.isalpha() and f"-{req}" in slug):
            return slug, path
    return None


# ------------------------------------------------------------------ entornos
def active_env():
    """Entorno virtual activo: LICH_ENV o la carpeta .lich-env más cercana."""
    e = os.environ.get("LICH_ENV")
    if e and os.path.isdir(e):
        return os.path.abspath(e)
    return find_upward(ENV_DIR, want_dir=True)


def global_dir():
    return os.path.join(HOME, "global")


def _pkg_dirs(base):
    out = []
    pk = os.path.join(base, "packages")
    if os.path.isdir(pk):
        out.append(pk)
        for d in sorted(os.listdir(pk)):
            sub = os.path.join(pk, d, "src")
            if os.path.isdir(sub):
                out.append(sub)
    return out


def extra_search_dirs():
    """Carpetas de módulos del entorno virtual activo y del entorno global."""
    dirs = []
    env = active_env()
    if env:
        dirs += _pkg_dirs(env)
    dirs += _pkg_dirs(global_dir())
    return dirs


ACTIVATE_PS1 = r'''# Activa el entorno de Lich en PowerShell:   . .\.lich-env\activate.ps1
$env:LICH_ENV = "{env}"
{ver_line}
if (-not $env:LICH_OLD_PATH) {{ $env:LICH_OLD_PATH = $env:PATH }}
$env:PATH = "{bin};" + $env:LICH_OLD_PATH
function global:lich-deactivate {{
    $env:PATH = $env:LICH_OLD_PATH; Remove-Item Env:LICH_OLD_PATH, Env:LICH_ENV -ErrorAction SilentlyContinue
    Remove-Item Env:LICH_VERSION -ErrorAction SilentlyContinue
    Remove-Item function:prompt -ErrorAction SilentlyContinue; Remove-Item function:lich-deactivate
}}
$global:__lich_prompt = $function:prompt
function global:prompt {{ Write-Host "(lich {name}) " -NoNewline -ForegroundColor Magenta; & $global:__lich_prompt }}
Write-Host "  Entorno de Lich activado ({name}). Para salir: lich-deactivate" -ForegroundColor DarkGray
'''

ACTIVATE_BAT = r'''@echo off
rem Activa el entorno de Lich en cmd:   .lich-env\activate.bat
set "LICH_ENV={env}"
{ver_bat}
if not defined LICH_OLD_PATH set "LICH_OLD_PATH=%PATH%"
set "PATH={bin};%LICH_OLD_PATH%"
set "PROMPT=(lich {name}) $P$G"
echo   Entorno de Lich activado ({name}). Para salir: .lich-env\deactivate.bat
'''

DEACTIVATE_BAT = r'''@echo off
if defined LICH_OLD_PATH set "PATH=%LICH_OLD_PATH%"
set LICH_OLD_PATH=
set LICH_ENV=
set LICH_VERSION=
set "PROMPT=$P$G"
'''

ACTIVATE_SH = r'''# Activa el entorno de Lich en bash/zsh:   source .lich-env/activate
export LICH_ENV="{env}"
{ver_sh}
[ -z "$LICH_OLD_PATH" ] && export LICH_OLD_PATH="$PATH"
export PATH="{bin}:$LICH_OLD_PATH"
lich_deactivate() {{ export PATH="$LICH_OLD_PATH"; unset LICH_OLD_PATH LICH_ENV LICH_VERSION; PS1="${{PS1#(lich {name}) }}"; }}
PS1="(lich {name}) $PS1"
echo "  Entorno de Lich activado ({name}). Para salir: lich_deactivate"
'''


def launcher_bin():
    root = install_root()
    return os.path.join(root or ROOT, "bin")


def create_env(where, version=None):
    path = os.path.abspath(where)
    name = os.path.basename(os.path.dirname(path)) or "env"
    os.makedirs(os.path.join(path, "packages"), exist_ok=True)
    os.makedirs(os.path.join(path, "bin"), exist_ok=True)
    info = {"version": version or current_slug(), "creado_con": current_slug(),
            "lich": launcher_bin()}
    with open(os.path.join(path, "env.json"), "w", encoding="utf-8") as f:
        json.dump(info, f, indent=2, ensure_ascii=False)
    with open(os.path.join(path, ".gitignore"), "w", encoding="utf-8") as f:
        f.write("*\n")
    fmt = dict(env=path, bin=launcher_bin(), name=name,
               ver_line=f'$env:LICH_VERSION = "{version}"' if version else "",
               ver_bat=f'set "LICH_VERSION={version}"' if version else "",
               ver_sh=f'export LICH_VERSION="{version}"' if version else "")
    for fname, tpl in (("activate.ps1", ACTIVATE_PS1), ("activate.bat", ACTIVATE_BAT),
                       ("deactivate.bat", DEACTIVATE_BAT), ("activate", ACTIVATE_SH)):
        with open(os.path.join(path, fname), "w", encoding="utf-8", newline="\n" if fname == "activate" else "\r\n") as f:
            f.write(tpl.format(**fmt))
    if version:
        with open(os.path.join(os.path.dirname(path), PIN_FILE), "w", encoding="utf-8") as f:
            f.write(version + "\n")
    return path


def describe():
    """Datos para `lich env info --json` (lo usa la extensión de VS Code)."""
    req, src = selection()
    env = active_env()
    return {
        "version": current_slug(),
        "root": ROOT,
        "launcher": os.environ.get("LICH_LAUNCHER") or os.path.join(launcher_bin(), "lich.exe" if os.name == "nt" else "lich"),
        "python": sys.executable,
        "requested": req,
        "source": src,
        "env": env,
        "global": global_dir(),
        "search": extra_search_dirs(),
        "installed": [s for s, _ in installed_versions()],
    }
