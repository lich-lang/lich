"""Analizador léxico de Lich: convierte el texto fuente en tokens.

Lich usa indentación (como Python) para delimitar bloques: el lexer
genera tokens INDENT / DEDENT / NEWLINE automáticamente.
"""
from .errors import LichError

KEYWORDS = {
    "fn", "let", "var", "const", "struct", "enum", "if", "elif", "else", "while",
    "for", "in", "loop", "break", "continue", "return", "match", "use", "from",
    "as", "and", "or", "not", "true", "false", "nil", "defer", "new", "sizeof",
}

OPERATORS = [
    "..=", "**=", "<<=", ">>=", "...", "|>", "??", "?.",
    "..", "->", "=>", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "%=",
    "&=", "|=", "^=", "<<", ">>", "**",
    "+", "-", "*", "/", "%", "=", "<", ">", "(", ")", "[", "]", "{", "}",
    ",", ".", ":", ";", "&", "|", "^", "~", "?", "@", "!",
]

# Si una línea termina en uno de estos operadores, la expresión continúa en la siguiente.
CONTINUES = {"+", "-", "*", "/", "%", "**", "==", "!=", "<=", ">=", "&", "|", "^",
             "=", "+=", "-=", "*=", "/=", "%=", "??", "|>", ","}


# Unidades en literales numéricos (función única de Lich).
# Tiempo -> segundos (decimal) · ángulos -> radianes · % -> fracción · tamaños -> bytes (entero)
UNITS = {
    "ms": (0.001, "float"), "min": (60.0, "float"), "s": (1.0, "float"), "h": (3600.0, "float"),
    "deg": (3.141592653589793 / 180.0, "float"), "rad": (1.0, "float"), "%": (0.01, "float"),
    "kb": (1024, "int"), "mb": (1024 ** 2, "int"), "gb": (1024 ** 3, "int"),
}
UNITS = dict(sorted(UNITS.items(), key=lambda kv: -len(kv[0])))


class Token:
    __slots__ = ("kind", "value", "line", "col")

    def __init__(self, kind, value, line, col):
        self.kind = kind      # name kw int float str op newline indent dedent eof
        self.value = value
        self.line = line
        self.col = col

    def __repr__(self):
        return f"Token({self.kind}, {self.value!r}, {self.line}:{self.col})"


class Interp:
    """Un trozo `{expresión:formato}` dentro de un texto. dotted: viene de `$a.b.c`."""
    __slots__ = ("src", "line", "col", "spec", "dotted")

    def __init__(self, src, line, col, spec, dotted=False):
        self.src = src
        self.line = line
        self.col = col
        self.spec = spec
        self.dotted = dotted

    def __repr__(self):
        return "{" + self.src + (":" + self.spec if self.spec else "") + "}"


def _chain_at(src, j):
    """¿En j empieza «.nombre(»? (una línea que continúa una cadena de métodos)"""
    if j + 1 >= len(src) or src[j] != "." or not (src[j + 1].isalpha() or src[j + 1] == "_"):
        return False
    k = j + 1
    while k < len(src) and (src[k].isalnum() or src[k] == "_" or ord(src[k]) > 127):
        k += 1
    return k < len(src) and src[k] == "("


