"""Interfaz de línea de comandos: `lich <comando>`."""
import argparse
import hashlib
import os
import subprocess
import sys
import time

from . import errors
from .errors import LichError, MultiError, c
from . import toolchain
from . import project

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STD = os.path.join(ROOT, "std")
RUNTIME = os.path.join(ROOT, "runtime")
SHOW_WARNINGS = True


def version():
    from .version import read
    return str(read(ROOT))


def version_obj():
    from .version import read
    return read(ROOT)


def say(sym, color, msg):
    print(f"  {c(color, sym)} {msg}", flush=True)


def banner():
    v = version_obj()
    from .version import INFO
    col = INFO[v.channel][1]
    ring = "38;2;200;203;212" if errors.color_enabled() else "37"
    vio = "38;2;139;108;255" if errors.color_enabled() else "35"
    print()
    print("   " + c(vio, "▀▄   ▄▀") + "    " + c("1", "Lich ") + c("1", v.number) + " " + c("1;" + col, f"{v.channel}.{v.build}"))
    print("   " + c(ring, "█") + c(vio, " ▀▄▀ ") + c(ring, "█") + "    " + c("2", "hermoso como Python, rápido como C"))
    print("   " + c(ring, "▀▄▄▄▄▄▀"))
    print()


# ------------------------------------------------------------------ objetivo
def resolve_target(target):
    """Devuelve (archivo_entrada, proyecto|None)."""
    if target and target.endswith(".lich"):
        if not os.path.isfile(target):
            raise LichError(f"no existe el archivo '{target}'")
        return os.path.abspath(target), project.find_project(os.path.dirname(os.path.abspath(target)))
    start = target or os.getcwd()
    proj = project.find_project(start)
    if proj is None and os.path.isdir(start):
        for cand in ("main.lich", os.path.join("src", "main.lich")):
            if os.path.isfile(os.path.join(start, cand)):
                return os.path.abspath(os.path.join(start, cand)), None
    if proj is None:
        raise LichError("no hay nada que compilar aquí",
                        hint="indica un archivo (lich run hola.lich) o crea un proyecto con 'lich new mi_app'")
    return proj.entry, proj


def compile_c(entry, proj, test_mode=False, emit_c=None, mode=None):
    from .codegen import compile_file
    from . import envs
    search = []
    if proj:
        search += proj.search_dirs()
    search += envs.extra_search_dirs()
    code, comp = compile_file(entry, STD, search, test_mode, mode,
                              auto_memory=bool(proj and proj.memory == "auto"))
    if SHOW_WARNINGS:
        for w in comp.warnings:
            print(w.render(), file=sys.stderr)
    if emit_c:
        with open(emit_c, "w", encoding="utf-8") as f:
            f.write(code)
    return code, comp


def build_exe(entry, proj, opts, out=None, test_mode=False, quiet=False, mode=None):
    t0 = time.time()
    stem = os.path.splitext(os.path.basename(entry))[0]
    if proj and not test_mode:
        stem = proj.name
    if proj:
        for k, v in proj.profile_opts(bool(opts.get("release"))).items():
            opts.setdefault(k, v)
        check_min_version(proj)
    code, comp = compile_c(entry, proj, test_mode, opts.get("emit_c"), mode)
    if mode == "lib":
        opts["lib"] = True
        build_exe.last_comp = comp
    if proj and proj.links:
        comp.links += [l for l in proj.links if l not in comp.links]
    if proj and proj.gui and "gui" not in opts:
        opts["gui"] = True
    deps = [os.path.join(RUNTIME, f) for f in os.listdir(RUNTIME)] + list(comp.csources)
    stamp_src = "".join(f"{d}:{os.path.getmtime(d)}" for d in sorted(deps) if os.path.isfile(d))
    key = hashlib.sha1((code + repr(sorted((k, str(v)) for k, v in opts.items())) + version() + stamp_src)
                       .encode()).hexdigest()[:16]
    cache = os.path.join(toolchain.HOME, "cache", "build", key)
    os.makedirs(cache, exist_ok=True)
    c_path = os.path.join(cache, stem + ".c")
    if out is None:
        if proj:
            bdir = os.path.join(proj.root, "build", "release" if opts.get("release") else "debug")
        else:
            bdir = cache
        os.makedirs(bdir, exist_ok=True)
        suffix = "_tests" if test_mode else ("_bench" if mode == "bench" else "")
        ext = toolchain.LIB_EXT if mode == "lib" else toolchain.exe_ext(opts.get("target"))
        if opts.get("target"):
            bdir = os.path.join(bdir, opts["target"])
            os.makedirs(bdir, exist_ok=True)
        out = os.path.join(bdir, stem + suffix + ext)
    stamp = os.path.join(cache, "stamp")
    if os.path.isfile(out) and os.path.isfile(stamp) and \
            open(stamp, encoding="utf-8").read() == f"{out}|{os.path.getmtime(out)}":
        if not quiet:
            say("✓", "1;32", f"sin cambios {c('2', '(' + os.path.relpath(out) + ')')}")
        return out
    with open(c_path, "w", encoding="utf-8") as f:
        f.write(code)
    toolchain.build(c_path, out, RUNTIME, comp.csources, comp.links, opts)
    with open(stamp, "w", encoding="utf-8") as f:
        f.write(f"{out}|{os.path.getmtime(out)}")
    if not quiet:
        mode = "release" if opts.get("release") else "debug"
        say("✓", "1;32", f"compilado {c('1', os.path.basename(out))} {c('2', f'[{mode}] en {time.time() - t0:.2f}s')}")
    return out


def check_min_version(proj):
    """Respeta `lich = ">=X.Y"` de lich.toml."""
    import re
    req = (proj.min_lich or "").strip()
    m = re.match(r"^>=\s*(\d+)(?:\.(\d+))?(?:\.(\d+))?", req)
    if not m:
        return
    need = tuple(int(x or 0) for x in m.groups())
    v = version_obj()
    if (v.major, v.minor, v.patch) < need:
        raise LichError(f"este proyecto necesita Lich {req.lstrip('>= ')} o superior (tienes {v})",
                         hint="actualiza con 'lich upgrade' o descarga el instalador nuevo")


