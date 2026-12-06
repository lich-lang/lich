"""Proyectos Lich: lich.toml, plantillas y paquetes."""
import os
import subprocess

try:
    import tomllib
except ImportError:  # Python < 3.11
    tomllib = None

from .errors import LichError

TEMPLATES = ["app", "game", "web", "desktop", "engine", "lib"]


class Project:
    def __init__(self, root, data):
        self.root = root
        pkg = data.get("package", {})
        self.name = pkg.get("name", os.path.basename(root))
        self.version = pkg.get("version", "0.1.0")
        self.entry = os.path.join(root, pkg.get("entry", "src/main.lich"))
        self.description = pkg.get("description", "")
        self.authors = list(pkg.get("authors", []))
        self.license = pkg.get("license", "")
        self.min_lich = pkg.get("lich", "")
        build = data.get("build", {})
        self.gui = bool(build.get("gui", False))
        self.links = list(build.get("links", []))
        self.memory = build.get("memory", "manual")      # "manual" o "auto"
        self.deps = data.get("dependencies", {})
        self.scripts = data.get("scripts", {})
        self.profiles = data.get("profile", {})         # [profile.release] / [profile.debug]
        self.assets = list(build.get("assets", []))     # carpetas que 'lich dist' copia junto al ejecutable

    def profile_opts(self, release):
        """Opciones de compilación de [profile.release] o [profile.debug]."""
        p = self.profiles.get("release" if release else "debug", {})
        o = {}
        if "lto" in p:
            o["lto"] = bool(p["lto"])
        if "bounds" in p and not p["bounds"]:
            o["no_bounds"] = True
        if p.get("native"):
            o["native"] = True
        if "target" in p:
            o["target"] = p["target"]
        if "cflags" in p:
            o["cflags"] = list(p["cflags"])
        return o

    def search_dirs(self):
        dirs = [os.path.dirname(self.entry), self.root]
        pk = os.path.join(self.root, "packages")
        if os.path.isdir(pk):
            dirs.append(pk)
            for d in os.listdir(pk):
                sub = os.path.join(pk, d, "src")
                if os.path.isdir(sub):
                    dirs.append(sub)
        return dirs


def load_toml(path):
    with open(path, "rb") as f:
        raw = f.read()
    if tomllib:
        return tomllib.loads(raw.decode("utf-8"))
    # lector mínimo de respaldo
    data, sec = {}, None
    for line in raw.decode("utf-8").splitlines():
        line = line.split("#")[0].strip()
        if not line:
            continue
        if line.startswith("["):
            sec = data.setdefault(line.strip("[]"), {})
        elif "=" in line and sec is not None:
            k, v = line.split("=", 1)
            v = v.strip().strip('"')
            sec[k.strip()] = {"true": True, "false": False}.get(v, v)
    return data


def find_project(start):
    d = os.path.abspath(start)
    while True:
        p = os.path.join(d, "lich.toml")
        if os.path.isfile(p):
            try:
                return Project(d, load_toml(p))
            except Exception as e:
                raise LichError(f"lich.toml inválido: {e}", p, 1, 1)
        parent = os.path.dirname(d)
        if parent == d:
            return None
        d = parent


TOML = """# Proyecto Lich — https://lich-lang.dev (documentación incluida: lich docs)
[package]
name = "{name}"
version = "0.1.0"
entry = "src/main.lich"

description = ""
authors = []
license = "MIT"
lich = ">=0.1"          # versión mínima de Lich

[build]
gui = {gui}             # true = ventana sin consola (Windows)
links = []              # bibliotecas de C extra, p. ej. ["sqlite3"]
assets = []             # carpetas que 'lich dist' incluye, p. ej. ["assets"]

# Perfiles: control fino de la optimización (todo es opcional)
[profile.debug]
bounds = true           # comprobar índices

[profile.release]
lto = true              # optimización entre módulos
bounds = true           # false = sin comprobación de índices (más rápido)
native = false          # true = optimizar para este procesador
# target = "linux-x64"  # compilar para otra plataforma (ver: lich targets)

# Tareas propias:  lich task <nombre>
[scripts]
# limpiar = "lich clean"
# publicar = "lich dist && echo listo"

[dependencies]
# nombre = "https://github.com/usuario/paquete.git"
# nombre = {{ git = "https://github.com/usuario/paquete.git", tag = "v1.0" }}
"""

APP = '''# {name} — aplicación de consola
use os

struct Tarea
    titulo: str
    hecha: bool = false

fn main()
    print("¡Hola desde {name}! 👋")
    var tareas: [Tarea] = []
    tareas.push(Tarea("Aprender Lich"))
    tareas.push(Tarea("Crear algo increíble", hecha: true))
    for i, t in tareas
        let marca = "✔" if t.hecha else " "
        print("[{{marca}}] {{i + 1}}. {{t.titulo}}")
    print("Plataforma: {{os.platform()}}")

test "las tareas empiezan sin hacer"
    let t = Tarea("x")
    assert(not t.hecha)
'''