class Lexer:
    def __init__(self, src, file):
        self.src = src.replace("\r\n", "\n").replace("\r", "\n")
        if self.src.startswith("﻿"):
            self.src = self.src[1:]
        self.file = file
        self.i = 0
        self.line = 1
        self.col = 1
        self.toks = []

    def error(self, msg, line=None, col=None, hint=None):
        raise LichError(msg, self.file, line or self.line, col or self.col, hint)

    def peek(self, o=0):
        j = self.i + o
        return self.src[j] if j < len(self.src) else ""

    def adv(self, n=1):
        for _ in range(n):
            if self.i < len(self.src):
                if self.src[self.i] == "\n":
                    self.line += 1
                    self.col = 1
                else:
                    self.col += 1
                self.i += 1

    def emit(self, kind, value, line, col):
        self.toks.append(Token(kind, value, line, col))

    def tokenize(self):
        indents = [0]
        depth = 0
        at_start = True
        src = self.src
        while self.i < len(src):
            if at_start and depth == 0:
                # medir la indentación de la nueva línea lógica
                width = 0
                j = self.i
                while j < len(src) and src[j] in " \t":
                    width += 4 if src[j] == "\t" else 1
                    j += 1
                if j >= len(src) or src[j] == "\n" or src[j] == "#" or src.startswith("//", j):
                    # línea vacía o sólo comentario
                    while self.i < len(src) and src[self.i] != "\n":
                        self.adv()
                    self.adv()
                    continue
                if self.toks and self.toks[-1].kind == "newline" and _chain_at(src, j):
                    # cadena de métodos en varias líneas:
                    #     texto.replace("a", "b")
                    #         .upper()            <- continúa la expresión anterior
                    self.toks.pop()
                    self.adv(j - self.i)
                    at_start = False
                    continue
                self.adv(j - self.i)
                if width > indents[-1]:
                    indents.append(width)
                    self.emit("indent", width, self.line, 1)
                else:
                    while width < indents[-1]:
                        indents.pop()
                        self.emit("dedent", width, self.line, 1)
                    if width != indents[-1]:
                        self.error("indentación inconsistente",
                                   hint="usa siempre múltiplos de 4 espacios para cada nivel")
                at_start = False
                continue
            ch = src[self.i]
            if ch == "\n" and depth == 0 and self.toks and (
                    (self.toks[-1].kind == "op" and self.toks[-1].value in CONTINUES) or
                    (self.toks[-1].kind == "kw" and self.toks[-1].value in ("and", "or", "in"))):
                # la línea termina en un operador: la expresión sigue en la línea siguiente
                self.adv()
                continue
            if ch == "\n":
                if depth == 0 and self.toks and self.toks[-1].kind not in ("newline", "indent", "dedent"):
                    self.emit("newline", None, self.line, self.col)
                self.adv()
                at_start = depth == 0   # dentro de ( [ { las líneas continúan
                continue
            if ch in " \t":
                self.adv()
                continue
            if ch == "#" or (ch == "/" and self.peek(1) == "/"):
                # comentarios:  # así   o   // así (más fácil en teclados latinos)
                while self.i < len(src) and src[self.i] != "\n":
                    self.adv()
                continue
            if ch == "\\" and self.peek(1) == "\n":
                self.adv(2)
                continue
            line, col = self.line, self.col
            if ch.isdigit():
                self.number(line, col)
                continue
            if ch == "r" and self.peek(1) == '"':
                self.adv()
                self.string(line, col, raw=True)
                continue
            if ch.isalpha() or ch == "_" or ord(ch) > 127:
                j = self.i
                while j < len(src) and (src[j].isalnum() or src[j] == "_" or ord(src[j]) > 127):
                    j += 1
                word = src[self.i:j]
                self.adv(j - self.i)
                self.emit("kw" if word in KEYWORDS else "name", word, line, col)
                continue
            if ch == '"':
                self.string(line, col, raw=False)
                continue
            if ch == "'":
                self.char(line, col)
                continue
            for op in OPERATORS:
                if src.startswith(op, self.i):
                    self.adv(len(op))
                    if op in "([{":
                        depth += 1
                    elif op in ")]}":
                        depth = max(0, depth - 1)
                    self.emit("op", op, line, col)
                    break
            else:
                self.error(f"carácter inesperado {ch!r}")
        if self.toks and self.toks[-1].kind not in ("newline", "indent", "dedent"):
            self.emit("newline", None, self.line, self.col)
        while len(indents) > 1:
            indents.pop()
            self.emit("dedent", 0, self.line, 1)
        self.emit("eof", None, self.line, self.col)
        return self.toks

    def number(self, line, col):
        src = self.src
        j = self.i
        if src.startswith(("0x", "0X"), j):
            j += 2
            while j < len(src) and (src[j] in "0123456789abcdefABCDEF_"):
                j += 1
            text = src[self.i:j]
            self.adv(j - self.i)
            self.emit("int", int(text.replace("_", ""), 16), line, col)
            return
        if src.startswith(("0b", "0B"), j):
            j += 2
            while j < len(src) and src[j] in "01_":
                j += 1
            text = src[self.i + 2:j]
            self.adv(j - self.i)
            self.emit("int", int(text.replace("_", ""), 2), line, col)
            return
        if src.startswith(("0o", "0O"), j):
            j += 2
            while j < len(src) and src[j] in "01234567_":
                j += 1
            text = src[self.i + 2:j]
            self.adv(j - self.i)
            self.emit("int", int(text.replace("_", ""), 8), line, col)
            return
        while j < len(src) and (src[j].isdigit() or src[j] == "_"):
            j += 1
        is_float = False
        if j < len(src) and src[j] == "." and j + 1 < len(src) and src[j + 1].isdigit():
            is_float = True
            j += 1
            while j < len(src) and (src[j].isdigit() or src[j] == "_"):
                j += 1
        if j < len(src) and src[j] in "eE":
            k = j + 1
            if k < len(src) and src[k] in "+-":
                k += 1
            if k < len(src) and src[k].isdigit():
                is_float = True
                j = k
                while j < len(src) and src[j].isdigit():
                    j += 1
        text = src[self.i:j].replace("_", "")
        # literales con unidades: 2s 500ms 1.5min 2h 90deg 50% 4kb 2mb 1gb
        unit = None
        for u in UNITS:
            if src.startswith(u, j):
                after = src[j + len(u)] if j + len(u) < len(src) else ""
                if u == "%":
                    if after and (after.isalnum() or after in "_(\"'"):
                        continue
                elif after and (after.isalnum() or after == "_"):
                    continue
                unit = u
                break
        if unit:
            j += len(unit)
        self.adv(j - self.i)
        if unit:
            factor, kind = UNITS[unit]
            value = float(text) * factor
            if kind == "int":
                self.emit("int", int(value), line, col)
            else:
                self.emit("float", value, line, col)
            return
        if is_float:
            self.emit("float", float(text), line, col)
        else:
            self.emit("int", int(text), line, col)

    ESC = {"n": "\n", "t": "\t", "r": "\r", "0": "\0", "\\": "\\", '"': '"', "'": "'",
           "{": "{", "}": "}", "e": "\x1b", "a": "\a", "b": "\b", "$": "$"}

    def escape(self):
        # self.i está en la barra invertida
        self.adv()
        e = self.peek()
        if e in self.ESC:
            self.adv()
            return self.ESC[e]
        if e == "x":
            h = self.src[self.i + 1:self.i + 3]
            self.adv(3)
            try:
                return chr(int(h, 16))
            except ValueError:
                self.error("escape \\x inválido")
        if e == "u" and self.peek(1) == "{":
            end = self.src.find("}", self.i)
            h = self.src[self.i + 2:end]
            self.adv(end - self.i + 1)
            try:
                return chr(int(h, 16))
            except ValueError:
                self.error("escape \\u{...} inválido")
        self.error(f"secuencia de escape desconocida '\\{e}'")

    def char(self, line, col):
        self.adv()
        if self.peek() == "\\":
            v = self.escape()
        else:
            v = self.peek()
            self.adv()
        if self.peek() != "'":
            self.error("literal de carácter sin cerrar", line, col, hint="los caracteres van entre comillas simples: 'a'")
        self.adv()
        b = v.encode("utf-8")
        if len(b) != 1:
            self.error("un literal de carácter debe ser un solo byte (ASCII)", line, col)
        self.emit("int", b[0], line, col)

    def string(self, line, col, raw):
        triple = self.src.startswith('"""', self.i)
        self.adv(3 if triple else 1)
        parts = []
        buf = []
        open_lit = 0   # llaves literales abiertas con {{ (para emparejar con }})
        while True:
            if self.i >= len(self.src):
                self.error("texto sin cerrar", line, col, hint='cierra el texto con "')
            ch = self.peek()
            if triple and self.src.startswith('"""', self.i):
                self.adv(3)
                break
            if not triple and ch == '"':
                self.adv()
                break
            if not triple and ch == "\n":
                self.error("texto sin cerrar antes del fin de línea", line, col,
                           hint='usa """ triple comilla """ para textos de varias líneas')
            if ch == "\\" and not raw:
                buf.append(self.escape())
                continue
            if ch == "{" and not raw:
                if self.peek(1) == "{":
                    buf.append("{")
                    self.adv(2)
                    open_lit += 1
                    continue
                nxt = self.peek(1)
                # sólo interpola si lo que sigue parece una expresión: {x} {f()} {(a+b)} {-x} {3*n}
                # así JSON ("{\"a\": 1}") y CSS ("body { color: red }") se escriben tal cual
                if not (nxt.isalnum() or nxt in "_([-'.!\"" or (nxt and ord(nxt) > 127)) or \
                        (nxt == '"' and not self._interp_closes()):
                    buf.append("{")
                    self.adv()
                    continue
                if buf:
                    parts.append("".join(buf))
                    buf = []
                parts.append(self.interp())
                continue
            if ch == "$" and not raw:
                # $nombre, $jugador.vida y $(expresión): interpolación sin llaves
                nxt = self.peek(1)
                if nxt.isalpha() or nxt == "_" or nxt == "(" or (nxt and ord(nxt) > 127):
                    if buf:
                        parts.append("".join(buf))
                        buf = []
                    parts.append(self.dollar())
                    continue
            if ch == "}" and not raw and self.peek(1) == "}" and open_lit > 0:
                buf.append("}")
                self.adv(2)
                open_lit -= 1
                continue
            buf.append(ch)
            self.adv()
        if buf:
            parts.append("".join(buf))
        if triple:
            parts = _dedent_parts(parts)
        self.emit("str", parts, line, col)

    def _interp_closes(self):
        """¿La interpolación que empieza en self.i ('{') se cierra con '}' en esta línea? ("{" a secas no)
        Si dentro sólo hay un texto entre comillas ({"..."}), no es interpolación: así
        "{" + x + "}" son dos textos con una llave cada uno, como se espera."""
        j = self.i + 1
        depth = 0
        src = self.src
        while j < len(src) and src[j] != "\n":
            ch = src[j]
            if ch == '"':
                inicio = j
                j += 1
                while j < len(src) and src[j] != '"' and src[j] != "\n":
                    j += 2 if src[j] == "\\" else 1
                if j >= len(src) or src[j] == "\n":
                    return False
                if inicio == self.i + 1 and depth == 0 and j + 1 < len(src) and src[j + 1] == "}":
                    return False
            elif ch in "([{":
                depth += 1
            elif ch in ")]}":
                if depth == 0:
                    return ch == "}"
                depth -= 1
            j += 1
        return False

    def dollar(self):
        self.adv()  # $
        line, col = self.line, self.col
        if self.peek() == "(":
            self.adv()
            start = self.i
            depth = 0
            while True:
                if self.i >= len(self.src) or self.peek() == "\n":
                    self.error("interpolación '$(' sin cerrar", line, col, hint="cierra con ')'")
                ch = self.peek()
                if ch == "(":
                    depth += 1
                elif ch == ")":
                    if depth == 0:
                        break
                    depth -= 1
                elif ch == '"':
                    self.adv()
                    while self.i < len(self.src) and self.peek() != '"':
                        if self.peek() == "\\":
                            self.adv()
                        self.adv()
                self.adv()
            src = self.src[start:self.i]
            self.adv()  # )
            if not src.strip():
                self.error("interpolación vacía '$()'", line, col)
            return Interp(src, line, col, None)
        start = self.i
        while True:
            while self.i < len(self.src) and (self.peek().isalnum() or self.peek() == "_" or ord(self.peek()) > 127):
                self.adv()
            # $jugador.vida: sigue el punto sólo si después hay un nombre
            nx = self.peek(1)
            if self.peek() == "." and (nx.isalpha() or nx == "_"):
                self.adv()
                continue
            break
        src = self.src[start:self.i]
        return Interp(src, line, col, None, dotted="." in src)

    def interp(self):
        self.adv()  # {
        line, col = self.line, self.col
        start = self.i
        depth = 0
        spec_at = None
        escaped = False
        while True:
            if self.i >= len(self.src) or self.peek() == "\n":
                self.error("interpolación '{' sin cerrar", line, col, hint="escribe {{ para un '{' literal")
            ch = self.peek()
            if ch == "\\" and self.peek(1) == '"':
                # "{f(\"x\")}": comillas escapadas dentro de la interpolación
                escaped = True
                self.adv(2)
                while self.i < len(self.src) and not (self.peek() == "\\" and self.peek(1) == '"'):
                    if self.peek() == "\n":
                        break
                    self.adv()
                self.adv(2)
                continue
            if ch in "([{":
                depth += 1
            elif ch in ")]}":
                if depth == 0 and ch == "}":
                    break
                depth -= 1
            elif ch == '"':
                self.adv()
                while self.i < len(self.src) and self.peek() != '"':
                    if self.peek() == "\\":
                        self.adv()
                    self.adv()
            elif ch == ":" and depth == 0 and spec_at is None:
                spec_at = self.i
            self.adv()
        end = self.i
        self.adv()  # }
        if spec_at is not None:
            src = self.src[start:spec_at]
            spec = self.src[spec_at + 1:end].strip()
        else:
            src = self.src[start:end]
            spec = None
        if escaped:
            src = src.replace('\\"', '"')
        if not src.strip():
            self.error("interpolación vacía '{}'", line, col, hint="escribe {{}} para llaves literales")
        return Interp(src, line, col, spec)