def opts_from(args):
    o = {}
    if getattr(args, "release", False):
        o["release"] = True
    if getattr(args, "debug", False):
        o["debug"] = True
    if getattr(args, "no_bounds", False):
        o["no_bounds"] = True
    if getattr(args, "native", False):
        o["native"] = True
    if getattr(args, "gui", False):
        o["gui"] = True
    if getattr(args, "cc", None):
        o["cc"] = args.cc
    if getattr(args, "emit_c", None):
        o["emit_c"] = args.emit_c
    if getattr(args, "target", None) and getattr(args, "target_platform", None):
        o["target"] = args.target_platform
    if getattr(args, "target_platform", None):
        o["target"] = args.target_platform
    if getattr(args, "lto", False):
        o["lto"] = True
    cfg = toolchain.load_config()
    if "target" not in o and cfg.get("target") and cfg["target"] != toolchain.host_target():
        o["target"] = cfg["target"]
    if o.get("release") and cfg.get("release_lto", "").lower() in ("on", "true", "1"):
        o.setdefault("lto", True)
    return o


# ------------------------------------------------------------------ comandos: proyecto
def cmd_run(args):
    entry, proj = resolve_target(args.target)
    exe = build_exe(entry, proj, opts_from(args), quiet=args.quiet)
    if not args.quiet:
        print(c("2", "  " + "─" * 41), flush=True)
    t0 = time.time()
    r = subprocess.run([exe] + args.prog_args)
    if args.time:
        print(c("2", f"\n  ⏱  {time.time() - t0:.3f} s  (código de salida {r.returncode})"), file=sys.stderr)
    elif r.returncode not in (0, 101, 102, 103) and not args.quiet:
        print(c("2", f"\n  (el programa terminó con el código {r.returncode})"), file=sys.stderr)
    return r.returncode


def cmd_bench(args):
    entry, proj = resolve_target(args.target)
    o = opts_from(args)
    o.setdefault("release", True)
    exe = build_exe(entry, proj, o, quiet=True, mode="bench")
    print(c("1", "  Midiendo rendimiento") + c("2", "  (modo release, ~0.5 s por bloque)"), flush=True)
    return subprocess.run([exe]).returncode


def cmd_build(args):
    entry, proj = resolve_target(args.target)
    out = args.output
    if getattr(args, "lib", False):
        from .codegen import export_header
        name = proj.name if proj else os.path.splitext(os.path.basename(entry))[0]
        if out is None:
            out = os.path.join(os.path.dirname(entry), name + toolchain.LIB_EXT)
        lib = build_exe(entry, proj, opts_from(args), out=out, mode="lib")
        comp = build_exe.last_comp
        if not comp.exports:
            say("!", "1;33", "ninguna función tiene @export: la biblioteca no expone nada")
        hdr = os.path.splitext(lib)[0] + ".h"
        with open(hdr, "w", encoding="utf-8", newline="\n") as f:
            f.write(export_header(comp, name))
        say("→", "1;36", f"{os.path.abspath(lib)}  +  {os.path.basename(hdr)} {c('2', f'({len(comp.exports)} funciones exportadas)')}")
        from .bindings import write_bindings
        for p in write_bindings(comp, name, os.path.basename(lib), os.path.dirname(os.path.abspath(lib))):
            say("→", "1;36", f"{os.path.basename(p)} {c('2', '(envoltorio listo para usar)')}")
        return 0
    o = opts_from(args)
    if out is None and not proj:
        suffix = f"-{o['target']}" if o.get("target") else ""
        out = os.path.splitext(entry)[0] + suffix + toolchain.exe_ext(o.get("target"))
    exe = build_exe(entry, proj, o, out=out)
    size = os.path.getsize(exe)
    say("→", "1;36", f"{os.path.abspath(exe)} {c('2', f'({size / 1024:.0f} KB)')}")
    return 0


def cmd_check(args):
    if getattr(args, "json", False):
        return check_json(args.target)
    entry, proj = resolve_target(args.target)
    t0 = time.time()
    _, comp = compile_c(entry, proj, emit_c=args.emit_c)
    nw = len(comp.warnings)
    extra = c("33", f", {nw} aviso{'s' if nw != 1 else ''}") if nw else ""
    say("✓", "1;32", f"sin errores{extra} {c('2', f'({len(comp.modules)} módulos, {time.time() - t0:.2f}s)')}")
    return 0


def check_json(target):
    """Diagnósticos en JSON para los editores (VS Code, Scrakk y otros)."""
    from .ide import dump
    from .explain import CATALOG
    global SHOW_WARNINGS
    SHOW_WARNINGS = False
    out = []

    def item(e, sev):
        return {"file": e.file, "line": e.line or 1, "col": e.col or 1, "message": e.msg, "hint": e.hint,
                "code": getattr(e, "code", None), "title": CATALOG.get(getattr(e, "code", None) or "", ("",))[0],
                "severity": sev}
    try:
        entry, proj = resolve_target(target)
        _, comp = compile_c(entry, proj)
        out += [item(w, "warning") for w in comp.warnings]
    except MultiError as m:
        out += [item(e, "error") for e in m.errors]
    except LichError as e:
        out.append(item(e, "error"))
    print(dump(out))
    return 0


def cmd_ide(args):
    from . import ide
    if args.what == "symbols":
        if not args.file:
            raise LichError("indica el archivo: lich ide symbols archivo.lich")
        print(ide.dump(ide.symbols_of_file(args.file)))
    elif args.what == "std":
        print(ide.dump({"modules": ide.std_symbols(STD), "keywords": ide.KEYWORDS, "builtins": ide.BUILTINS}))
    elif args.what == "env":
        from . import envs
        print(ide.dump(envs.describe()))
    return 0


# ------------------------------------------------------------------ comandos: versiones y entornos
def cmd_versions(args):
    from . import envs
    vs = envs.installed_versions()
    req, src = envs.selection()
    active = envs.current_slug()
    if getattr(args, "json", False):
        from .ide import dump
        print(dump({"installed": [s for s, _ in vs], "active": active, "requested": req, "source": src}))
        return 0
    print(c("1", "\n  Versiones de Lich instaladas\n"))
    g = envs.read_config().get("default_version")
    for slug, path in vs:
        mark = c("1;32", "●") if slug == active else c("2", "○")
        tags = []
        if slug == active:
            tags.append(c("1;32", "en uso"))
        if g and envs.match_version(g, vs) and envs.match_version(g, vs)[0] == slug:
            tags.append(c("36", "global"))
        print(f"   {mark} {c('1', slug.ljust(22))} {' · '.join(tags)}  {c('2', path)}")
    print(c("2", f"\n  En uso por: {src}"))
    if envs.install_root() is None:
        print(c("2", "  (copia suelta de Lich: para tener varias versiones usa el instalador)"))
    print(c("2", "  Cambiar:  lich use <versión>  (este proyecto)  ·  lich use <versión> --global\n"))
    return 0


