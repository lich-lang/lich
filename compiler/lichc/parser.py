"""Analizador sintáctico de Lich: convierte tokens en un árbol (AST)."""
from .errors import LichError
from .lexer import Lexer, Interp
from . import nodes as N

ATTRS = ("inline", "noinline", "hot", "cold", "unchecked", "export")
ASSIGN_OPS = {"=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "**="}
CMP_OPS = {"==", "!=", "<", ">", "<=", ">="}
OVERLOADABLE = {"+", "-", "*", "/", "%", "==", "<"}
GENERIC_TYPES = ("List", "Map", "Array", "Ptr")


class Parser:
    def __init__(self, tokens, file):
        self.toks = tokens
        self.p = 0
        self.file = file

    # ---------------------------------------------------------- utilidades
    @property
    def tok(self):
        return self.toks[self.p]

    def look(self, o=1):
        j = min(self.p + o, len(self.toks) - 1)
        return self.toks[j]

    def error(self, msg, tok=None, hint=None):
        t = tok or self.tok
        raise LichError(msg, self.file, t.line, t.col, hint)

    def is_op(self, v, tok=None):
        t = tok or self.tok
        return t.kind == "op" and t.value == v

    def is_kw(self, v, tok=None):
        t = tok or self.tok
        return t.kind == "kw" and t.value == v

    def is_name(self, v=None, tok=None):
        t = tok or self.tok
        return t.kind == "name" and (v is None or t.value == v)

    def next(self):
        t = self.tok
        if t.kind != "eof":
            self.p += 1
        return t

    def accept_op(self, v):
        if self.is_op(v):
            return self.next()
        return None

    def accept_kw(self, v):
        if self.is_kw(v):
            return self.next()
        return None

    def expect_op(self, v, hint=None):
        if not self.is_op(v):
            self.error(f"se esperaba '{v}' pero se encontró {self.describe()}", hint=hint)
        return self.next()

    def expect_kw(self, v):
        if not self.is_kw(v):
            self.error(f"se esperaba '{v}' pero se encontró {self.describe()}")
        return self.next()

    # nombres que la gente intenta usar y son palabras reservadas: una alternativa en español
    _ALTERNATIVAS = {"from": "desde", "in": "dentro", "as": "como", "match": "coincide", "loop": "vuelta",
                     "type": "tipo", "new": "nuevo", "let": "valor", "var": "variable", "struct": "estructura",
                     "enum": "enumeracion", "use": "uso", "and": "y_", "or": "o_", "not": "no_", "fn": "funcion",
                     "defer": "despues", "sizeof": "tamano", "nil": "nada", "true": "cierto", "false": "falso",
                     "break": "romper", "continue": "seguir", "return": "devolver", "for": "para", "while": "mientras",
                     "if": "si", "else": "sino", "elif": "sino_si", "const": "constante"}

    def expect_name(self, what="un nombre"):
        if self.tok.kind != "name":
            if self.tok.kind == "kw":
                alt = self._ALTERNATIVAS.get(self.tok.value, self.tok.value + "_")
                self.error(f"se esperaba {what} pero se encontró '{self.tok.value}', que es una palabra reservada de Lich",
                           hint=f"usa otro nombre, por ejemplo '{alt}'")
            self.error(f"se esperaba {what} pero se encontró {self.describe()}")
        return self.next()

    def expect_newline(self):
        if self.tok.kind == "newline":
            self.next()
            return
        if self.tok.kind in ("eof", "dedent"):
            return
        self.error(f"se esperaba fin de línea pero se encontró {self.describe()}")

    def describe(self, t=None):
        t = t or self.tok
        return {
            "newline": "un salto de línea", "indent": "más indentación", "dedent": "menos indentación",
            "eof": "el final del archivo", "str": "un texto",
        }.get(t.kind, f"'{t.value}'")

    def mk(self, cls, tok, *args):
        return cls(*args, line=tok.line, col=tok.col)

    # ------------------------------------------------------------ módulo
    def parse_module(self):
        decls = []
        while self.tok.kind != "eof":
            if self.tok.kind == "newline":
                self.next()
                continue
            decls.append(self.top_decl())
        return N.Module(decls, self.file)

    def attrs(self):
        """Atributos de control: @inline @noinline @hot @cold @unchecked @export"""
        out = []
        while self.is_op("@"):
            self.next()
            a = self.expect_name("un atributo (inline, noinline, hot, cold, unchecked, export)")
            if a.value not in ATTRS:
                self.error(f"atributo desconocido '@{a.value}'", a, hint="atributos: " + ", ".join("@" + x for x in ATTRS))
            out.append(a.value)
            self.expect_newline()
        return out

    def word_attrs(self):
        """Atributos escritos como palabras antes de fn:  inline fn ...  /  export hot fn ..."""
        out = []
        while self.is_name() and self.tok.value in ATTRS and (
                self.is_kw("fn", self.look()) or (self.look().kind == "name" and self.look().value in ATTRS)):
            out.append(self.next().value)
        return out

    def top_decl(self):
        t = self.tok
        if self.is_name("pub"):
            self.next()
            return self.top_decl()
        if self.is_op("@") or (self.is_name() and self.tok.value in ATTRS and
                               (self.is_kw("fn", self.look()) or self.look().kind == "name" and self.look().value in ATTRS)):
            at = self.attrs() + self.word_attrs()
            if not self.is_kw("fn"):
                self.error("los atributos van justo antes de una función", hint="ejemplo:  inline fn doble(x: int) -> int => x * 2")
            d = self.fn_decl()
            d.attrs = at
            return d
        if self.is_name("class") and self.look().kind == "name":
            return self.struct_decl(False, kind="class")
        if self.is_name("interface") and self.look().kind == "name":
            return self.interface_decl()
        if self.is_name("tweak") and self.look().kind == "name":
            self.next()
            name = self.expect_name().value
            ty = self.type_() if self.accept_op(":") else None
            self.expect_op("=", hint="tweak VELOCIDAD = 300")
            val = self.expr()
            self.expect_newline()
            return self.mk(N.TweakDecl, t, name, ty, val)
        if self.is_name("bench") and self.look().kind == "str":
            self.next()
            s = self.next()
            name = "".join(p for p in s.value if isinstance(p, str))
            return self.mk(N.BenchDecl, t, name, self.block())
        if self.is_kw("fn"):
            return self.fn_decl()
        if self.is_kw("struct"):
            return self.struct_decl(False)
        if self.is_kw("enum"):
            return self.enum_decl()
        if self.is_kw("use"):
            return self.use_decl()
        if self.is_kw("from"):
            return self.from_decl()
        if self.is_kw("const"):
            self.next()
            name = self.expect_name().value
            ty = self.type_() if self.accept_op(":") else None
            self.expect_op("=", hint="las constantes necesitan un valor: const MAX = 10")
            val = self.expr()
            self.expect_newline()
            return self.mk(N.ConstDecl, t, name, ty, val)
        if self.is_kw("let") or self.is_kw("var"):
            mutable = self.next().value == "var"
            name = self.expect_name().value
            ty = self.type_() if self.accept_op(":") else None
            val = self.expr() if self.accept_op("=") else None
            self.expect_newline()
            return self.mk(N.GlobalDecl, t, name, mutable, ty, val)
        if self.is_name("extern"):
            self.next()
            if self.is_kw("fn"):
                return self.fn_decl(extern=True)
            if self.is_kw("struct"):
                return self.struct_decl(True)
            self.error("después de 'extern' se espera 'fn' o 'struct'")
        if self.is_name() and self.tok.value in ("link", "cinclude", "csource") and self.look().kind == "str":
            kw = self.next().value
            s = self.next()
            text = "".join(p for p in s.value if isinstance(p, str))
            self.expect_newline()
            cls = {"link": N.LinkDecl, "cinclude": N.CIncludeDecl, "csource": N.CSourceDecl}[kw]
            return self.mk(cls, t, text)
        if self.is_name("test") and self.look().kind == "str":
            self.next()
            s = self.next()
            name = "".join(p for p in s.value if isinstance(p, str))
            body = self.block()
            return self.mk(N.TestDecl, t, name, body)
        if self.is_name("type") and self.look().kind == "name" and self.is_op("=", self.look(2)):
            self.next()
            name = self.next().value
            self.next()
            ty = self.type_()
            self.expect_newline()
            return self.mk(N.TypeAlias, t, name, ty)
        if self.tok.kind == "indent":
            self.error("indentación inesperada")
        self.error(f"se esperaba una declaración (fn, class, struct, enum, interface, use, const, var...) pero se encontró {self.describe()}",
                   hint="el código suelto debe ir dentro de una función, por ejemplo fn main()")

    def use_decl(self):
        t = self.next()
        path = [self.expect_name("el nombre de un módulo").value]
        while self.accept_op("."):
            path.append(self.expect_name().value)
        alias = None
        if self.accept_kw("as"):
            alias = self.expect_name().value
        self.expect_newline()
        return self.mk(N.UseDecl, t, path, None, alias)

    def from_decl(self):
        t = self.next()
        path = [self.expect_name("el nombre de un módulo").value]
        while self.accept_op("."):
            path.append(self.expect_name().value)
        self.expect_kw("use")
        names = []
        if self.accept_op("*"):
            names = ["*"]
        else:
            names.append(self.expect_name().value)
            while self.accept_op(","):
                names.append(self.expect_name().value)
        self.expect_newline()
        return self.mk(N.UseDecl, t, path, names, None)

    def params(self, lambda_=False):
        self.expect_op("(")
        ps = []
        variadic = False
        seen_default = False
        while not self.is_op(")"):
            if self.accept_op("..."):
                variadic = True
                break
            t = self.expect_name("un parámetro")
            if t.value == "self" and not self.is_op(":"):
                ps.append(self.mk(N.Param, t, "self", None, None))
            elif lambda_ and not self.is_op(":"):
                ps.append(self.mk(N.Param, t, t.value, None, None))
            else:
                self.expect_op(":", hint=f"indica el tipo del parámetro: {t.value}: i32")
                ty = self.type_()
                default = None
                if self.accept_op("="):
                    default = self.expr()
                    seen_default = True
                elif seen_default:
                    self.error(f"el parámetro '{t.value}' necesita un valor por defecto",
                               t, hint="los parámetros con valor por defecto van al final")
                ps.append(self.mk(N.Param, t, t.value, ty, default))
            if not self.accept_op(","):
                break
        self.expect_op(")")
        return ps, variadic

    def fn_decl(self, extern=False, in_struct=False):
        t = self.next()  # fn
        if in_struct and self.tok.kind == "kw" and self.is_op("(", self.look()):
            name = self.next().value
        else:
            name = self.expect_name("el nombre de la función").value
        ps, variadic = self.params()
        ret = self.type_() if self.accept_op("->") else None
        if extern:
            self.expect_newline()
            return self.mk(N.FnDecl, t, name, ps, ret, None, True, variadic, None, None)
        if in_struct and self.tok.kind == "newline" and self.look().kind != "indent":
            # método abstracto (sin cuerpo): las subclases deben implementarlo
            self.next()
            return self.mk(N.FnDecl, t, name, ps, ret, None, False, variadic, None, None, ["abstract"])
        body, ret = self.fn_body(ret)
        return self.mk(N.FnDecl, t, name, ps, ret, body, False, variadic, None, None)

    def fn_body(self, ret):
        """Cuerpo de función: bloque indentado o '=> expresión/sentencia'."""
        if self.is_op("=>"):
            arrow = self.next()
            st = self.simple_stmt()
            if isinstance(st, N.ExprStmt):
                if ret is None:
                    ret = "infer"
                return [N.Return(st.expr, line=arrow.line, col=arrow.col)], ret
            return [st], ret
        return self.block(), ret

    def op_decl(self):
        t = self.next()  # op
        if self.tok.kind != "op" or self.tok.value not in OVERLOADABLE:
            self.error("operador no sobrecargable", hint="se pueden definir: + - * / % == <")
        opv = self.next().value
        ps, _ = self.params()
        ret = self.type_() if self.accept_op("->") else None
        body, ret = self.fn_body(ret)
        return self.mk(N.FnDecl, t, "op" + opv, ps, ret, body, False, False, opv, None)

    def struct_decl(self, extern, kind="struct"):
        t = self.next()
        what = "de la clase" if kind == "class" else "del struct"
        name = self.expect_name(f"el nombre {what}").value
        bases = []
        if kind == "class" and (self.is_name("is") or self.is_name("extends") or self.is_op(":")):
            self.next()
            bases.append(self.type_())
            while self.accept_op(",") or self.is_name("implements") and self.next():
                bases.append(self.type_())
        elif self.is_name("is") or self.is_op(":"):
            self.error("sólo las clases pueden heredar", hint=f"cámbialo a:  class {name} is ...")
        fields, methods = [], []
        if self.tok.kind == "newline":
            self.next()
        if self.tok.kind == "indent":
            self.next()
            while self.tok.kind not in ("dedent", "eof"):
                if self.tok.kind == "newline":
                    self.next()
                    continue
                private = False
                while self.is_name("pub") or self.is_name("private") or self.is_name("priv"):
                    private = self.next().value != "pub"
                at = (self.attrs() if self.is_op("@") else []) + self.word_attrs()
                if self.is_kw("fn"):
                    m = self.fn_decl(in_struct=True)
                    m.attrs = (m.attrs or []) + at
                    m.private = private
                    methods.append(m)
                elif self.is_name("prop") and self.look().kind == "name":
                    # prop area -> f64 => self.ancho * self.alto     (se usa como campo: r.area)
                    pt = self.next()
                    pname = self.expect_name("el nombre de la propiedad").value
                    if self.is_op("("):
                        self.params()
                    self.expect_op("->", hint=f"indica el tipo: prop {pname} -> f64 => ...")
                    ret = self.type_()
                    body, ret = self.fn_body(ret)
                    m = self.mk(N.FnDecl, pt, pname, [self.mk(N.Param, pt, "self", None, None)], ret, body,
                                False, False, None, None, at + ["prop"], private)
                    methods.append(m)
                elif self.is_name("op") and self.look().kind == "op":
                    methods.append(self.op_decl())
                elif self.is_name() and self.tok.value in ("init", "deinit") and self.is_op("(", self.look()):
                    # init(nombre: str)  ==  fn init(self, nombre: str)
                    it = self.next()
                    ps, _ = self.params()
                    ps.insert(0, self.mk(N.Param, it, "self", None, None))
                    if self.is_op("->"):
                        self.error(f"'{it.value}' no devuelve nada", hint="quita el '-> tipo'")
                    body, _ = self.fn_body(None)
                    m = self.mk(N.FnDecl, it, it.value, ps, None, body, False, False, None, None, at, private)
                    methods.append(m)
                else:
                    names = [self.expect_name("un campo o un método (fn)").value]
                    ft = self.toks[self.p - 1]
                    while self.accept_op(","):
                        names.append(self.expect_name("un campo").value)
                    self.expect_op(":", hint="los campos se escriben así: vida: int = 100")
                    ty = self.type_()
                    default = self.expr() if self.accept_op("=") else None
                    self.expect_newline()
                    for n in names:
                        fields.append(N.FieldDecl(n, ty, default, private, line=ft.line, col=ft.col))
            if self.tok.kind == "dedent":
                self.next()
        return self.mk(N.StructDecl, t, name, fields, methods, extern, None, kind, bases)

    def interface_decl(self):
        """interface Forma
               fn area(self) -> f64
               fn nombre(self) -> str
        """
        t = self.next()
        name = self.expect_name("el nombre de la interfaz").value
        self.expect_newline()
        if self.tok.kind != "indent":
            self.error("una interfaz necesita al menos un método indentado debajo",
                       hint="interface Dibujable\n    fn dibujar(self)")
        self.next()
        methods = []
        while self.tok.kind not in ("dedent", "eof"):
            if self.tok.kind == "newline":
                self.next()
                continue
            if not self.is_kw("fn"):
                self.error("una interfaz sólo contiene firmas de métodos: fn nombre(self, ...) -> tipo")
            ft = self.next()
            mname = self.expect_name("el nombre del método").value
            ps, _ = self.params()
            if not ps or ps[0].name != "self" or ps[0].type is not None:
                self.error(f"el método '{mname}' de una interfaz debe empezar por self",
                           ft, hint=f"fn {mname}(self, ...)")
            ret = self.type_() if self.accept_op("->") else None
            if self.is_op("=>") or self.tok.kind == "newline" and self.look().kind == "indent":
                self.error("los métodos de una interfaz no llevan cuerpo; se implementan en cada clase", ft)
            self.expect_newline()
            methods.append(self.mk(N.FnDecl, ft, mname, ps, ret, None, False, False, None, None))
        if self.tok.kind == "dedent":
            self.next()
        return self.mk(N.InterfaceDecl, t, name, methods, None)

    def enum_decl(self):
        t = self.next()
        name = self.expect_name("el nombre del enum").value
        self.expect_newline()
        variants = []
        if self.tok.kind != "indent":
            self.error("un enum necesita al menos una variante en las líneas siguientes (indentadas)")
        self.next()
        while self.tok.kind not in ("dedent", "eof"):
            if self.tok.kind == "newline":
                self.next()
                continue
            while True:
                vt = self.expect_name("una variante")
                val = self.expr() if self.accept_op("=") else None
                variants.append((vt.value, val))
                if not self.accept_op(","):
                    break
                if self.tok.kind == "newline":
                    break
            self.expect_newline()
        if self.tok.kind == "dedent":
            self.next()
        return self.mk(N.EnumDecl, t, name, variants, None)

    # -------------------------------------------------------------- tipos
    def type_(self):
        t = self.tok
        if self.accept_op("*"):
            return self.mk(N.TPtr, t, self.type_())
        if self.accept_op("["):
            elem = self.type_()
            if self.accept_op(";"):
                size = self.expr()
                self.expect_op("]")
                return self.mk(N.TArr, t, elem, size)
            self.expect_op("]")
            return self.mk(N.TList, t, elem)
        if self.accept_op("{"):
            k = self.type_()
            self.expect_op(":")
            v = self.type_()
            self.expect_op("}")
            return self.mk(N.TMap, t, k, v)
        if self.is_kw("fn"):
            self.next()
            self.expect_op("(")
            ps = []
            while not self.is_op(")"):
                ps.append(self.type_())
                if not self.accept_op(","):
                    break
            self.expect_op(")")
            ret = self.type_() if self.accept_op("->") else None
            return self.mk(N.TFn, t, ps, ret)
        if self.tok.kind == "name" and self.tok.value in GENERIC_TYPES and self.is_op("<", self.look()):
            # Tipos escritos sin corchetes ni llaves (fáciles en cualquier teclado):
            # List<int>  Map<str, int>  Array<f32, 4>  Ptr<Nodo>
            g = self.next().value
            self.next()  # <
            a = self.type_()
            if g == "List":
                res = self.mk(N.TList, t, a)
            elif g == "Ptr":
                res = self.mk(N.TPtr, t, a)
            elif g == "Map":
                self.expect_op(",", hint="Map<clave, valor>, por ejemplo Map<str, int>")
                res = self.mk(N.TMap, t, a, self.type_())
            else:  # Array
                self.expect_op(",", hint="Array<tipo, tamaño>, por ejemplo Array<f32, 4>")
                res = self.mk(N.TArr, t, a, self.shift())
            self.close_angle()
            return res
        if self.tok.kind == "name":
            parts = [self.next().value]
            while self.is_op(".") and self.look().kind == "name":
                self.next()
                parts.append(self.next().value)
            return self.mk(N.TName, t, parts)
        if self.is_kw("nil"):
            self.error("'nil' no es un tipo", hint="usa un puntero, por ejemplo *Nodo")
        self.error(f"se esperaba un tipo pero se encontró {self.describe()}")

    def close_angle(self):
        """Cierra un '<' de tipo; parte '>>' en dos (List<List<int>>)."""
        if self.is_op(">"):
            self.next()
            return
        if self.is_op(">>") or self.is_op(">="):
            t = self.tok
            rest = t.value[1:]
            self.toks[self.p] = type(t)("op", rest, t.line, t.col + 1)
            return
        self.error(f"se esperaba '>' para cerrar el tipo pero se encontró {self.describe()}")

    # ---------------------------------------------------------- bloques
    def block(self):
        """Bloque indentado, o una sola sentencia tras '=>'."""
        if self.is_op("=>"):
            self.next()
            return [self.simple_stmt()]
        if self.tok.kind != "newline":
            self.error(f"se esperaba un bloque (salto de línea + indentación) pero se encontró {self.describe()}",
                       hint="para una sola línea usa '=>', por ejemplo: if x > 0 => print(x)")
        self.next()
        if self.tok.kind != "indent":
            self.error("se esperaba un bloque indentado", hint="indenta el contenido 4 espacios más")
        self.next()
        stmts = []
        while self.tok.kind not in ("dedent", "eof"):
            if self.tok.kind == "newline":
                self.next()
                continue
            stmts.append(self.stmt())
        if self.tok.kind == "dedent":
            self.next()
        return stmts

    def stmt(self):
        t = self.tok
        if t.kind == "kw":
            v = t.value
            if v in ("let", "var"):
                self.next()
                name = self.expect_name().value
                ty = self.type_() if self.accept_op(":") else None
                val = self.expr() if self.accept_op("=") else None
                self.expect_newline()
                return self.mk(N.Let, t, name, v == "var", ty, val)
            if v == "if":
                return self.if_stmt()
            if v == "while":
                self.next()
                cond = self.expr()
                return self.mk(N.While, t, cond, self.block())
            if v == "loop":
                self.next()
                return self.mk(N.Loop, t, self.block())
            if v == "for":
                return self.for_stmt()
            if v == "match":
                return self.match_stmt()
            if v == "fn":
                self.error("no se pueden declarar funciones dentro de otras funciones",
                           hint="muévela fuera, o usa una lambda: let f = fn(x: i32) => x * 2")
        if t.kind == "name" and t.value in ("requires", "ensures") and self.look().kind not in ("newline", "eof") and \
                not (self.look().kind == "op" and self.look().value in ("=", "+=", "-=", ".", "(", "[", ",", ":")):
            # contratos:  requires x > 0, "x debe ser positivo"   ·   ensures result >= 0
            self.next()
            cond = self.expr()
            msg = self.expr() if self.accept_op(",") else None
            self.expect_newline()
            return self.mk(N.Contract, t, t.value, cond, msg)
        if t.kind == "name" and t.value in ("every", "after", "repeat", "swap", "auto"):
            v = t.value
            nxt = self.look()
            # si va seguido de = . ( [ ... es un nombre normal (variable o función llamada así)
            starts_expr = nxt.kind not in ("newline", "eof") and not (
                nxt.kind == "op" and nxt.value in ("=", "+=", "-=", "*=", "/=", "%=", ".", ":", ",", ")", "(", "["))
            if v in ("every", "after") and starts_expr:
                self.next()
                interval = self.expr()
                return self.mk(N.Every, t, interval, self.block(), v == "after")
            if v == "repeat" and starts_expr:
                self.next()
                count = self.expr()
                return self.mk(N.Repeat, t, count, self.block())
            if v == "swap" and starts_expr:
                self.next()
                a = self.expr()
                self.expect_op(",", hint="swap a, b")
                b = self.expr()
                self.expect_newline()
                return self.mk(N.Swap, t, a, b)
            if v == "auto" and nxt.kind == "name":
                self.next()
                name = self.expect_name().value
                ty = self.type_() if self.accept_op(":") else None
                self.expect_op("=", hint="auto datos = [1, 2, 3]")
                val = self.expr()
                self.expect_newline()
                return self.mk(N.Let, t, name, True, ty, val, True)
        return self.simple_stmt()

    def simple_stmt(self):
        t = self.tok
        if self.is_kw("return"):
            self.next()
            val = None
            if self.tok.kind not in ("newline", "eof", "dedent"):
                val = self.expr()
            self.expect_newline()
            return self.mk(N.Return, t, val)
        if self.is_kw("break"):
            self.next()
            self.expect_newline()
            return self.mk(N.Break, t)
        if self.is_kw("continue"):
            self.next()
            self.expect_newline()
            return self.mk(N.Continue, t)
        if self.is_kw("defer"):
            self.next()
            return self.mk(N.Defer, t, self.simple_stmt())
        e = self.expr()
        if self.tok.kind == "op" and self.tok.value in ASSIGN_OPS:
            op = self.next().value
            val = self.expr()
            self.expect_newline()
            return self.mk(N.Assign, t, e, op, val)
        if self.is_op("=="):
            pass
        self.expect_newline()
        return self.mk(N.ExprStmt, t, e)

    def if_stmt(self):
        t = self.next()
        branches = [(self.expr(), self.block())]
        other = None
        while True:
            if self.is_kw("elif"):
                self.next()
                branches.append((self.expr(), self.block()))
                continue
            if self.is_kw("else"):
                self.next()
                if self.is_kw("if"):
                    self.error("usa 'elif' en vez de 'else if'")
                other = self.block()
            break
        return self.mk(N.If, t, branches, other)

    def for_stmt(self):
        t = self.next()
        v1 = self.expect_name("la variable del bucle").value
        v2 = None
        if self.accept_op(","):
            v2 = self.expect_name().value
        self.expect_kw("in")
        it = self.range_expr()
        step = None
        if self.is_name("by"):
            self.next()
            step = self.expr()
        return self.mk(N.For, t, v1, v2, it, step, self.block())

    def match_stmt(self):
        t = self.next()
        subject = self.expr()
        self.expect_newline()
        if self.tok.kind != "indent":
            self.error("'match' necesita casos indentados debajo")
        self.next()
        arms = []
        while self.tok.kind not in ("dedent", "eof"):
            if self.tok.kind == "newline":
                self.next()
                continue
            if self.is_name("_") or self.is_kw("else"):
                self.next()
                pats = None
            else:
                pats = [self.range_expr()]
                while self.accept_op(","):
                    pats.append(self.range_expr())
            if not self.is_op("=>"):
                self.error("se esperaba '=>' después del patrón", hint="ejemplo:  1, 2 => print(\"uno o dos\")")
            self.next()
            if self.tok.kind == "newline":
                body = self.block_after_arrow()
            else:
                body = [self.simple_stmt()]
            arms.append((pats, body))
        if self.tok.kind == "dedent":
            self.next()
        return self.mk(N.Match, t, subject, arms)

    def block_after_arrow(self):
        self.next()  # newline
        if self.tok.kind != "indent":
            self.error("se esperaba un bloque indentado después de '=>'")
        self.next()
        stmts = []
        while self.tok.kind not in ("dedent", "eof"):
            if self.tok.kind == "newline":
                self.next()
                continue
            stmts.append(self.stmt())
        if self.tok.kind == "dedent":
            self.next()
        return stmts

    # ------------------------------------------------------ expresiones
    def range_expr(self):
        t = self.tok
        if self.is_op("..") or self.is_op("..="):
            inc = self.next().value == "..="
            end = self.expr()
            return self.mk(N.Range, t, None, end, inc)
        e = self.expr()
        if self.is_op("..") or self.is_op("..="):
            inc = self.next().value == "..="
            end = None
            if not (self.is_op("]") or self.tok.kind == "newline"):
                end = self.expr()
            return self.mk(N.Range, t, e, end, inc)
        return e

    def expr(self):
        t = self.tok
        e = self.pipe()
        if self.is_kw("if") and self.tok.line == t.line:
            self.next()
            cond = self.or_()
            self.expect_kw("else")
            other = self.expr()
            return self.mk(N.IfExpr, t, cond, e, other)
        return e

    def pipe(self):
        """valor |> f(a)  ==  f(valor, a)"""
        e = self.coalesce()
        while self.is_op("|>") or self.is_name("then"):
            t = self.next()
            rhs = self.coalesce()
            if isinstance(rhs, N.Call):
                e = N.Call(rhs.fn, [(None, e)] + list(rhs.args), line=t.line, col=t.col)
            else:
                e = N.Call(rhs, [(None, e)], line=t.line, col=t.col)
        return e

    def coalesce(self):
        """a ?? b: a si tiene valor (no es nil ni texto vacío); si no, b."""
        e = self.or_()
        while self.is_op("??"):
            t = self.next()
            e = self.mk(N.Binary, t, "??", e, self.or_())
        return e

    def or_(self):
        e = self.and_()
        while self.is_kw("or"):
            t = self.next()
            e = self.mk(N.Binary, t, "or", e, self.and_())
        return e

    def and_(self):
        e = self.not_()
        while self.is_kw("and"):
            t = self.next()
            e = self.mk(N.Binary, t, "and", e, self.not_())
        return e

    def not_(self):
        if self.is_kw("not"):
            t = self.next()
            return self.mk(N.Unary, t, "not", self.not_())
        return self.cmp()

    def cmp(self):
        e = self.bor()
        if self.is_name("is") and self.look().kind == "name":
            # obj is Clase   /   obj is not Clase
            t = self.next()
            neg = False
            if self.is_kw("not"):
                self.next()
                neg = True
            chk = self.mk(N.IsCheck, t, e, self.type_())
            return self.mk(N.Unary, t, "not", chk) if neg else chk
        if self.is_name("is") and self.is_kw("not", self.look()):
            t = self.next()
            self.next()
            return self.mk(N.Unary, t, "not", self.mk(N.IsCheck, t, e, self.type_()))
        negated = self.is_kw("not") and self.is_kw("in", self.look())
        if self.is_kw("in") or negated:
            t = self.tok
            if negated:
                self.next()
            self.next()
            r = self.bor()
            if self.is_op("..") or self.is_op("..="):
                inc = self.next().value == "..="
                r = N.Range(r, self.bor(), inc, line=r.line, col=r.col)
            return self.mk(N.Binary, t, "not in" if negated else "in", e, r)
        if self.tok.kind == "op" and self.tok.value in CMP_OPS:
            t = self.next()
            e = self.mk(N.Binary, t, t.value, e, self.bor())
            if self.tok.kind == "op" and self.tok.value in CMP_OPS:
                self.error("las comparaciones no se pueden encadenar", hint="usa 'and': a < b and b < c")
        elif self.is_kw("in") and False:
            pass
        return e

    def _binlevel(self, ops, sub):
        e = sub()
        while self.tok.kind == "op" and self.tok.value in ops:
            t = self.next()
            e = self.mk(N.Binary, t, t.value, e, sub())
        return e

    def bor(self):
        return self._binlevel({"|"}, self.bxor)

    def bxor(self):
        return self._binlevel({"^"}, self.band)

    def band(self):
        return self._binlevel({"&"}, self.shift)

    def shift(self):
        return self._binlevel({"<<", ">>"}, self.add)

    def add(self):
        return self._binlevel({"+", "-"}, self.mul)

    def mul(self):
        return self._binlevel({"*", "/", "%"}, self.cast)

    def cast(self):
        e = self.unary()
        while self.is_kw("as"):
            t = self.next()
            e = self.mk(N.Cast, t, e, self.type_())
        return e

    def unary(self):
        t = self.tok
        if t.kind == "op" and t.value in ("-", "~", "&", "*"):
            self.next()
            return self.mk(N.Unary, t, t.value, self.unary())
        if self.is_op("!"):
            self.error("Lich usa 'not' en lugar de '!'", hint="if not listo")
        return self.power()

    def power(self):
        e = self.postfix()
        if self.is_op("**"):
            t = self.next()
            return self.mk(N.Binary, t, "**", e, self.unary())
        return e

    def postfix(self):
        e = self.primary()
        while True:
            t = self.tok
            if self.is_op("("):
                self.next()
                args = []
                pairs = []
                while not self.is_op(")"):
                    if not args and isinstance(e, N.Name) and e.name == "from_json" and self.is_name() and \
                            self.tok.value in GENERIC_TYPES and self.is_op("<", self.look()):
                        # from_json(List<int>, texto): el primer argumento es un tipo
                        tt = self.tok
                        args.append((None, self.mk(N.TypeExpr, tt, self.type_())))
                    elif self.tok.kind == "name" and self.is_op(":", self.look()):
                        nm = self.next().value
                        self.next()
                        args.append((nm, self.expr()))
                    else:
                        a = self.expr()
                        if self.accept_op("=>"):
                            # map("ana" => 30, "luis" => 25): mapas sin llaves
                            pairs.append((a, self.expr()))
                        else:
                            args.append((None, a))
                    if not self.accept_op(","):
                        break
                    continue
                self.expect_op(")", hint="¿falta una coma entre argumentos?")
                if pairs:
                    if args:
                        self.error("no mezcles 'clave => valor' con otros argumentos", t)
                    args = [("=>", self.mk(N.MapLit, t, pairs))]
                e = self.mk(N.Call, t, e, args)
            elif self.is_op("["):
                self.next()
                idx = self.range_expr()
                self.expect_op("]")
                e = self.mk(N.Index, t, e, idx)
            elif self.is_op("."):
                self.next()
                if self.tok.kind == "int":
                    self.error("acceso por número no soportado")
                nt = self.tok
                if nt.kind not in ("name", "kw"):
                    self.error("se esperaba un nombre después de '.'")
                self.next()
                e = self.mk(N.Field, nt, e, nt.value)
            elif self.is_op("?."):
                # obj?.campo  /  obj?.metodo(args): si obj es nil, no se evalúa (da nil, 0, "" o nada)
                self.next()
                nt = self.expect_name("un campo o método después de '?.'")
                args = None
                if self.is_op("("):
                    self.next()
                    args = []
                    while not self.is_op(")"):
                        if self.tok.kind == "name" and self.is_op(":", self.look()):
                            nm = self.next().value
                            self.next()
                            args.append((nm, self.expr()))
                        else:
                            args.append((None, self.expr()))
                        if not self.accept_op(","):
                            break
                    self.expect_op(")")
                e = self.mk(N.SafeNav, nt, e, nt.value, args)
            else:
                return e

    def primary(self):
        t = self.tok
        k = t.kind
        if k == "int":
            self.next()
            return self.mk(N.Int, t, t.value)
        if k == "float":
            self.next()
            return self.mk(N.Float, t, t.value)
        if k == "str":
            self.next()
            return self.string(t)
        if k == "name":
            self.next()
            return self.mk(N.Name, t, t.value)
        if k == "kw":
            v = t.value
            if v in ("true", "false"):
                self.next()
                return self.mk(N.Bool, t, v == "true")
            if v == "nil":
                self.next()
                return self.mk(N.Nil, t)
            if v == "fn":
                self.next()
                ps, _ = self.params(lambda_=True)
                ret = self.type_() if self.accept_op("->") else None
                self.expect_op("=>", hint="las lambdas son de una expresión: fn(x: i32) => x * 2")
                body = self.expr()
                return self.mk(N.Lambda, t, ps, ret, body)
            if v == "new":
                self.next()
                ty = self.type_()
                args = []
                if self.accept_op("("):
                    while not self.is_op(")"):
                        if self.tok.kind == "name" and self.is_op(":", self.look()):
                            nm = self.next().value
                            self.next()
                            args.append((nm, self.expr()))
                        else:
                            args.append((None, self.expr()))
                        if not self.accept_op(","):
                            break
                    self.expect_op(")")
                return self.mk(N.New, t, ty, args)
            if v == "sizeof":
                self.next()
                self.expect_op("(")
                ty = self.type_()
                self.expect_op(")")
                return self.mk(N.Sizeof, t, ty)
        if k == "op":
            v = t.value
            if v == "(":
                self.next()
                e = self.expr()
                self.expect_op(")")
                return e
            if v == "[":
                self.next()
                items = []
                while not self.is_op("]"):
                    items.append(self.expr())
                    if not self.accept_op(","):
                        break
                self.expect_op("]")
                return self.mk(N.ListLit, t, items)
            if v == "{":
                self.next()
                pairs = []
                while not self.is_op("}"):
                    key = self.expr()
                    self.expect_op(":")
                    pairs.append((key, self.expr()))
                    if not self.accept_op(","):
                        break
                self.expect_op("}")
                return self.mk(N.MapLit, t, pairs)
            if v == ".":
                self.next()
                n = self.expect_name("el nombre de una variante")
                return self.mk(N.EnumShort, t, n.value)
        self.error(f"se esperaba una expresión pero se encontró {self.describe()}")

    def string(self, t):
        parts = []
        for p in t.value:
            if isinstance(p, Interp) and getattr(p, "dotted", False):
                # "$jugador.vida" / "$archivo.txt": los puntos se resuelven al compilar (campo o texto)
                names = p.src.split(".")
                parts.append((N.DollarPath(names[0], names[1:], line=p.line, col=p.col), None))
            elif isinstance(p, Interp):
                lx = Lexer(p.src, self.file)
                lx.line, lx.col = p.line, p.col
                sub = Parser(lx.tokenize(), self.file)
                e = sub.expr()
                if sub.tok.kind not in ("newline", "eof"):
                    sub.error("expresión inválida dentro de la interpolación")
                parts.append((e, p.spec))
            else:
                parts.append(p)
        return self.mk(N.Str, t, parts)


def parse_source(src, file):
    toks = Lexer(src, file).tokenize()
    return Parser(toks, file).parse_module()
