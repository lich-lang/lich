"""Errores y avisos del compilador con mensajes claros.

Cada error muestra:  código, mensaje, archivo:línea:columna, el código fuente
con la columna señalada (y la línea anterior como contexto), una pista y cómo
obtener la explicación completa (`lich explain CÓDIGO`).
"""
import os
import sys

_COLOR = sys.stderr.isatty() and not os.environ.get("NO_COLOR")


def enable_windows_ansi():
    if os.name != "nt":
        return
    try:
        import ctypes
        k = ctypes.windll.kernel32
        for hnd in (-11, -12):
            h = k.GetStdHandle(hnd)
            mode = ctypes.c_uint32()
            if k.GetConsoleMode(h, ctypes.byref(mode)):
                k.SetConsoleMode(h, mode.value | 0x0004)
    except Exception:
        pass


def c(code, text):
    return f"\x1b[{code}m{text}\x1b[0m" if _COLOR else text


def set_color(on):
    global _COLOR
    _COLOR = on


def color_enabled():
    return _COLOR


def _source_lines(path):
    try:
        with open(path, encoding="utf-8") as f:
            return f.read().lstrip("\ufeff").replace("\r\n", "\n").split("\n")
    except OSError:
        return None


def _nice_path(path):
    """Ruta corta y legible: relativa a la carpeta actual si está dentro."""
    try:
        rel = os.path.relpath(path)
        if not rel.startswith(".."):
            return rel
    except ValueError:
        pass
    return path


FORMAT = os.environ.get("LICH_ERROR_FORMAT", "human")   # human | short | github


def set_format(fmt):
    global FORMAT
    FORMAT = fmt


def _snippet(path, line, col, mark_color="1;31", width=1, label=""):
    """Código alrededor del error: línea anterior, la del error con la marca, y la siguiente."""
    lines = _source_lines(path)
    out = []
    if not lines or not (1 <= line <= len(lines)):
        return out, 3
    num_w = max(2, len(str(line + 1)))
    bar = c("34", "│")
    pad = " " * num_w
    out.append(f" {pad} {bar}")
    if line >= 2 and lines[line - 2].strip():
        out.append(f" {c('2', str(line - 1).rjust(num_w))} {bar} {c('2', lines[line - 2].rstrip())}")
    src = lines[line - 1].rstrip()
    out.append(f" {c('1;34', str(line).rjust(num_w))} {bar} {src}")
    j = col - 1
    k = j
    while k < len(src) and (src[k].isalnum() or src[k] in "_." or ord(src[k]) > 127):
        k += 1
    n = max(1, k - j, width)
    out.append(f" {pad} {bar} {' ' * max(0, col - 1)}{c(mark_color, '^' * n + (' ' + label if label else ''))}")
    if line < len(lines) and lines[line].strip() and lines[line].startswith((" ", "\t")):
        out.append(f" {c('2', str(line + 1).rjust(num_w))} {bar} {c('2', lines[line].rstrip())}")
    return out, num_w


def _title(code):
    if not code:
        return None
    try:
        from .explain import CATALOG
        e = CATALOG.get(code)
        return e[0] if e else None
    except Exception:
        return None


def _render(kind, color, code, msg, file, line, col, hint, notes, mark_label=""):
    """Formato profesional, al estilo de los compiladores modernos:

    error[E0201]: tipos incompatibles
      ┌─ src/main.lich:6:17
      │
    6 │     var a: A = B(1)
      │                ^ el valor es un B, que no es un A
      │
      = ayuda: ...
      = más información: lich explain E0201
    """
    head_word = "error" if kind == "error" else "aviso"
    tag = f"{head_word}[{code}]" if code else head_word
    title = _title(code) if kind == "error" else None
    text = msg[:1].lower() + msg[1:] if msg else msg
    if FORMAT == "short":
        where = f"{_nice_path(file)}:{line}:{col}: " if file else ""
        out = f"{where}{tag}: {text}"
        if hint:
            out += "\n    ayuda: " + hint.replace("\n", " ")
        return out
    if FORMAT == "github":
        ann = "error" if kind == "error" else "warning"
        loc = f" file={_nice_path(file)},line={line},col={col}" if file else ""
        body = text + (f" — ayuda: {hint}" if hint else "")
        return f"::{ann}{loc},title={tag}::{body.replace(chr(10), ' ')}"
    shown = (title[:1].lower() + title[1:]) if title and title.lower() not in text.lower() else text
    out = [c("1;" + color, tag) + c("1", ": " + shown)]
    detail = text if title and title.lower() not in text.lower() else None
    if file:
        lines, num_w = _snippet(file, line, col, "1;" + color, label=detail or mark_label)
        out.append(" " * (num_w + 2) + c("34", "┌─ ") + f"{_nice_path(file)}:{line}:{col}")
        out += lines
    elif detail:
        out.append("  " + detail)
    pad = " " * ((num_w if file else 2) + 2)
    if file and (hint or notes or (code and kind == "error")):
        out.append(pad + c("34", "│"))
    for n in notes or []:
        out.append(f"{pad}{c('1', '=')} {c('1', 'nota:')} {n}")
    if hint:
        h = hint.replace("\n", "\n" + pad + "         ")
        out.append(f"{pad}{c('1', '=')} {c('1;36', 'ayuda:')} {h}")
    if code and kind == "error":
        out.append(f"{pad}{c('1', '=')} {c('2', 'más información: lich explain ' + code)}")
    return "\n".join(out)


class LichError(Exception):
    def __init__(self, msg, file=None, line=0, col=0, hint=None, code=None, notes=None):
        super().__init__(msg)
        self.msg = msg
        self.file = file
        self.line = line
        self.col = col
        self.hint = hint
        self.notes = notes or []
        if code is None:
            from .explain import classify
            code = classify(msg)
        self.code = code

    def render(self):
        return _render("error", "31", self.code, self.msg, self.file, self.line, self.col, self.hint, self.notes)


class MultiError(Exception):
    """Varios errores encontrados en una misma compilación."""

    def __init__(self, errors):
        super().__init__(f"{len(errors)} errores")
        self.errors = errors

    def render(self):
        parts = [e.render() for e in self.errors]
        n = len(self.errors)
        if FORMAT == "human":
            parts.append(c("1;31", "error") + c("1", f": la compilación falló con {n} error{'es' if n != 1 else ''}") +
                         c("2", " (corrige primero el primero: a menudo arrastra a los demás)"))
        return ("\n\n" if FORMAT == "human" else "\n").join(parts)


class Warning_:
    def __init__(self, msg, file, line, col, code=None, hint=None):
        self.msg, self.file, self.line, self.col, self.code, self.hint = msg, file, line, col, code, hint

    def render(self):
        return _render("warning", "33", self.code, self.msg, self.file, self.line, self.col, self.hint, None)


def err(msg, node=None, file=None, hint=None):
    line = getattr(node, "line", 0) if node is not None else 0
    col = getattr(node, "col", 0) if node is not None else 0
    raise LichError(msg, file, line, col, hint)