def _dedent_parts(parts):
    """Quita el salto inicial y la indentación común de un texto triple."""
    if parts and isinstance(parts[0], str) and parts[0].startswith("\n"):
        parts[0] = parts[0][1:]
    text_only = "".join(p if isinstance(p, str) else "X" for p in parts)
    lines = text_only.split("\n")
    widths = [len(l) - len(l.lstrip(" ")) for l in lines if l.strip()]
    cut = min(widths) if widths else 0
    if parts and isinstance(parts[-1], str):
        # quitar la última línea si sólo tiene espacios (la del cierre)
        last = parts[-1]
        k = last.rfind("\n")
        if k >= 0 and not last[k + 1:].strip():
            parts[-1] = last[:k + 1]
    if cut == 0:
        return [p for p in parts if p != ""]
    out = []
    at_line_start = True
    for p in parts:
        if isinstance(p, str):
            segs = p.split("\n")
            res = []
            for idx, s in enumerate(segs):
                if idx > 0:
                    at_line_start = True
                if at_line_start and s:
                    n = 0
                    while n < cut and n < len(s) and s[n] == " ":
                        n += 1
                    s = s[n:]
                if s:
                    at_line_start = False
                res.append(s)
            out.append("\n".join(res))
        else:
            out.append(p)
            at_line_start = False
    return [p for p in out if p != ""]