GAME = '''# {name} — juego 2D con el framework `game`
use game
use math

struct Jugador
    x: f32 = 400
    y: f32 = 300
    vel: f32 = 260

fn main()
    game.open(800, 600, "{name}")
    var p = Jugador()
    var puntos = 0
    while game.running()
        let dt = game.dt()
        if game.key_down(game.KEY_LEFT) or game.key_down(game.KEY_A) => p.x -= p.vel * dt
        if game.key_down(game.KEY_RIGHT) or game.key_down(game.KEY_D) => p.x += p.vel * dt
        if game.key_down(game.KEY_UP) or game.key_down(game.KEY_W) => p.y -= p.vel * dt
        if game.key_down(game.KEY_DOWN) or game.key_down(game.KEY_S) => p.y += p.vel * dt
        if game.key_pressed(game.KEY_SPACE) => puntos += 1

        game.clear(game.rgb(18, 18, 32))
        game.circle(p.x, p.y, 24, game.rgb(255, 120, 200))
        game.text("Puntos: {{puntos}}  (ESPACIO suma)", 16, 16, 22, game.WHITE)
        game.text("FPS {{game.fps()}}", 16, 570, 16, game.GRAY)
        game.present()
    game.close()
'''

WEB = '''# {name} — servidor web con el framework `web`
use web

fn inicio(req: web.Request) -> web.Response
    return web.html("<h1>¡Hola desde {name}!</h1><p>Servido por Lich ⚡</p><a href='/api/saludo?nombre=Ana'>API</a>")

fn saludo(req: web.Request) -> web.Response
    let nombre = req.query_or("nombre", "mundo")
    var j = web.Json()
    j.obj_begin()
    j.key("saludo")
    j.str("Hola, {{nombre}}")
    j.key("ruta")
    j.str(req.path)
    j.obj_end()
    return web.json(j.done())

fn usuario(req: web.Request) -> web.Response
    return web.text("Usuario #{{req.param("id")}}")

fn main()
    var app = web.App()
    app.get("/", inicio)
    app.get("/api/saludo", saludo)
    app.get("/usuarios/:id", usuario)
    app.listen(8080)
'''

DESKTOP = '''# {name} — aplicación de escritorio con `ui`
use game
use ui

fn main()
    game.open(520, 380, "{name}")
    var contador = 0
    var volumen: f32 = 0.5
    var oscuro = true
    var nombre = "Lich"
    while game.running()
        ui.begin(oscuro)
        ui.title("{name}")
        ui.label("Hola, {{nombre}}. Has pulsado {{contador}} veces.")
        if ui.button("Pulsar")
            contador += 1
        volumen = ui.slider("Volumen", volumen, 0, 1)
        oscuro = ui.checkbox("Tema oscuro", oscuro)
        nombre = ui.textbox("Nombre", nombre)
        ui.end()
        game.present()
    game.close()
'''

ENGINE = '''# {name} — base de motor 3D (OpenGL) con `gfx` y `math`
use game
use gfx
use math

fn main()
    game.open(960, 600, "{name}")
    gfx.init3d()
    var angulo: f32 = 0
    while game.running()
        angulo += 60 * game.dt()
        gfx.begin3d(game.rgb(12, 14, 24), 60, game.width() as f32 / game.height() as f32)
        gfx.camera(math.v3(0, 1.5, 5), math.v3(0, 0, 0))
        gfx.grid(10, 1)
        gfx.cube(math.v3(0, 0.5, 0), 1, angulo, game.rgb(90, 170, 255))
        gfx.cube(math.v3(2, 0.5, -1), 0.6, -angulo * 2, game.rgb(255, 140, 90))
        gfx.end3d()
        game.text("Motor {name} — {{game.fps()}} FPS", 12, 12, 18, game.WHITE)
        game.present()
    game.close()
'''

LIB = '''# {name} — biblioteca reutilizable
# Otros proyectos la usan con:  use {name}

fn saludar(nombre: str) -> str
    return "Hola, {{nombre}}"

test "saludar"
    assert(saludar("Ana") == "Hola, Ana")
'''

LIB_MAIN = '''use {name}

fn main()
    print({name}.saludar("mundo"))
'''

GITIGNORE = "build/\npackages/\n*.exe\n"