def cmd_use(args):
    from . import envs
    vs = envs.installed_versions()
    m = envs.match_version(args.version, vs)
    if m is None:
        raise LichError(f"Lich {args.version} no está instalado",
                         hint="versiones instaladas: " + ", ".join(s for s, _ in vs) +
                              "\ninstala otra con su instalador: las versiones conviven sin chocar")
    if args.global_:
        envs.write_config("default_version", m[0])
        say("✓", "1;32", f"versión global: {c('1', m[0])}")
    else:
        with open(os.path.join(os.getcwd(), envs.PIN_FILE), "w", encoding="utf-8") as f:
            f.write(m[0] + "\n")
        say("✓", "1;32", f"esta carpeta usará Lich {c('1', m[0])} {c('2', '(archivo ' + envs.PIN_FILE + ')')}")
    return 0


def cmd_env(args):
    from . import envs
    action = args.action or "info"
    if action == "create":
        where = os.path.join(args.path or os.getcwd(), envs.ENV_DIR) if not (args.path or "").endswith(envs.ENV_DIR) \
            else args.path
        p = envs.create_env(where, args.version)
        say("✓", "1;32", f"entorno virtual creado en {c('1', os.path.relpath(p))}")
        print(c("2", "    sus paquetes van a .lich-env/packages y sólo los ve este proyecto"))
        print("\n    Actívalo:")
        print(f"      PowerShell   {c('1;36', '. .\\.lich-env\\activate.ps1')}")
        print(f"      cmd          {c('1;36', '.lich-env\\activate.bat')}")
        print(f"      bash/zsh     {c('1;36', 'source .lich-env/activate')}")
        print(c("2", "\n    VS Code lo detecta solo al abrir la carpeta.\n"))
        return 0
    if action == "remove":
        import shutil
        env = envs.active_env()
        if not env:
            raise LichError("no hay ningún entorno virtual aquí")
        shutil.rmtree(env)
        say("✓", "1;32", f"entorno {env} eliminado")
        return 0
    if action == "global":
        g = envs.global_dir()
        os.makedirs(os.path.join(g, "packages"), exist_ok=True)
        say("→", "1;36", f"entorno global: {g}")
        return 0
    d = envs.describe()
    if getattr(args, "json", False):
        from .ide import dump
        print(dump(d))
        return 0
    print(c("1", "\n  Entorno de Lich\n"))
    rows = [("versión en uso", d["version"]), ("elegida por", d["source"]),
            ("carpeta", d["root"]), ("lanzador", d["launcher"]),
            ("entorno virtual", d["env"] or c("2", "ninguno (crea uno: lich env create)")),
            ("entorno global", d["global"]), ("Python", d["python"])]
    for k, v in rows:
        print(f"   {c('36', k.ljust(16))} {v}")
    if d["search"]:
        print(f"   {c('36', 'paquetes extra'.ljust(16))} " + f"\n   {' ' * 16} ".join(d["search"]))
    print()
    return 0


def cmd_which(args):
    from . import envs
    print(envs.describe()["launcher"])
    return 0


def cmd_test(args):
    entry, proj = resolve_target(args.target)
    exe = build_exe(entry, proj, opts_from(args), test_mode=True, quiet=True)
    env = dict(os.environ)
    if getattr(args, "filter", None):
        env["LICH_TEST_FILTER"] = args.filter
    print(c("1", "  Ejecutando pruebas\n"), flush=True)
    return subprocess.run([exe], env=env).returncode


def cmd_new(args):
    path = project.create(args.name, args.template)
    say("✓", "1;32", f"proyecto '{args.template}' creado en {c('1', path)}")
    print(f"\n    cd {args.name}\n    lich run\n")
    return 0


