"""Servicios para editores (VS Code y otros editores): símbolos, documentación y diagnósticos en JSON.

    lich ide symbols archivo.lich    declaraciones del archivo (para el esquema y "ir a definición")
    lich ide std                    módulos de la librería estándar con sus funciones y documentación
    lich check --json archivo.lich   errores y avisos con su posición

La extracción de símbolos usa un análisis por líneas tolerante a errores: funciona
aunque el archivo tenga fallos a medio escribir (lo normal mientras se edita).
"""
import json
import os
import re

DECL = re.compile(r"^(\s*)(?:pub\s+|private\s+|priv\s+)?(?:extern\s+)?(?:(?:inline|noinline|hot|cold|unchecked|export)\s+)*"
                  r"(fn|struct|class|enum|interface|const|let|var|tweak|type)\s+([A-Za-z_À-￿][\wÀ-￿]*)(.*)$")
INIT = re.compile(r"^(\s+)(?:private\s+)?(init|deinit)\s*\((.*)$")
FIELD = re.compile(r"^(\s+)(?:pub\s+|private\s+|priv\s+)?([A-Za-z_][\w, ]*?)\s*:\s*([^=#]+?)\s*(?:=.*)?$")

KINDS = {"fn": "function", "struct": "struct", "class": "class", "enum": "enum", "interface": "interface",
         "const": "constant", "let": "variable", "var": "variable", "tweak": "constant", "type": "type"}


def _doc_above(lines, i):
    doc = []
    j = i - 1
    while j >= 0 and lines[j].strip().startswith("##"):
        doc.insert(0, lines[j].strip()[2:].strip())
        j -= 1
    return "\n".join(doc)


def symbols_of_text(text):
    lines = text.replace("\r\n", "\n").split("\n")
    out = []
    owner = None
    owner_indent = -1
    in_enum = None
    for i, line in enumerate(lines):
        if not line.strip() or line.strip().startswith(("#", "//")):
            continue
        ind = len(line) - len(line.lstrip())
        if owner is not None and ind <= owner_indent:
            owner = None
            in_enum = None
        m = DECL.match(line)
        if m:
            kind, name, rest = m.group(2), m.group(3), m.group(4).rstrip()
            if ind > 0 and owner is None:
                continue          # variables locales: no son símbolos del archivo
            if owner is not None and kind != "fn":
                continue
            sig = (kind + " " + name + rest).split("=>")[0].strip() if kind == "fn" else (kind + " " + name + rest).strip()
            sym = {"name": name, "kind": KINDS[kind], "line": i + 1, "col": ind + 1, "signature": sig,
                   "doc": _doc_above(lines, i), "container": owner["name"] if owner else None}
            if owner is not None and kind == "fn":
                sym["kind"] = "method"
                owner.setdefault("members", []).append(sym)
            else:
                out.append(sym)
            if kind in ("struct", "class", "interface", "enum") and ind == 0:
                owner, owner_indent = sym, ind
                in_enum = sym if kind == "enum" else None
            continue
        if owner is not None:
            mi = INIT.match(line)
            if mi:
                owner.setdefault("members", []).append({
                    "name": mi.group(2), "kind": "constructor", "line": i + 1, "col": ind + 1,
                    "signature": f"{mi.group(2)}({mi.group(3).split('=>')[0].rstrip()}".rstrip(),
                    "doc": _doc_above(lines, i), "container": owner["name"]})
                continue
            if in_enum is not None:
                for v in re.findall(r"([A-Za-z_]\w*)\s*(?:=\s*[^,]+)?", line.strip()):
                    owner.setdefault("members", []).append({"name": v, "kind": "enumMember", "line": i + 1,
                                                           "col": ind + 1, "signature": f"{owner['name']}.{v}",
                                                           "doc": "", "container": owner["name"]})
                continue
            mf = FIELD.match(line)
            if mf and ind == owner_indent + 4 or (mf and ind > owner_indent and ind <= owner_indent + 8):
                for fname in mf.group(2).split(","):
                    fname = fname.strip()
                    if fname and re.fullmatch(r"[A-Za-z_]\w*", fname):
                        owner.setdefault("members", []).append({
                            "name": fname, "kind": "field", "line": i + 1, "col": ind + 1,
                            "signature": f"{fname}: {mf.group(3).strip()}", "doc": _doc_above(lines, i),
                            "container": owner["name"]})
    return out


def symbols_of_file(path):
    with open(path, encoding="utf-8") as f:
        return symbols_of_text(f.read())


def module_header_doc(path):
    lines = open(path, encoding="utf-8").read().split("\n")
    doc = []
    for l in lines:
        s = l.strip()
        if s.startswith("##"):
            doc.append(s[2:].strip())
        elif s.startswith(("#", "//")) and not doc:
            doc.append(s.lstrip("#/").strip())
        elif s:
            break
    return "\n".join(doc)


def std_symbols(std_dir):
    mods = {}
    for f in sorted(os.listdir(std_dir)):
        if not f.endswith(".lich"):
            continue
        p = os.path.join(std_dir, f)
        syms = [s for s in symbols_of_file(p) if not s["name"].startswith(("_", "lich_"))
                and s["kind"] not in ("variable",)]
        mods[f[:-len(".lich")]] = {"doc": module_header_doc(p), "symbols": syms}
    return mods


KEYWORDS = ["fn", "let", "var", "const", "struct", "class", "interface", "enum", "if", "elif", "else", "while",
            "for", "in", "loop", "break", "continue", "return", "match", "use", "from", "as", "and", "or", "not",
            "true", "false", "nil", "defer", "new", "sizeof", "is", "init", "deinit", "super", "self", "private",
            "every", "after", "repeat", "swap", "auto", "tweak", "bench", "test", "then", "extern", "type"]
BUILTINS = {
    "print": "print(a, b, ...) — imprime los valores separados por espacios",
    "write": "write(...) — como print pero sin salto de línea",
    "eprint": "eprint(...) — imprime en la salida de errores",
    "assert": "assert(cond, msg?) — detiene el programa si cond es falsa",
    "assert_eq": "assert_eq(obtenido, esperado) — compara y muestra ambos valores si difieren",
    "panic": "panic(msg) — detiene el programa con un mensaje",
    "todo": "todo() — marca código sin terminar",
    "dbg": "dbg(x) — imprime la expresión, su valor y la línea; devuelve x",
    "len": "len(x) — longitud de texto, lista, mapa o arreglo",
    "min": "min(a, b)", "max": "max(a, b)", "abs": "abs(x)", "clamp": "clamp(x, lo, hi)",
    "chr": "chr(código) — texto con ese carácter Unicode",
    "free": "free(obj) — libera un objeto (llama a deinit) o un puntero",
    "list": "list(a, b, c) — crea una lista sin usar corchetes",
    "map": "map(clave => valor, ...) — crea un mapa sin usar llaves",
}


def dump(obj):
    return json.dumps(obj, ensure_ascii=False, indent=None)
