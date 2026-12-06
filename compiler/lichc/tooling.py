"""Herramientas de la CLI: REPL, observador de cambios, documentación de API,
inspección interna (tokens, AST)."""
import json
import os
import re
import subprocess
import sys
import tempfile
import time

from .errors import LichError, MultiError, c


# ======================================================================== tokens / ast
def canon_tokens(path):
    """Tokens en formato canónico (una línea por token) para comparar con compiler/lich/lexer.lich."""
    from .lexer import Lexer, Interp
    src = open(path, encoding="utf-8").read()
    out = []

    def text(v):
        r = []
        for ch in v:
            o = ord(ch)
            if ch == "\\":
                r.append("\\\\")
            elif ch == "\n":
                r.append("\\n")
            elif ch == "\t":
                r.append("\\t")
            elif ch == "\r":
                r.append("\\r")
            elif o < 32:
                r.append(f"\\x{o:02x}")
            else:
                r.append(ch)
        return "".join(r)

    for t in Lexer(src, path).tokenize():
        v = t.value
        if t.kind == "str":
            parts = []
            for p in v:
                if isinstance(p, Interp):
                    if getattr(p, "dotted", False):
                        parts.append("«$" + p.src + "»")
                    else:
                        parts.append("«" + p.src + ("|" + p.spec if p.spec else "") + "»")
                else:
                    parts.append(text(p))
            v = "".join(parts)
        elif t.kind == "float":
            v = f"{v:.9f}"
        elif v is None:
            v = ""
        out.append(f"{t.line}:{t.col} {t.kind} {v}")
    return "\n".join(out)


def show_tokens(path):
    from .lexer import Lexer
    src = open(path, encoding="utf-8").read()
    toks = Lexer(src, path).tokenize()
    print(c("1", f"\n  {len(toks)} tokens de {os.path.basename(path)}\n"))
    colors = {"kw": "35", "name": "36", "int": "33", "float": "33", "str": "32", "op": "37",
              "newline": "2", "indent": "34", "dedent": "34", "eof": "2"}
    for t in toks:
        v = "" if t.value is None else (repr(t.value) if t.kind == "str" else str(t.value))
        print(f"  {c('2', f'{t.line:>4}:{t.col:<3}')} {c(colors.get(t.kind, '0'), t.kind.ljust(8))} {v}")


def show_ast(path):
    from .parser import parse_source
    from . import nodes as N
    mod = parse_source(open(path, encoding="utf-8").read(), path)

    def dump(x, ind, label=""):
        pre = "  " * ind + (c("2", label + ": ") if label else "")
        if isinstance(x, N.Node):
            fields = [(f, getattr(x, f)) for f in x._fields]
            simple = [(f, v) for f, v in fields if not isinstance(v, (N.Node, list, tuple)) and v is not None]
            head = c("1;36", type(x).__name__) + (" " + c("2", ", ".join(f"{f}={v!r}" for f, v in simple)) if simple else "")
            print(pre + head + c("2", f"  (línea {x.line})" if x.line else ""))
            for f, v in fields:
                if isinstance(v, (N.Node, list, tuple)) and v:
                    dump(v, ind + 1, f)
        elif isinstance(x, (list, tuple)):
            if label:
                print(pre)
            for item in x:
                if item is not None:
                    dump(item, ind + 1)
        else:
            print(pre + repr(x))

    print(c("1", f"\n  Árbol sintáctico de {os.path.basename(path)}\n"))
    for d in mod.decls:
        dump(d, 1)


# ======================================================================== doc
def module_doc(path, markdown=False):
    """Extrae la documentación (comentarios ##) de un módulo."""
    lines = open(path, encoding="utf-8").read().replace("\r\n", "\n").split("\n")
    header = []
    for l in lines:
        if l.startswith("#") and not l.startswith("##"):
            header.append(l[1:].strip() if len(l) > 1 else "")
        elif l.strip():
            break
    items = []
    doc = []
    owner = None
    for l in lines:
        s = l.strip()
        indent = len(l) - len(l.lstrip(" "))
        if s.startswith("##"):
            doc.append(s[2:].strip())
            continue
        m = re.match(r"(fn|struct|enum|const|type|op)\s+(.*)", s)
        if m and (indent == 0 or (indent == 4 and owner)):
            kind = m.group(1)
            sig = s.split("=>")[0].rstrip()
            if kind == "struct":
                owner = sig.split()[1]
            elif indent == 0:
                owner = None
            if not sig.split()[1].startswith("_") if len(sig.split()) > 1 else True:
                items.append((kind, sig, " ".join(doc), indent > 0, owner))
        elif indent == 0 and s and not s.startswith("#"):
            if not s.startswith(("fn", "struct")):
                owner = None
        doc = []
    name = os.path.splitext(os.path.basename(path))[0]
    out = []
    if markdown:
        out.append(f"# Módulo `{name}`\n")
        out += [h for h in header] + [""]
        for kind, sig, d, inner, own in items:
            if kind == "const":
                continue
            out.append(f"{'#### ' if inner else '### '}`{sig}`\n")
            if d:
                out.append(d + "\n")
        consts = [sig for kind, sig, _, _, _ in items if kind == "const"]
        if consts:
            out.append("### Constantes\n\n" + ", ".join(f"`{x.split()[1].rstrip(':')}`" for x in consts) + "\n")
        return "\n".join(out)
    out.append(c("1;35", f"\n  módulo {name}\n"))
    for h in header:
        out.append("  " + c("2", h))
    out.append("")
    consts = []
    for kind, sig, d, inner, own in items:
        if kind == "const":
            consts.append(sig.split()[1].rstrip(":"))
            continue
        pad = "      " if inner else "  "
        color = "1;36" if kind in ("struct", "enum") else "1"
        out.append(pad + c(color, sig))
        if d:
            out.append(pad + "    " + c("2", d))
    if consts:
        out.append("\n  " + c("1", "constantes: ") + c("2", ", ".join(consts)))
    return "\n".join(out) + "\n"