def cmd_init(args):
    root = os.getcwd()
    if os.path.isfile(os.path.join(root, "lich.toml")):
        raise LichError("esta carpeta ya es un proyecto Lich (tiene lich.toml)")
    name = os.path.basename(root)
    os.makedirs(os.path.join(root, "src"), exist_ok=True)
    with open(os.path.join(root, "lich.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write(project.TOML.format(name=name, gui="false"))
    main = os.path.join(root, "src", "main.lich")
    if not os.path.exists(main):
        with open(main, "w", encoding="utf-8", newline="\n") as f:
            f.write(f'fn main()\n    print("¡Hola desde {name}!")\n')
    say("✓", "1;32", f"proyecto inicializado en {c('1', root)}  →  lich run")
    return 0


def cmd_watch(args):
    from .tooling import watch
    entry, proj = resolve_target(args.target)
    roots = [proj.root] if proj else [os.path.dirname(entry)]

    def build_and_run():
        try:
            exe = build_exe(entry, proj, opts_from(args))
        except (LichError, MultiError) as e:
            print(e.render(), file=sys.stderr)
            return None
        return subprocess.Popen([exe] + args.prog_args)

    return watch(build_and_run, roots)


def cmd_fmt(args):
    from .formatter import format_source
    files = []
    for t in args.files or ["."]:
        if os.path.isdir(t):
            for dp, dn, fn in os.walk(t):
                dn[:] = [d for d in dn if d not in ("build", "packages", ".git")]
                files += [os.path.join(dp, f) for f in fn if f.endswith(".lich")]
        else:
            files.append(t)
    changed = 0
    for f in files:
        with open(f, encoding="utf-8") as fh:
            src = fh.read()
        new = format_source(src)
        if new != src:
            changed += 1
            if args.check:
                say("✗", "1;31", f"sin formato: {f}")
            else:
                with open(f, "w", encoding="utf-8", newline="\n") as fh:
                    fh.write(new)
                say("✓", "1;32", f"formateado {f}")
    if not changed:
        say("✓", "1;32", f"{len(files)} archivo(s) ya tenían buen formato")
    return 1 if (args.check and changed) else 0


def cmd_clean(args):
    import shutil
    cache = os.path.join(toolchain.HOME, "cache")
    if os.path.isdir(cache):
        shutil.rmtree(cache, ignore_errors=True)
    proj = project.find_project(os.getcwd())
    if proj and os.path.isdir(os.path.join(proj.root, "build")):
        shutil.rmtree(os.path.join(proj.root, "build"), ignore_errors=True)
    say("✓", "1;32", "caché y carpeta build eliminadas")
    return 0


# ------------------------------------------------------------------ comandos: aprender
def _run_capture(path, env=None, src=None):
    """Compila y ejecuta capturando la salida: (ok, stdout, stderr)."""
    try:
        if src is not None:
            d = os.path.join(toolchain.HOME, "repl")
            os.makedirs(d, exist_ok=True)
            path = os.path.join(d, "repl.lich")
            with open(path, "w", encoding="utf-8") as f:
                f.write(src)
        old_color = errors.color_enabled()
        exe = build_exe(path, project.find_project(os.path.dirname(path)) if src is None else None,
                        {"debug": True} if src is not None else {}, quiet=True,
                        out=os.path.join(toolchain.HOME, "repl", "repl" + toolchain.EXE) if src is not None else None)
    except (LichError, MultiError) as e:
        return False, "", e.render()
    full_env = dict(os.environ, **(env or {}))
    r = subprocess.run([exe], capture_output=True, text=True, encoding="utf-8", errors="replace", env=full_env)
    return r.returncode == 0, r.stdout, r.stderr


def cmd_repl(args):
    global SHOW_WARNINGS
    SHOW_WARNINGS = False
    from .tooling import repl
    return repl(lambda src: _run_capture(None, src=src), version())


def cmd_explain(args):
    from .explain import explain, index
    if not args.code:
        print(index(c))
        return 0
    text = explain(args.code, c)
    if text is None:
        raise LichError(f"código desconocido '{args.code}'", hint="ejecuta 'lich explain' para ver la lista")
    print(text)
    return 0


def _module_path(name):
    if name.endswith(".lich") and os.path.isfile(name):
        return name
    for base in [os.getcwd(), os.path.join(os.getcwd(), "src"), STD]:
        p = os.path.join(base, name.replace(".", os.sep) + ".lich")
        if os.path.isfile(p):
            return p
    raise LichError(f"no se encontró el módulo '{name}'", hint="ejecuta 'lich std' para ver los módulos disponibles")


def cmd_doc(args):
    from .tooling import module_doc, std_index
    if not args.module:
        print(std_index(STD))
        return 0
    path = _module_path(args.module)
    if args.output:
        with open(args.output, "w", encoding="utf-8", newline="\n") as f:
            f.write(module_doc(path, markdown=True))
        say("✓", "1;32", f"documentación escrita en {args.output}")
    else:
        print(module_doc(path))
    return 0


def cmd_std(args):
    from .tooling import std_index
    print(std_index(STD))
    return 0


def cmd_docs(args):
    """Abre la documentación local (funciona sin conexión). `lich docs clases` busca un tema."""
    import webbrowser
    from urllib.parse import quote
    page = os.path.join(ROOT, "docs", "site", "index.html")
    if not os.path.isfile(page):
        try:
            subprocess.run([sys.executable, os.path.join(ROOT, "compiler", "lich.py"), "run", "-q", os.path.join("tools", "build_docs.lich")], cwd=ROOT, capture_output=True)
        except Exception:
            pass
    if not os.path.isfile(page):
        page = os.path.join(ROOT, "docs", "README.md")
    url = "file:///" + page.replace("\\", "/")
    topic = " ".join(getattr(args, "topic", None) or [])
    if topic:
        url += "#buscar=" + quote(topic)
    webbrowser.open(url)
    say("→", "1;36", page + (c("2", f"  (buscando: {topic})") if topic else ""))
    return 0


# ------------------------------------------------------------------ comandos: paquetes
def _need_project():
    proj = project.find_project(os.getcwd())
    if proj is None:
        raise LichError("este comando se usa dentro de un proyecto (con lich.toml)",
                        hint="crea uno con 'lich new nombre' o 'lich init'")
    return proj


def cmd_add(args):
    if args.global_ or args.to_env:
        from . import envs
        base = envs.global_dir() if args.global_ else envs.active_env()
        if base is None:
            raise LichError("no hay un entorno virtual activo", hint="créalo con: lich env create")
        dest = os.path.join(base, "packages", args.name)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        if os.path.isdir(args.url):
            import shutil
            shutil.copytree(args.url, dest, dirs_exist_ok=True)
        elif subprocess.run(["git", "clone", "--depth", "1", args.url, dest]).returncode != 0:
            raise LichError(f"no se pudo descargar {args.url}")
        say("✓", "1;32", f"'{args.name}' instalado en el entorno {'global' if args.global_ else 'virtual'}: {dest}")
        return 0
    proj = _need_project()
    project.add_dependency(proj, args.name, args.url)
    say("✓", "1;32", f"paquete '{args.name}' añadido")
    return 0


def cmd_remove(args):
    import shutil
    proj = _need_project()
    dest = os.path.join(proj.root, "packages", args.name)
    if os.path.isdir(dest):
        shutil.rmtree(dest, ignore_errors=True)
    toml = os.path.join(proj.root, "lich.toml")
    lines = open(toml, encoding="utf-8").read().split("\n")
    lines = [l for l in lines if not l.strip().startswith(f"{args.name} =")]
    with open(toml, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    say("✓", "1;32", f"paquete '{args.name}' eliminado")
    return 0


def cmd_list(args):
    proj = _need_project()
    if not proj.deps:
        print(c("2", "  (sin dependencias)  añade una con: lich add nombre url-git"))
    lock = project.read_lock(proj)
    for name, spec in proj.deps.items():
        url, tag = project._dep_spec(spec)
        here = os.path.isdir(os.path.join(proj.root, "packages", name))
        commit = lock.get(name, (None, ""))[1][:8]
        print(f"  {c('1;32', '✓') if here else c('1;31', '✗')} {c('1', name.ljust(16))} {c('2', url)} "
              f"{c('36', tag or '')} {c('2', commit)}")
    return 0


def cmd_install(args):
    proj = _need_project()
    n = project.install_all(proj)
    say("✓", "1;32", f"{n} paquete(s) instalados")
    return 0


def cmd_update(args):
    proj = _need_project()
    for name in proj.deps:
        dest = os.path.join(proj.root, "packages", name)
        if os.path.isdir(os.path.join(dest, ".git")):
            subprocess.run(["git", "-C", dest, "pull", "--ff-only"])
            say("✓", "1;32", f"{name} actualizado")
    return 0


# ------------------------------------------------------------------ comandos: sistema
def cmd_doctor(args):
    banner()
    ok = True
    say("•", "1;36", f"Lich {version()} en {ROOT}")
    say("•", "1;36", f"Python {sys.version.split()[0]} ({sys.executable})")
    cc = toolchain.describe_cc()
    if cc:
        say("✓", "1;32", f"compilador de C: {cc}")
    else:
        ok = False
        say("✗", "1;31", "no hay compilador de C")
        print(c("2", "      Windows: winget install MSYS2.MSYS2  y luego en MSYS2:"))
        print(c("2", "               pacman -S mingw-w64-ucrt-x86_64-gcc   (añade C:\\msys64\\ucrt64\\bin al PATH)"))
        print(c("2", "      o bien Zig (https://ziglang.org) y define LICH_CC=zig"))
        print(c("2", "      Linux: sudo apt install gcc   ·   macOS: xcode-select --install"))
    for d, name in ((STD, "librería estándar"), (RUNTIME, "runtime")):
        if os.path.isdir(d):
            n = len([f for f in os.listdir(d) if f.endswith((".lich", ".c", ".h"))])
            say("✓", "1;32", f"{name}: {n} archivos")
        else:
            ok = False
            say("✗", "1;31", f"falta {name}: {d}")
    if _which("git"):
        say("✓", "1;32", "git disponible (para 'lich add')")
    else:
        say("!", "1;33", "git no está instalado: 'lich add' no podrá descargar paquetes")
    v = version_obj()
    if v.channel in ("Canary", "Pre-alpha"):
        say("!", "1;33", f"canal {v.channel}: versión inestable, no la uses en proyectos importantes")
    elif v.channel == "EOL":
        say("!", "1;31", "esta versión ya no tiene soporte (EOL): actualiza con 'lich upgrade'")
    host = toolchain.host_target()
    say("•", "1;36", f"plataforma: {host}")
    if host == "windows-arm64":
        kind, cmd = toolchain.find_cc()
        if kind == "gcc" and toolchain.cc_arch(cmd) == "x64":
            say("!", "1;33", "tu GCC genera programas x64 (emulados en ARM). Para ARM64 nativo instala Zig o LLVM-MinGW")
    if ok:
        print()
        say("✓", "1;32", c("1", "todo listo. Prueba:  lich new hola && cd hola && lich run"))
    return 0 if ok else 1


def _which(x):
    import shutil
    return shutil.which(x)


def cmd_info(args):
    proj = project.find_project(os.getcwd())
    banner()
    if not proj:
        print(c("2", "  (no estás dentro de un proyecto)"))
        return 0
    files = []
    for dp, dn, fn in os.walk(proj.root):
        dn[:] = [d for d in dn if d not in ("build", "packages", ".git")]
        files += [os.path.join(dp, f) for f in fn if f.endswith(".lich")]
    lines = sum(len(open(f, encoding="utf-8").read().split("\n")) for f in files)
    print(f"  {c('1', 'proyecto')}   {proj.name} {c('2', 'v' + proj.version)}")
    print(f"  {c('1', 'entrada')}    {os.path.relpath(proj.entry, proj.root)}")
    print(f"  {c('1', 'código')}     {len(files)} archivos .lich, {lines} líneas")
    print(f"  {c('1', 'paquetes')}   {len(proj.deps)}")
    print(f"  {c('1', 'ventana')}    {'sí (gui)' if proj.gui else 'consola'}\n")
    return 0


def cmd_version(args):
    from .version import INFO
    v = version_obj()
    desc, col = INFO[v.channel]
    if getattr(args, "short", False):
        print(str(v))
        return 0
    print(f"lich {c('1', v.number)} {c('1;' + col, v.channel + '.' + str(v.build))}")
    print(c("2", f"  canal {v.channel}: {desc}"))
    host = toolchain.host_target()
    print(c("2", f"  plataforma: {host}   ·   python {sys.version.split()[0]}"))
    return 0


def cmd_task(args):
    proj = _need_project()
    if not args.name:
        if not proj.scripts:
            print(c("2", "  (sin tareas)  añádelas en lich.toml, sección [scripts]"))
        for k, v in proj.scripts.items():
            print(f"  {c('1;36', k.ljust(16))} {c('2', v)}")
        return 0
    if args.name not in proj.scripts:
        import difflib
        m = difflib.get_close_matches(args.name, list(proj.scripts), n=1)
        raise LichError(f"no existe la tarea '{args.name}'", hint=(f"¿quisiste decir '{m[0]}'?" if m else "lich task para verlas"))
    cmd = proj.scripts[args.name]
    say("▸", "1;36", c("2", cmd))
    return subprocess.run(cmd, shell=True, cwd=proj.root).returncode


def cmd_bump(args):
    proj = _need_project()
    old, new = project.bump_version(proj, args.kind)
    say("✓", "1;32", f"{proj.name}: {old} → {c('1', new)}")
    return 0


def cmd_dist(args):
    """Empaqueta la aplicación para distribuirla: ejecutable + recursos en un .zip."""
    import shutil
    import zipfile
    proj = _need_project()
    o = opts_from(args)
    o["release"] = True
    if proj.gui:
        o["gui"] = True
    target = o.get("target")
    if not target:
        kind, cmd = toolchain.find_cc(o.get("cc"))
        target = f"{toolchain.host_os()}-{toolchain.cc_arch(cmd) if cmd else toolchain.host_arch()}"
    exe = build_exe(proj.entry, proj, o)
    out_dir = os.path.join(proj.root, "dist")
    os.makedirs(out_dir, exist_ok=True)
    name = f"{proj.name}-{proj.version}-{target}"
    zpath = os.path.join(out_dir, name + ".zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(exe, f"{name}/{os.path.basename(exe)}")
        for extra in ["README.md", "LICENSE"]:
            p = os.path.join(proj.root, extra)
            if os.path.isfile(p):
                z.write(p, f"{name}/{extra}")
        for folder in proj.assets:
            base = os.path.join(proj.root, folder)
            for dp, dn, fn in os.walk(base):
                for f in fn:
                    full = os.path.join(dp, f)
                    z.write(full, f"{name}/{os.path.relpath(full, proj.root)}")
    say("→", "1;36", f"{zpath} {c('2', f'({os.path.getsize(zpath) // 1024} KB)')}")
    return 0


def cmd_upgrade(args):
    """Actualiza Lich (si se instaló desde git) o explica cómo hacerlo."""
    if os.path.isdir(os.path.join(ROOT, ".git")) and _which("git"):
        say("▸", "1;36", f"actualizando {ROOT}")
        r = subprocess.run(["git", "-C", ROOT, "pull", "--ff-only"])
        if r.returncode == 0:
            say("✓", "1;32", f"Lich {version()}")
        return r.returncode
    print(c("2", "  Esta instalación no viene de git. Descarga el instalador más reciente y ejecútalo:"))
    print("  " + c("1", "LichSetup-<versión>.exe") + c("2", "  (conserva tus proyectos)"))
    return 0


def cmd_config(args):
    cfg = toolchain.load_config()
    if not args.key:
        print(c("1", "\n  Configuración global") + c("2", f"   ({toolchain.config_path()})\n"))
        for k, desc in toolchain.CONFIG_KEYS.items():
            val = cfg.get(k, "")
            print(f"  {c('1;36', k.ljust(12))} {c('1', val or '—'):<20} {c('2', desc)}")
        print(c("2", "\n  Cambiar:  lich config target windows-arm64   ·   borrar: lich config target ''\n"))
        return 0
    if args.key not in toolchain.CONFIG_KEYS:
        raise LichError(f"clave desconocida '{args.key}'", hint="claves: " + ", ".join(toolchain.CONFIG_KEYS))
    if args.value is None:
        print(cfg.get(args.key, ""))
        return 0
    if args.value == "":
        cfg.pop(args.key, None)
    else:
        if args.key == "target" and args.value not in toolchain.TARGETS:
            raise LichError(f"plataforma desconocida '{args.value}'", hint="ver: lich targets")
        cfg[args.key] = args.value
    toolchain.save_config(cfg)
    say("✓", "1;32", f"{args.key} = {args.value or '(borrado)'}")
    return 0


def cmd_prepare(args):
    """Deja todo precompilado para que la primera compilación sea instantánea."""
    import compileall
    import tempfile
    t0 = time.time()
    compileall.compile_dir(os.path.join(ROOT, "compiler"), quiet=1)
    say("✓", "1;32", "compilador traducido a bytecode")
    tmp = tempfile.mkdtemp()
    src = os.path.join(tmp, "calentar.lich")
    with open(src, "w", encoding="utf-8") as f:
        f.write("use game\nuse web\nuse json\nuse text\nuse term\nfn main()\n    print(1)\n")
    for o in ({}, {"release": True}):
        try:
            build_exe(src, None, dict(o), out=os.path.join(tmp, "calentar" + toolchain.EXE), quiet=True)
        except (LichError, MultiError) as e:
            print(e.render(), file=sys.stderr)
            return 1
    say("✓", "1;32", f"runtime precompilado (debug y release) {c('2', f'en {time.time() - t0:.1f}s')}")
    return 0


def cmd_targets(args):
    host = toolchain.host_target()
    print(c("1", "\n  Plataformas de destino") + c("2", f"   (esta máquina: {host})\n"))
    for name, (triple, ext, note) in toolchain.TARGETS.items():
        ok, how = toolchain.can_build(name)
        mark = c("1;32", "✓") if ok else c("2", "·")
        print(f"  {mark} {c('1;36', name.ljust(15))} {c('2', (how if ok else note).ljust(46))}")
    print(c("2", "\n  Usa:  lich build --target linux-arm64     (otras plataformas necesitan Zig: winget install zig.zig)\n"))
    return 0


COMMANDS_FOR_COMPLETION = ["new", "init", "run", "build", "check", "test", "bench", "task", "bump", "dist", "upgrade", "targets", "config", "prepare", "watch", "fmt", "clean", "repl",
                           "explain", "doc", "std", "docs", "add", "remove", "list", "install", "update", "doctor",
                           "info", "version", "completions", "tokens", "ast", "emit"]


def cmd_completions(args):
    cmds = " ".join(COMMANDS_FOR_COMPLETION)
    if args.shell == "powershell":
        print(f"""# Autocompletado de lich para PowerShell. Añádelo a tu perfil:  lich completions powershell >> $PROFILE
Register-ArgumentCompleter -Native -CommandName lich -ScriptBlock {{
    param($wordToComplete, $commandAst, $cursorPosition)
    $cmds = '{cmds}'.Split(' ')
    $n = $commandAst.CommandElements.Count
    if ($n -le 2) {{ $cmds | Where-Object {{ $_ -like "$wordToComplete*" }} | ForEach-Object {{ [System.Management.Automation.CompletionResult]::new($_) }} }}
    else {{ Get-ChildItem -Filter "$wordToComplete*.lich" -Name | ForEach-Object {{ [System.Management.Automation.CompletionResult]::new($_) }} }}
}}""")
    else:
        print(f'# Autocompletado de lich para bash:  lich completions bash >> ~/.bashrc\n'
              f'complete -W "{cmds}" -o default lich')
    return 0


# ------------------------------------------------------------------ comandos: interno
def cmd_tokens(args):
    if getattr(args, "canon", False):
        from .tooling import canon_tokens
        print(canon_tokens(args.file))
        return 0
    from .tooling import show_tokens
    show_tokens(args.file)
    return 0


def cmd_ast(args):
    from .tooling import show_ast
    show_ast(args.file)
    return 0


def cmd_emit(args):
    entry, proj = resolve_target(args.target)
    code, _ = compile_c(entry, proj)
    if args.output:
        with open(args.output, "w", encoding="utf-8") as f:
            f.write(code)
        say("✓", "1;32", f"C generado en {args.output} ({len(code.splitlines())} líneas)")
    else:
        sys.stdout.write(code)
    return 0


# ------------------------------------------------------------------ ayuda
HELP_GROUPS = [
    ("Proyecto", [("new <nombre> [-t tipo]", "crea un proyecto: app, game, web, desktop, engine, lib"),
                  ("init", "convierte la carpeta actual en un proyecto"),
                  ("run [archivo] [-- args]", "compila y ejecuta"),
                  ("build [--release]", "genera un ejecutable"),
                  ("check", "busca errores sin compilar (rápido)"),
                  ("test", "ejecuta los bloques test"),
                  ("bench", "mide el rendimiento de los bloques bench"),
                  ("watch", "recompila y ejecuta al guardar cambios"),
                  ("fmt", "formatea el código"),
                  ("clean", "borra cachés y builds")]),
    ("Aprender y explorar", [("repl", "consola interactiva: prueba código al instante"),
                             ("explain <código>", "explica un error (p. ej. E0201)"),
                             ("std", "lista la librería estándar"),
                             ("doc <módulo>", "documentación de un módulo (p. ej. lich doc math)"),
                             ("docs [tema]", "documentación completa sin conexión (con buscador)")]),
    ("Administrar", [("task [nombre]", "ejecuta una tarea de [scripts] en lich.toml"),
                     ("bump patch|minor|major", "sube la versión del proyecto"),
                     ("dist", "empaqueta la app (ejecutable + recursos) en un .zip"),
                     ("build --lib", "biblioteca nativa .dll/.so + .h para otros lenguajes"),
                     ("build --target <plataforma>", "compila para otro sistema o procesador"),
                     ("targets", "plataformas disponibles (x64, ARM64, Linux, macOS, Web)")]),
    ("Versiones y entornos", [("versions", "versiones instaladas (conviven sin chocar)"),
                              ("use <versión> [--global]", "elige la versión para esta carpeta o para todo"),
                              ("env create", "entorno virtual del proyecto (.lich-env)"),
                              ("env info", "qué versión, entorno y paquetes se están usando"),
                              ("add -g <nombre> <url>", "paquete en el entorno global (todos los proyectos)")]),
    ("Paquetes", [("add <nombre> <url-git>", "añade un paquete (queda fijado en lich.lock)"),
                  ("remove <nombre>", "quita un paquete"),
                  ("list", "lista los paquetes"), ("install", "instala las versiones de lich.lock"),
                  ("update", "actualiza los paquetes")]),
    ("Sistema", [("doctor", "diagnostica la instalación"), ("info", "información del proyecto"),
                 ("version", "versión y canal instalados"), ("upgrade", "actualiza Lich"),
                 ("config [clave] [valor]", "preferencias globales (compilador, plataforma...)"),
                 ("prepare", "precompila todo para que compilar sea instantáneo"),
                 ("completions <shell>", "autocompletado (powershell, bash)")]),
    ("Por dentro", [("tokens <archivo>", "muestra los tokens (paso 1 del compilador)"),
                    ("ast <archivo>", "muestra el árbol sintáctico (paso 2)"),
                    ("emit [archivo] [-o salida.c]", "muestra el C generado (paso 3)")]),
]


def print_help():
    banner()
    print(f"  {c('1', 'Uso:')} lich <comando> [opciones]\n")
    for title, cmds in HELP_GROUPS:
        print("  " + c("1;35", title))
        for cmd, desc in cmds:
            print(f"    {c('1;36', cmd.ljust(30))} {desc}")
        print()
    print(c("2", "  Opciones de compilación: --release --debug --native --no-bounds --gui --cc <c> --emit-c <f> --time"))
    print(c("2", "  Ayuda de un comando:     lich <comando> --help\n"))


def main(argv=None):
    errors.enable_windows_ansi()
    try:
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    except Exception:
        pass
    argv = list(sys.argv[1:] if argv is None else argv)
    prog_args = []
    if "--" in argv:
        k = argv.index("--")
        argv, prog_args = argv[:k], argv[k + 1:]
    if "--no-color" in argv:
        argv.remove("--no-color")
        errors.set_color(False)
    for a in list(argv):
        # --error-format=human|short|github   (short: una línea por error; github: anotaciones de GitHub Actions)
        if a.startswith("--error-format="):
            argv.remove(a)
            errors.set_format(a.split("=", 1)[1])
    fmt_cfg = toolchain.load_config().get("error_format")
    if fmt_cfg and "LICH_ERROR_FORMAT" not in os.environ:
        errors.set_format(fmt_cfg)
    if toolchain.load_config().get("color", "").lower() in ("off", "false", "0", "no"):
        errors.set_color(False)
    if not argv or argv[0] in ("-h", "--help", "help", "ayuda"):
        print_help()
        return 0
    if argv[0] in ("-v", "--version"):
        argv = ["version"]

    ap = argparse.ArgumentParser(prog="lich", add_help=True)
    sub = ap.add_subparsers(dest="cmd", metavar="comando")

    def common(p, target=True):
        if target:
            p.add_argument("target", nargs="?", help="archivo .lich o carpeta del proyecto")
        p.add_argument("--release", action="store_true", help="optimización máxima (-O3)")
        p.add_argument("--debug", action="store_true", help="sin optimizar, con símbolos de depuración")
        p.add_argument("--no-bounds", action="store_true", help="sin comprobación de índices (más rápido)")
        p.add_argument("--native", action="store_true", help="optimiza para este procesador")
        p.add_argument("--gui", action="store_true", help="aplicación de ventana sin consola (Windows)")
        p.add_argument("--cc", help="compilador de C: gcc, clang, zig, tcc")
        p.add_argument("--emit-c", metavar="ARCHIVO", help="guarda el C generado")
        p.add_argument("--target", dest="target_platform", metavar="PLATAFORMA",
                       help="plataforma de destino: windows-x64, windows-arm64, linux-x64, linux-arm64, macos-arm64, macos-x64, wasm")
        p.add_argument("--lto", action="store_true", help="optimización entre módulos (link-time optimization)")

    p = sub.add_parser("run", help="compila y ejecuta")
    common(p)
    p.add_argument("-q", "--quiet", action="store_true", help="sin mensajes del compilador")
    p.add_argument("--time", action="store_true", help="mide el tiempo de ejecución")
    p.set_defaults(fn=cmd_run)
    p = sub.add_parser("build", help="genera un ejecutable")
    common(p)
    p.add_argument("-o", "--output", help="ruta del ejecutable")
    p.add_argument("--lib", action="store_true", help="biblioteca nativa (.dll/.so) con las funciones @export y su .h")
    p.set_defaults(fn=cmd_build)
    p = sub.add_parser("bench", help="mide los bloques bench")
    common(p)
    p.set_defaults(fn=cmd_bench)
    p = sub.add_parser("check", help="busca errores")
    p.add_argument("target", nargs="?")
    p.add_argument("--emit-c", metavar="ARCHIVO")
    p.add_argument("--json", action="store_true", help="diagnósticos en JSON (para editores)")
    p.set_defaults(fn=cmd_check)
    p = sub.add_parser("ide", help="servicios para editores")
    p.add_argument("what", choices=["symbols", "std", "env"])
    p.add_argument("file", nargs="?")
    p.set_defaults(fn=cmd_ide)
    p = sub.add_parser("versions", help="versiones instaladas")
    p.add_argument("--json", action="store_true")
    p.set_defaults(fn=cmd_versions)
    p = sub.add_parser("use", help="elige la versión de Lich")
    p.add_argument("version")
    p.add_argument("--global", dest="global_", action="store_true", help="para todo el equipo")
    p.set_defaults(fn=cmd_use)
    p = sub.add_parser("env", help="entornos virtual y global")
    p.add_argument("action", nargs="?", choices=["create", "info", "remove", "global"])
    p.add_argument("path", nargs="?")
    p.add_argument("--version", help="versión de Lich fijada para el entorno")
    p.add_argument("--json", action="store_true")
    p.set_defaults(fn=cmd_env)
    sub.add_parser("which", help="ruta del lich en uso").set_defaults(fn=cmd_which)
    p = sub.add_parser("test", help="ejecuta los bloques test")
    common(p)
    p.add_argument("--filter", metavar="TEXTO", help="sólo las pruebas cuyo nombre contiene TEXTO")
    p.set_defaults(fn=cmd_test)
    p = sub.add_parser("watch", help="recompila al guardar")
    common(p)
    p.set_defaults(fn=cmd_watch)
    p = sub.add_parser("new", help="crea un proyecto")
    p.add_argument("name")
    p.add_argument("-t", "--template", default="app", choices=project.TEMPLATES)
    p.set_defaults(fn=cmd_new)
    sub.add_parser("init").set_defaults(fn=cmd_init)
    p = sub.add_parser("fmt")
    p.add_argument("files", nargs="*")
    p.add_argument("--check", action="store_true")
    p.set_defaults(fn=cmd_fmt)
    sub.add_parser("clean").set_defaults(fn=cmd_clean)
    sub.add_parser("repl").set_defaults(fn=cmd_repl)
    p = sub.add_parser("explain")
    p.add_argument("code", nargs="?")
    p.set_defaults(fn=cmd_explain)
    p = sub.add_parser("doc")
    p.add_argument("module", nargs="?")
    p.add_argument("-o", "--output", help="guarda en Markdown")
    p.set_defaults(fn=cmd_doc)
    sub.add_parser("std").set_defaults(fn=cmd_std)
    p = sub.add_parser("docs", help="documentación local (sin conexión)")
    p.add_argument("topic", nargs="*", help="tema a buscar, por ejemplo: lich docs clases")
    p.set_defaults(fn=cmd_docs)
    p = sub.add_parser("add")
    p.add_argument("name")
    p.add_argument("url")
    p.add_argument("-g", "--global", dest="global_", action="store_true", help="en el entorno global")
    p.add_argument("--env", dest="to_env", action="store_true", help="en el entorno virtual activo")
    p.set_defaults(fn=cmd_add)
    p = sub.add_parser("remove")
    p.add_argument("name")
    p.set_defaults(fn=cmd_remove)
    sub.add_parser("list").set_defaults(fn=cmd_list)
    sub.add_parser("install").set_defaults(fn=cmd_install)
    sub.add_parser("update").set_defaults(fn=cmd_update)
    sub.add_parser("doctor").set_defaults(fn=cmd_doctor)
    sub.add_parser("info").set_defaults(fn=cmd_info)
    p = sub.add_parser("version")
    p.add_argument("--short", action="store_true", help="sólo el número")
    p.set_defaults(fn=cmd_version)
    p = sub.add_parser("task")
    p.add_argument("name", nargs="?")
    p.set_defaults(fn=cmd_task)
    p = sub.add_parser("bump")
    p.add_argument("kind", help="patch, minor, major o X.Y.Z")
    p.set_defaults(fn=cmd_bump)
    p = sub.add_parser("dist")
    common(p, target=False)
    p.set_defaults(fn=cmd_dist)
    sub.add_parser("upgrade").set_defaults(fn=cmd_upgrade)
    p = sub.add_parser("config")
    p.add_argument("key", nargs="?")
    p.add_argument("value", nargs="?")
    p.set_defaults(fn=cmd_config)
    sub.add_parser("prepare").set_defaults(fn=cmd_prepare)
    sub.add_parser("targets").set_defaults(fn=cmd_targets)
    p = sub.add_parser("completions")
    p.add_argument("shell", choices=["powershell", "bash"])
    p.set_defaults(fn=cmd_completions)
    for name, fn_ in (("tokens", cmd_tokens), ("ast", cmd_ast)):
        p = sub.add_parser(name)
        p.add_argument("file")
        if name == "tokens":
            p.add_argument("--canon", action="store_true", help="formato canónico (para comparar con el lexer en Lich)")
        p.set_defaults(fn=fn_)
    p = sub.add_parser("emit")
    p.add_argument("target", nargs="?")
    p.add_argument("-o", "--output")
    p.set_defaults(fn=cmd_emit)

    cmd = argv[0]
    known = {a for a in sub.choices}
    if cmd not in known:
        import difflib
        m = difflib.get_close_matches(cmd, list(known), n=1)
        err = LichError(f"comando desconocido '{cmd}'",
                        hint=(f"¿quisiste decir 'lich {m[0]}'?" if m else "ejecuta 'lich' para ver los comandos"))
        print(err.render(), file=sys.stderr)
        return 2
    if cmd in ("run", "watch"):
        args, extra = ap.parse_known_args(argv)
        args.prog_args = extra + prog_args
    else:
        args = ap.parse_args(argv)
        args.prog_args = prog_args
    try:
        return args.fn(args) or 0
    except (LichError, MultiError) as e:
        print(e.render(), file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130