def create(name, template):
    root = os.path.abspath(name)
    if os.path.exists(root) and os.listdir(root):
        raise LichError(f"la carpeta '{name}' ya existe y no está vacía")
    os.makedirs(os.path.join(root, "src"), exist_ok=True)
    pname = os.path.basename(root)
    ident = "".join(ch if ch.isalnum() else "_" for ch in pname)
    gui = "true" if template in ("game", "desktop", "engine") else "false"
    with open(os.path.join(root, "lich.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write(TOML.format(name=pname, gui="false"))
    body = {"app": APP, "game": GAME, "web": WEB, "desktop": DESKTOP, "engine": ENGINE}.get(template)
    with open(os.path.join(root, "src", "main.lich"), "w", encoding="utf-8", newline="\n") as f:
        if template == "lib":
            f.write(LIB_MAIN.format(name=ident))
        else:
            f.write(body.format(name=pname))
    if template == "lib":
        with open(os.path.join(root, "src", ident + ".lich"), "w", encoding="utf-8", newline="\n") as f:
            f.write(LIB.format(name=ident))
    with open(os.path.join(root, ".gitignore"), "w", newline="\n") as f:
        f.write(GITIGNORE)
    with open(os.path.join(root, "README.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write(f"# {pname}\n\nProyecto Lich (plantilla `{template}`).\n\n```\nlich run            # compilar y ejecutar\n"
                f"lich build --release{' --gui' if gui == 'true' else ''}\nlich test\n```\n")
    return root


def _dep_spec(spec):
    """'url' o {git = 'url', tag = 'v1'} -> (url, tag)"""
    if isinstance(spec, dict):
        return spec.get("git", ""), spec.get("tag") or spec.get("branch")
    return str(spec), None


def read_lock(proj):
    path = os.path.join(proj.root, "lich.lock")
    out = {}
    if os.path.isfile(path):
        for line in open(path, encoding="utf-8"):
            parts = line.split()
            if len(parts) == 3 and not line.startswith("#"):
                out[parts[0]] = (parts[1], parts[2])
    return out


def write_lock(proj, entries):
    path = os.path.join(proj.root, "lich.lock")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# lich.lock — versiones exactas de los paquetes (generado; súbelo a git)\n")
        for name in sorted(entries):
            url, commit = entries[name]
            f.write(f"{name} {url} {commit}\n")


def _git_head(dest):
    r = subprocess.run(["git", "-C", dest, "rev-parse", "HEAD"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else "?"


def add_dependency(proj, name, url, tag=None, locked_commit=None):
    pk = os.path.join(proj.root, "packages")
    os.makedirs(pk, exist_ok=True)
    dest = os.path.join(pk, name)
    if not os.path.isdir(dest):
        cmd = ["git", "clone", url, dest] if locked_commit else ["git", "clone", "--depth", "1"] + \
            (["--branch", tag] if tag else []) + [url, dest]
        r = subprocess.run(cmd)
        if r.returncode != 0:
            raise LichError(f"no se pudo descargar {url}")
        if locked_commit and locked_commit != "?":
            subprocess.run(["git", "-C", dest, "checkout", "-q", locked_commit])
    lock = read_lock(proj)
    lock[name] = (url, _git_head(dest))
    write_lock(proj, lock)
    toml = os.path.join(proj.root, "lich.toml")
    with open(toml, encoding="utf-8") as f:
        text = f.read()
    if f'\n{name} = ' not in text:
        if "[dependencies]" not in text:
            text += "\n[dependencies]\n"
        text = text.rstrip("\n") + f'\n{name} = "{url}"\n'
        with open(toml, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)


def install_all(proj):
    lock = read_lock(proj)
    n = 0
    for name, spec in proj.deps.items():
        url, tag = _dep_spec(spec)
        add_dependency(proj, name, url, tag, lock.get(name, (None, None))[1])
        n += 1
    return n


def bump_version(proj, kind):
    """Sube la versión del proyecto en lich.toml (patch, minor, major o X.Y.Z)."""
    import re
    cur = proj.version
    if re.fullmatch(r"\d+\.\d+\.\d+", kind):
        new = kind
    else:
        ma, mi, pa = (int(x) for x in re.findall(r"\d+", cur)[:3] + ["0"] * (3 - len(re.findall(r"\d+", cur)[:3])))
        new = {"major": f"{ma + 1}.0.0", "minor": f"{ma}.{mi + 1}.0", "patch": f"{ma}.{mi}.{pa + 1}"}.get(kind)
        if new is None:
            raise LichError(f"tipo de versión desconocido '{kind}'", hint="usa patch, minor, major o X.Y.Z")
    path = os.path.join(proj.root, "lich.toml")
    text = open(path, encoding="utf-8").read()
    text = re.sub(r'(?m)^version\s*=\s*"[^"]*"', f'version = "{new}"', text, count=1)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return cur, new