def std_index(std_dir):
    out = [c("1", "\n  Librería estándar de Lich") + c("2", "   (lich doc <módulo> para ver uno)\n")]
    for f in sorted(os.listdir(std_dir)):
        if not f.endswith(".lich"):
            continue
        first = ""
        with open(os.path.join(std_dir, f), encoding="utf-8") as fh:
            for l in fh:
                if l.startswith("# "):
                    first = l[2:].strip()
                    break
        name = f[:-len(".lich")]
        desc = first.split("—", 1)[1].strip() if "—" in first else first
        out.append(f"  {c('1;36', name.ljust(11))} {desc}")
    return "\n".join(out) + "\n"


# ======================================================================== watch
def watch(build_and_run, roots):
    """Reconstruye y ejecuta cada vez que cambia un .lich."""
    def snapshot():
        st = {}
        for root in roots:
            for dp, dn, fn in os.walk(root):
                dn[:] = [d for d in dn if d not in ("build", ".git", "packages")]
                for f in fn:
                    if f.endswith(".lich"):
                        p = os.path.join(dp, f)
                        try:
                            st[p] = os.path.getmtime(p)
                        except OSError:
                            pass
        return st

    proc = None
    last = None
    print(c("1;36", "  👀 observando cambios") + c("2", "  (Ctrl+C para salir)"))
    try:
        while True:
            cur = snapshot()
            if cur != last:
                last = cur
                if proc and proc.poll() is None:
                    proc.terminate()
                print(c("2", "\n  " + "─" * 50 + f"  {time.strftime('%H:%M:%S')}"))
                proc = build_and_run()
            time.sleep(0.4)
    except KeyboardInterrupt:
        if proc and proc.poll() is None:
            proc.terminate()
        print()
        return 0


# ======================================================================== repl
DECL_START = ("fn ", "struct ", "enum ", "use ", "from ", "const ", "type ", "extern ", "test ", "pub ")
HELP = """  Escribe código Lich y pulsa Enter. Los bloques (fn, if, for...) terminan con una línea vacía.
  Las expresiones sueltas muestran su valor:  2 + 2  →  4
  Comandos:
    :ayuda        esta ayuda
    :codigo       muestra el programa acumulado
    :deshacer     quita lo último que escribiste
    :limpiar      empieza de cero
    :salir        termina (también Ctrl+C)"""


def repl(compile_snippet_fn, version):
    """compile_snippet_fn(src) -> (ok, stdout, stderr)"""
    print(c("1;35", f"\n  Lich {version} — modo interactivo") + c("2", "   (:ayuda para ver comandos)\n"))
    decls, stmts = [], []
    history = []
    shown = 0

    def program(d, s):
        body = "\n".join("    " + l for st in s for l in st.split("\n")) or "    return"
        return "\n\n".join(d) + "\n\nfn main()\n" + body + "\n"

    while True:
        try:
            line = input(c("1;35", "lich› ") if sys.stdin.isatty() else "").lstrip("\ufeff")
        except (EOFError, KeyboardInterrupt):
            print()
            return 0
        if not line.strip():
            continue
        cmd = line.strip()
        if cmd in (":salir", ":q", ":quit", "exit", "salir"):
            return 0
        if cmd in (":ayuda", ":help", ":h"):
            print(HELP)
            continue
        if cmd in (":codigo", ":code"):
            print(c("2", program(decls, stmts)))
            continue
        if cmd in (":limpiar", ":clear"):
            decls, stmts, history, shown = [], [], [], 0
            print(c("2", "  (todo borrado)"))
            continue
        if cmd in (":deshacer", ":undo"):
            if history:
                kind = history.pop()
                (decls if kind == "d" else stmts).pop()
                shown = 0
                print(c("2", "  (deshecho)"))
            continue
        block = [line]
        if line.rstrip().endswith(("(", "[", "{", ",")) or re.match(
                r"\s*(fn|struct|enum|if|elif|else|for|while|loop|match|test)\b(?!.*=>)", line):
            while True:
                try:
                    more = input(c("2", "   … ") if sys.stdin.isatty() else "")
                except (EOFError, KeyboardInterrupt):
                    more = ""
                if not more.strip():
                    break
                block.append(more)
        src = "\n".join(block)
        is_decl = src.lstrip().startswith(DECL_START)
        attempts = []
        if is_decl:
            attempts.append(("d", src))
        else:
            simple = len(block) == 1 and not re.match(r"\s*(let|var|return|break|continue|defer|print|write)\b", src) \
                and not re.search(r"(?<![=!<>])=(?![=>])|\+=|-=|\*=|/=", src)
            if simple:
                attempts.append(("s", f"print({src})"))
            attempts.append(("s", src))
        result = None
        for kind, code in attempts:
            d2 = decls + [code] if kind == "d" else decls
            s2 = stmts + [code] if kind == "s" else stmts
            ok, out, err = compile_snippet_fn(program(d2, s2))
            result = (ok, out, err, kind, code)
            if ok:
                break
        ok, out, err, kind, code = result
        if not ok:
            print(err.rstrip())
            continue
        (decls if kind == "d" else stmts).append(code)
        history.append(kind)
        new = out[shown:] if len(out) >= shown else out
        shown = len(out)
        if new:
            sys.stdout.write(new if new.endswith("\n") else new + "\n")
        if err.strip():
            print(err.rstrip())
