"""Comprobador de tipos + generador de código C para Lich.

Recorre el AST de todos los módulos, verifica los tipos y produce un único
archivo C11 que luego compila GCC/Clang. Todo el programa queda en una sola
unidad de traducción, lo que permite al compilador de C optimizar a fondo.
"""
import difflib
import os

from . import nodes as N
from . import ltypes as T
from .errors import LichError, MultiError, Warning_
from .parser import parse_source

C_KEYWORDS = {
    "auto", "break", "case", "char", "const", "continue", "default", "do", "double", "else", "enum",
    "extern", "float", "for", "goto", "if", "inline", "int", "long", "register", "restrict", "return",
    "short", "signed", "sizeof", "static", "struct", "switch", "typedef", "union", "unsigned", "void",
    "volatile", "while", "bool", "true", "false", "main", "errno", "stdin", "stdout", "stderr", "NULL",
}
BUILTINS = {"print", "write", "eprint", "assert", "assert_eq", "panic", "min", "max", "abs", "clamp", "free", "len", "chr",
            "todo", "dbg", "list", "map", "to_json", "from_json", "embed"}
SORT_KIND = {"i64": 1, "u64": 2, "f64": 3, "str": 4, "i32": 5, "f32": 6, "u8": 7, "i8": 8, "i16": 9,
             "u16": 10, "u32": 11}


# ------------------------------------------------------------------ símbolos
class ModInfo:
    def __init__(self, name, cname, path, ast, is_std):
        self.name = name
        self.cname = cname
        self.path = path
        self.ast = ast
        self.is_std = is_std
        self.scope = {}          # nombre -> (tipo_símbolo, info)
        self.uses = []
        self.has_cinclude = False


class StructInfo:
    def __init__(self, name, cname, mod, node):
        self.name = name
        self.cname = cname
        self.mod = mod
        self.node = node
        self.fields = []         # (nombre, tipo, default_expr, cname)
        self.methods = {}
        self.is_extern = node.is_extern
        self.resolved = False
        # ---- clases (POO) ----
        self.is_class = getattr(node, "kind", None) == "class"
        self.parent = None       # StructInfo de la clase padre
        self.ifaces = []         # interfaces declaradas (IfaceInfo)
        self.children = []       # subclases directas
        self.slots = None        # nombres de métodos en la vtable (en orden)
        self.field_owner = {}    # campo -> (StructInfo que lo declara, privado)


class IfaceInfo:
    def __init__(self, name, cname, mod, node, ident):
        self.name = name
        self.cname = cname
        self.mod = mod
        self.node = node
        self.id = ident
        self.methods = None      # [(nombre, [(param, tipo)], ret)]


class EnumInfo:
    def __init__(self, name, cname, mod, node):
        self.name = name
        self.cname = cname
        self.mod = mod
        self.node = node
        self.variants = []       # (nombre, valor)


class FnInfo:
    def __init__(self, name, cname, mod, node, owner=None):
        self.name = name
        self.cname = cname
        self.mod = mod
        self.node = node
        self.owner = owner       # StructInfo si es método
        self.params = []         # (nombre, tipo)
        self.ret = None
        self.has_self = False
        self.variadic = node.variadic if node else False
        self.is_extern = node.is_extern if node else False
        self.resolving = False
        self.defaults = []       # expresión por defecto (o None) por parámetro

    def ftype(self):
        ps = [t for _, t in self.params]
        return T.fn(ps, self.ret, self.variadic)


class VarInfo:
    def __init__(self, name, cname, typ, mutable, kind="local", borrowed=False):
        self.name = name
        self.cname = cname
        self.type = typ
        self.mutable = mutable
        self.kind = kind         # local | global | const
        self.borrowed = borrowed
        self.node = None
        self.mod = None
        self.const_value = None
        self.used = False


class Cleanup(list):
    """Líneas C a ejecutar al salir de un bloque; `tag` = variable a la que pertenecen."""
    tag = None


class Scope:
    def __init__(self, is_loop=False):
        self.vars = {}
        self.cleanups = []       # listas de líneas C
        self.is_loop = is_loop


class FnCtx:
    def __init__(self, ret, name):
        self.ret = ret
        self.name = name
        self.scopes = []
        self.names = {}
        self.mark = False
        self.loop_alloc = [True]
        self.ensures = []


def has_loop(stmts):
    for s in stmts or []:
        if isinstance(s, (N.While, N.Loop, N.For)):
            return True
        if isinstance(s, N.If):
            if any(has_loop(b) for _, b in s.branches) or has_loop(s.other):
                return True
        if isinstance(s, N.Match):
            if any(has_loop(b) for _, b in s.arms):
                return True
    return False


def may_alloc_temp(obj):
    """¿Puede este código crear textos temporales? (llamadas, interpolación, concatenación)."""
    if isinstance(obj, (list, tuple)):
        return any(may_alloc_temp(x) for x in obj)
    if isinstance(obj, N.Node):
        if isinstance(obj, (N.Call, N.New, N.Lambda)):
            return True
        if isinstance(obj, N.Str) and any(not isinstance(p, str) for p in obj.parts):
            return True
        if isinstance(obj, N.Binary) and obj.op in ("+", "*"):
            if may_alloc_temp(obj.left) or may_alloc_temp(obj.right):
                return True
            return isinstance(obj.left, (N.Name, N.Field, N.Index, N.Str)) and \
                isinstance(obj.right, (N.Name, N.Field, N.Index, N.Str)) and obj.op == "+" and \
                (isinstance(obj.left, N.Str) or isinstance(obj.right, N.Str))
        if isinstance(obj, N.Assign) and obj.op == "+=":
            return isinstance(obj.value, N.Str) or may_alloc_temp(obj.value)
        if isinstance(obj, N.Index) and isinstance(obj.index, N.Range):
            return True
        if isinstance(obj, N.Field) and obj.name in ("to_str",):
            return True
        return any(may_alloc_temp(getattr(obj, f)) for f in obj._fields)
    return False


_PARSER_STAMP = None


def cached_parse(src, path):
    """Analiza un archivo usando una caché en disco (~/.lich/cache/ast).

    La clave incluye el contenido y la versión del lexer/parser, así que nunca
    se usa un árbol desactualizado. Ahorra el ~50 % del tiempo de `lich check`.
    """
    import hashlib
    import pickle
    global _PARSER_STAMP
    if _PARSER_STAMP is None:
        here = os.path.dirname(os.path.abspath(__file__))
        _PARSER_STAMP = "".join(str(os.path.getmtime(os.path.join(here, f)))
                                for f in ("lexer.py", "parser.py", "nodes.py"))
    key = hashlib.sha1((_PARSER_STAMP + path + "\0" + src).encode("utf-8")).hexdigest()
    cdir = os.path.join(os.path.expanduser("~"), ".lich", "cache", "ast")
    cfile = os.path.join(cdir, key + ".pickle")
    try:
        with open(cfile, "rb") as f:
            return pickle.load(f)
    except Exception:
        pass
    ast = parse_source(src, path)
    try:
        os.makedirs(cdir, exist_ok=True)
        tmp = cfile + f".{os.getpid()}.tmp"
        with open(tmp, "wb") as f:
            pickle.dump(ast, f, protocol=pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, cfile)
    except Exception:
        pass
    return ast


def c_string(s):
    """Literal de C seguro para cualquier texto UTF-8."""
    out = []
    for b in s.encode("utf-8"):
        ch = chr(b)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "?":
            out.append("\\?")
        elif 32 <= b < 127:
            out.append(ch)
        else:
            out.append("\\%03o" % b)
    return '"' + "".join(out) + '"'


class Compiler:
    def __init__(self, entry, std_dir, search_dirs=(), test_mode=False):
        self.entry = os.path.abspath(entry)
        self.std_dir = os.path.abspath(std_dir)
        self.search_dirs = [os.path.abspath(d) for d in search_dirs]
        self.test_mode = test_mode
        self.modules = {}
        self.order = []
        self.cnames = set()
        self.links = []
        self.cincludes = []
        self.embeds = []          # bytes de los archivos incrustados con embed("ruta")
        self.embed_ids = {}
        self.csources = []
        self.prop_nodes = set()   # id() de los nodos Field que son propiedades calculadas
        self.warnings = []
        self.mod = None
        self.fn = None
        self.out = None
        self.ind = 0
        self.fn_typedefs = {}
        self.arr_types = {}
        self.fmt_names = {}
        self.fmt_queue = []
        self.fmt_bodies = []
        self.lambdas = []
        self.protos = []
        self.bodies = []
        self.init_lines = []
        self.tests = []
        self.uid = 0
        self.structs = []
        self.enums = []
        self.globals = []
        self._warned = set()
        self.trace = True
        self.tweak_count = 0
        self.benches = []
        self.bench_mode = False
        self.lib_mode = False
        self.exports = []
        self.bench_fns = []
        self.auto_memory = False
        self.ifaces = []
        self.cur_owner = None
        self.vthunks = {}
        self.class_news = {}
        self.class_tables = []

    # ============================================================ errores
    def error(self, msg, node=None, hint=None):
        file = self.mod.path if self.mod else None
        raise LichError(msg, file, getattr(node, "line", 0), getattr(node, "col", 0), hint)

    def warn(self, msg, node=None, code=None, hint=None):
        if self.mod is not None and self.mod.is_std:
            return
        file = self.mod.path if self.mod else None
        key = (file, getattr(node, "line", 0), msg)
        if key in self._warned:
            return
        self._warned.add(key)
        self.warnings.append(Warning_(msg, file, getattr(node, "line", 0), getattr(node, "col", 0), code, hint))

    def suggest(self, name, candidates):
        m = difflib.get_close_matches(name, list(candidates), n=1, cutoff=0.6)
        return f"¿quisiste decir '{m[0]}'?" if m else None

    def new_id(self, base="t"):
        self.uid += 1
        return f"_{base}{self.uid}"

    # ============================================================ módulos
    def resolve_module_path(self, parts, from_mod):
        rel = os.path.join(*parts)
        bases = []
        if from_mod is not None:
            bases.append(os.path.dirname(from_mod.path))
        bases.append(os.path.dirname(self.entry))
        bases += self.search_dirs
        bases.append(self.std_dir)
        for b in bases:
            for cand in (os.path.join(b, rel + ".lich"), os.path.join(b, rel, "mod.lich"),
                         os.path.join(b, rel, parts[-1] + ".lich")):
                if os.path.isfile(cand):
                    return os.path.abspath(cand)
        return None

    def load(self, path, name, from_node=None):
        key = os.path.normcase(path)
        if key in self.modules:
            return self.modules[key]
        try:
            with open(path, encoding="utf-8") as f:
                src = f.read()
        except OSError as e:
            raise LichError(f"no se pudo leer {path}: {e}")
        ast = cached_parse(src, path)
        cname = "".join(ch if ch.isalnum() else "_" for ch in name)
        base = cname
        n = 1
        while cname in self.cnames:
            n += 1
            cname = f"{base}{n}"
        self.cnames.add(cname)
        is_std = os.path.normcase(path).startswith(os.path.normcase(self.std_dir))
        m = ModInfo(name, cname, path, ast, is_std)
        self.modules[key] = m
        for d in ast.decls:
            if isinstance(d, N.UseDecl):
                p = self.resolve_module_path(d.path, m)
                if p is None:
                    self.mod = m
                    self.error(f"no se encontró el módulo '{'.'.join(d.path)}'", d,
                               hint="los módulos se buscan junto al archivo, en packages/ y en la librería estándar")
                dep = self.load(p, "_".join(d.path), d)
                m.uses.append((d, dep))
        self.order.append(m)  # post-orden: dependencias primero
        return m

    # ============================================================ fase 1: nombres
    def declare(self, m):
        self.mod = m
        sc = m.scope
        m.has_cinclude = any(isinstance(d, N.CIncludeDecl) for d in m.ast.decls)
        for d in m.ast.decls:
            if isinstance(d, N.StructDecl):
                self.check_dup(m, d.name, d)
                cname = d.name if d.is_extern else f"{m.cname}__{d.name}"
                info = StructInfo(d.name, cname, m, d)
                sc[d.name] = ("struct", info)
                self.structs.append(info)
            elif isinstance(d, N.InterfaceDecl):
                self.check_dup(m, d.name, d)
                info = IfaceInfo(d.name, f"{m.cname}__{d.name}", m, d, len(self.ifaces) + 1)
                sc[d.name] = ("iface", info)
                self.ifaces.append(info)
            elif isinstance(d, N.EnumDecl):
                self.check_dup(m, d.name, d)
                info = EnumInfo(d.name, f"{m.cname}__{d.name}", m, d)
                sc[d.name] = ("enum", info)
                self.enums.append(info)
            elif isinstance(d, N.FnDecl):
                self.check_dup(m, d.name, d)
                if d.is_extern:
                    # sin cabeceras: alias de símbolo para no chocar nunca con declaraciones de C
                    cname = d.name if m.has_cinclude else f"lich_x_{d.name}"
                elif "export" in (getattr(d, "attrs", None) or []):
                    cname = d.name   # @export: nombre C sin adornos, visible desde otros lenguajes
                else:
                    cname = f"{m.cname}__{d.name}"
                sc[d.name] = ("fn", FnInfo(d.name, cname, m, d))
            elif isinstance(d, N.TypeAlias):
                self.check_dup(m, d.name, d)
                sc[d.name] = ("alias", d)
            elif isinstance(d, (N.ConstDecl, N.GlobalDecl)):
                self.check_dup(m, d.name, d)
                is_const = isinstance(d, N.ConstDecl)
                v = VarInfo(d.name, f"{'c' if is_const else 'g'}_{m.cname}__{d.name}", None,
                            (not is_const) and d.mutable, "const" if is_const else "global")
                v.node = d
                v.mod = m
                sc[d.name] = ("var", v)
                self.globals.append(v)
            elif isinstance(d, N.TweakDecl):
                self.check_dup(m, d.name, d)
                v = VarInfo(d.name, f"t_{m.cname}__{d.name}", None, False, "tweak")
                v.node = d
                v.mod = m
                v.tweak_id = self.tweak_count
                self.tweak_count += 1
                sc[d.name] = ("var", v)
            elif isinstance(d, N.BenchDecl):
                self.benches.append((m, d))
            elif isinstance(d, N.LinkDecl):
                if d.lib not in self.links:
                    self.links.append(d.lib)
            elif isinstance(d, N.CIncludeDecl):
                m.has_cinclude = True
                if d.header not in self.cincludes:
                    self.cincludes.append(d.header)
            elif isinstance(d, N.CSourceDecl):
                p = d.path
                if not os.path.isabs(p):
                    cand = os.path.join(os.path.dirname(m.path), p)
                    if not os.path.isfile(cand):
                        cand = os.path.join(os.path.dirname(self.std_dir), "runtime", p)
                    p = cand
                p = os.path.abspath(p)
                if p not in self.csources:
                    self.csources.append(p)

    def check_dup(self, m, name, d):
        if name in m.scope:
            self.error(f"'{name}' ya está declarado en este módulo", d)

    def bind_uses(self, m):
        self.mod = m
        for d, dep in m.uses:
            if d.names is None:
                alias = d.alias or d.path[-1]
                prev = m.scope.get(alias)
                if prev is not None and prev[0] != "module":
                    self.error(f"'{alias}' es a la vez algo declarado en este módulo y el nombre del módulo que usas (use {'.'.join(d.path)})", d,
                               hint=f"cambia el nombre de tu declaración, o importa el módulo con otro nombre: use {'.'.join(d.path)} as {alias}_mod")
                m.scope[alias] = ("module", dep)
            else:
                m.scope.setdefault(d.path[-1], ("module", dep))
                if d.names == ["*"]:
                    for k, v in dep.scope.items():
                        if v[0] != "module" and not k.startswith("_"):
                            m.scope.setdefault(k, v)
                else:
                    for nm in d.names:
                        if nm not in dep.scope:
                            self.error(f"el módulo '{'.'.join(d.path)}' no tiene '{nm}'", d,
                                       hint=self.suggest(nm, dep.scope))
                        m.scope[nm] = dep.scope[nm]

    # ============================================================ fase 2: tipos
    def lookup_global(self, name, mod=None):
        mod = mod or self.mod
        return mod.scope.get(name)

    def resolve_type(self, tn, mod=None):
        mod = mod or self.mod
        if tn is None:
            return T.VOID
        if isinstance(tn, N.TName):
            parts = tn.parts
            if len(parts) == 1:
                nm = parts[0]
                if nm in T.INTS or nm in T.FLOATS or nm in T.ALIASES or nm in ("bool", "str", "cstr", "void"):
                    return T.prim(nm)
                sym = mod.scope.get(nm)
            else:
                ms = mod.scope.get(parts[0])
                if not ms or ms[0] != "module":
                    self.error(f"'{parts[0]}' no es un módulo", tn)
                sym = ms[1].scope.get(parts[1])
                mod = ms[1]
            if sym is None:
                cands = list(mod.scope) + ["i32", "i64", "f32", "f64", "str", "bool", "u8", "int", "float"]
                self.error(f"tipo desconocido '{'.'.join(parts)}'", tn, hint=self.suggest(parts[-1], cands))
            kind, info = sym
            if kind == "struct":
                if info.is_class:
                    return T.ptr(T.struct(info))
                return T.struct(info)
            if kind == "enum":
                return T.enum(info)
            if kind == "iface":
                return T.iface(info)
            if kind == "alias":
                return self.resolve_type(info.type, mod)
            self.error(f"'{'.'.join(parts)}' no es un tipo", tn)
        if isinstance(tn, N.TPtr):
            return T.ptr(self.resolve_type(tn.elem, mod))
        if isinstance(tn, N.TList):
            return T.list_(self.resolve_type(tn.elem, mod))
        if isinstance(tn, N.TArr):
            n = self.const_eval(tn.size, mod)
            if n is None or n <= 0:
                self.error("el tamaño de un arreglo fijo debe ser una constante entera positiva", tn)
            return T.arr(self.resolve_type(tn.elem, mod), n)
        if isinstance(tn, N.TMap):
            k = self.resolve_type(tn.key, mod)
            if not (T.is_str(k) or T.is_int(k) or k.kind == "enum" or k == T.BOOL):
                self.error(f"las claves de un mapa deben ser str, enteros o enums (no {T.tname(k)})", tn)
            return T.map_(k, self.resolve_type(tn.val, mod))
        if isinstance(tn, N.TFn):
            return T.fn([self.resolve_type(p, mod) for p in tn.params], self.resolve_type(tn.ret, mod))
        self.error("tipo inválido", tn)

    def const_eval(self, e, mod=None):
        mod = mod or self.mod
        if isinstance(e, N.Int):
            return e.value
        if isinstance(e, N.Unary) and e.op == "-":
            v = self.const_eval(e.expr, mod)
            return None if v is None else -v
        if isinstance(e, N.Binary) and e.op in ("+", "-", "*", "/", "<<", ">>", "|", "&", "%"):
            a, b = self.const_eval(e.left, mod), self.const_eval(e.right, mod)
            if a is None or b is None:
                return None
            try:
                return {"+": a + b, "-": a - b, "*": a * b, "/": a // b if b else None, "<<": a << b,
                        ">>": a >> b, "|": a | b, "&": a & b, "%": a % b if b else None}[e.op]
            except Exception:
                return None
        if isinstance(e, N.Name):
            s = mod.scope.get(e.name)
            if s and s[0] == "var" and s[1].kind == "const":
                return self.const_eval(s[1].node.value, s[1].mod)
        if isinstance(e, N.Field) and isinstance(e.obj, N.Name):
            s = mod.scope.get(e.obj.name)
            if s and s[0] == "module":
                return self.const_eval(N.Name(e.name, line=e.line, col=e.col), s[1])
        return None

    def resolve_struct(self, info):
        if info.resolved:
            return
        info.resolved = True
        saved = self.mod
        self.mod = info.mod
        seen = set()
        if info.is_class:
            self.resolve_bases(info)
            if info.parent is not None:
                for fd in info.parent.fields:
                    info.fields.append(fd)
                    seen.add(fd[0])
                info.field_owner.update(info.parent.field_owner)
        for f in info.node.fields:
            if f.name in seen:
                if info.parent is not None and f.name in info.parent.field_owner:
                    self.error(f"el campo '{f.name}' ya existe en la clase padre {info.parent.name}", f,
                               hint="usa otro nombre; los campos heredados ya están disponibles con self." + f.name)
                self.error(f"campo '{f.name}' repetido", f)
            seen.add(f.name)
            ft = self.resolve_type(f.type)
            if ft.kind == "struct" and ft.info is info:
                self.error("un struct no puede contenerse a sí mismo por valor", f,
                           hint=f"usa un puntero: {f.name}: *{info.name}  (o conviértelo en class)")
            cn = f.name if info.is_extern else (f.name + "_" if f.name in C_KEYWORDS else f.name)
            info.fields.append((f.name, ft, f.default, cn))
            info.field_owner[f.name] = (info, bool(getattr(f, "private", False)))
        for md in info.node.methods:
            if md.name in info.methods or md.name in seen:
                self.error(f"'{md.name}' ya existe en {info.name}", md)
            fi = FnInfo(md.name, f"{info.cname}__{self.op_cname(md.name)}", info.mod, md, owner=info)
            info.methods[md.name] = fi
            if md.name in ("init", "deinit") and not info.is_class:
                self.error(f"'{md.name}' sólo existe en las clases", md,
                           hint=f"cambia 'struct {info.name}' por 'class {info.name}', o usa un método estático crear()")
        self.mod = saved

    # ============================================================ clases (POO)
    def resolve_bases(self, info):
        """class Perro is Animal, Dibujable: la primera clase es el padre; el resto, interfaces."""
        for b in (info.node.bases or []):
            bt = self.resolve_type(b)
            if bt.kind == "iface":
                if bt.info in info.ifaces:
                    self.error(f"la interfaz {bt.info.name} aparece dos veces", b)
                info.ifaces.append(bt.info)
            elif T.is_class(bt):
                if info.parent is not None:
                    self.error(f"una clase sólo puede heredar de UNA clase ({info.parent.name} ya es el padre)", b,
                               hint="para combinar comportamientos usa interfaces: class X is Padre, Interfaz1, Interfaz2")
                if info.ifaces:
                    self.error("la clase padre va primero, antes de las interfaces", b)
                p = bt.elem.info
                self.resolve_struct(p)
                q = p
                while q is not None:
                    if q is info:
                        self.error(f"herencia circular: {info.name} acaba heredando de sí misma", b)
                    q = q.parent
                info.parent = p
                p.children.append(info)
            elif bt.kind == "struct":
                self.error(f"'{bt.name}' es un struct; sólo se puede heredar de una class", b,
                           hint=f"declara {bt.name} con 'class' en vez de 'struct'")
            else:
                self.error(f"no se puede heredar de {T.tname(bt)}", b)

    def find_method(self, info, name):
        while info is not None:
            self.resolve_struct(info)
            fi = info.methods.get(name)
            if fi is not None:
                return fi
            info = info.parent
        return None

    def is_subclass(self, a, b):
        while a is not None:
            if a is b:
                return True
            a = a.parent
        return False

    def all_ifaces(self, info):
        out = []
        while info is not None:
            for i in info.ifaces:
                if i not in out:
                    out.append(i)
            info = info.parent
        return out

    def resolve_iface(self, info):
        if info.methods is not None:
            return
        saved = self.mod
        self.mod = info.mod
        info.methods = []
        names = set()
        for md in info.node.methods:
            if md.name in names:
                self.error(f"el método '{md.name}' aparece dos veces en la interfaz", md)
            names.add(md.name)
            ps = [(p.name, self.resolve_type(p.type)) for p in md.params[1:]]
            info.methods.append((md.name, ps, self.resolve_type(md.ret)))
        self.mod = saved

    def ensure_class(self, info):
        """Calcula la tabla de métodos virtuales (vtable) de una clase."""
        if info.slots is not None:
            return
        self.resolve_struct(info)
        self.protos.append(f"static const lich_vt {info.cname}__vt;")
        slots = []
        if info.parent is not None:
            self.ensure_class(info.parent)
            slots = list(info.parent.slots)
        info.slots = slots
        for name, fi in info.methods.items():
            self.resolve_fn(fi)
            if not fi.has_self or fi.node.op or name in ("init", "deinit"):
                continue
            if info.parent is not None:
                base = self.find_method(info.parent, name)
                if base is not None and base.has_self:
                    self.check_override(fi, base)
            if name not in slots:
                slots.append(name)

    def same_sig(self, a, b):
        pa = [t for _, t in a.params[1:]]
        pb = [t for _, t in b.params[1:]]
        return len(pa) == len(pb) and all(x is y for x, y in zip(pa, pb)) and a.ret is b.ret

    def sig_text(self, ps, ret):
        s = ", ".join(f"{n}: {T.tname(t)}" for n, t in ps)
        return f"({s})" + ("" if T.is_void(ret) else f" -> {T.tname(ret)}")

    def check_override(self, fi, base):
        if not self.same_sig(fi, base):
            saved = self.mod
            self.mod = fi.mod
            self.error(f"'{fi.owner.name}.{fi.name}' cambia la firma del método que hereda de {base.owner.name}", fi.node,
                       hint=f"para sobrescribirlo usa la misma firma: fn {fi.name}(self"
                            f"{''.join(', ' + n + ': ' + T.tname(t) for n, t in base.params[1:])})"
                            f"{'' if T.is_void(base.ret) else ' -> ' + T.tname(base.ret)}")
            self.mod = saved

    def check_ifaces(self, info):
        saved = self.mod
        self.mod = info.mod
        for itf in self.all_ifaces(info):
            self.resolve_iface(itf)
            for mname, ps, ret in itf.methods:
                fi = self.find_method(info, mname)
                want = f"fn {mname}(self{''.join(', ' + n + ': ' + T.tname(t) for n, t in ps)})" + \
                       ("" if T.is_void(ret) else f" -> {T.tname(ret)}")
                if fi is None or not fi.has_self:
                    self.error(f"la clase {info.name} dice ser {itf.name} pero le falta el método '{mname}'", info.node,
                               hint=f"añádelo dentro de la clase:\n    {want}\n        ...")
                self.resolve_fn(fi)
                got = [t for _, t in fi.params[1:]]
                if len(got) != len(ps) or any(a is not b for a, (_, b) in zip(got, ps)) or fi.ret is not ret:
                    self.error(f"'{info.name}.{mname}' no coincide con la interfaz {itf.name}", fi.node,
                               hint=f"la interfaz pide:  {want}")
        self.mod = saved

    def needs_virtual(self, info, name):
        """¿Alguna subclase sobrescribe este método? Si no, la llamada es directa (más rápida)."""
        stack = list(info.children)
        while stack:
            c = stack.pop()
            self.resolve_struct(c)
            if name in c.methods:
                return True
            stack.extend(c.children)
        return False

    def vthunk(self, info, fi, name):
        """Función pequeña que llama al método a través de la vtable (despacho dinámico)."""
        key = (info.cname, name)
        if key in self.vthunks:
            return self.vthunks[key]
        self.ensure_class(info)
        idx = info.slots.index(name)
        cname = f"{info.cname}__v_{name}"
        self.vthunks[key] = cname
        ps = [f"{info.cname}* self"] + [f"{self.ctype(t)} a{i}" for i, (_, t) in enumerate(fi.params[1:])]
        fptr = ", ".join(["void*"] + [self.ctype(t) for _, t in fi.params[1:]])
        args = ", ".join(["self"] + [f"a{i}" for i in range(len(fi.params) - 1)])
        ret = self.ctype(fi.ret)
        sig = f"static inline {ret} {cname}({', '.join(ps)})"
        call = f"(({ret} (*)({fptr}))LICH_VT(self)->m[{idx}])({args})"
        chk = f'    if (!self) lich_nil_call({c_string(info.name + "." + name)}, LICH_LOC);\n' if self.trace else ""
        self.protos.append(sig + ";")
        self.class_tables.append(f"{sig} {{\n{chk}    {'' if T.is_void(fi.ret) else 'return '}{call};\n}}")
        return cname

    def ithunk(self, info, idx):
        key = (info.cname, idx)
        if key in self.vthunks:
            return self.vthunks[key]
        mname, ps, ret = info.methods[idx]
        cname = f"{info.cname}__{mname}"
        self.vthunks[key] = cname
        cps = ["lich_iface v"] + [f"{self.ctype(t)} a{i}" for i, (_, t) in enumerate(ps)]
        fptr = ", ".join(["void*"] + [self.ctype(t) for _, t in ps])
        args = ", ".join(["v.o"] + [f"a{i}" for i in range(len(ps))])
        cret = self.ctype(ret)
        sig = f"static inline {cret} {cname}({', '.join(cps)})"
        chk = f'    if (!v.o) lich_nil_call({c_string(info.name + "." + mname)}, LICH_LOC);\n' if self.trace else ""
        self.protos.append(sig + ";")
        self.class_tables.append(f"{sig} {{\n{chk}    {'' if T.is_void(ret) else 'return '}"
                                 f"(({cret} (*)({fptr}))v.m[{idx}])({args});\n}}")
        return cname

    def construct_class(self, info, args, e):
        self.ensure_class(info)
        ct = T.ptr(T.struct(info))
        missing = [s for s in info.slots if "abstract" in (self.find_method(info, s).node.attrs or [])]
        if missing:
            self.error(f"no se puede crear un {info.name}: es una clase abstracta (le falta implementar "
                       f"{', '.join(repr(m) for m in missing)})", e,
                       hint=f"crea una subclase que implemente esos métodos:  class Mi{info.name} is {info.name}")
        init = self.find_method(info, "init")
        if init is None:
            lit = self.construct(info, args, e, vt=True)
            return f"(({info.cname}*)lich_obj_dup(&{lit}, sizeof({info.cname})))", ct
        self.resolve_fn(init)
        newfn = self.class_new(info, init, e)
        return self.emit_call(newfn, [t for _, t in init.params[1:]], ct, False, args, e, f"'{info.name}(...)'",
                              [n for n, _ in init.params[1:]], defaults=init.defaults[1:])

    def class_new(self, info, init, e):
        if info.cname in self.class_news:
            return self.class_news[info.cname]
        name = f"{info.cname}__new"
        self.class_news[info.cname] = name
        saved = (self.out, self.ind)
        self.out = []
        lit = self.construct(info, [], e, vt=True)
        pre = self.out
        self.out, self.ind = saved
        ps = [f"{self.ctype(t)} a{i}" for i, (_, t) in enumerate(init.params[1:])]
        args = ", ".join([f"(({init.owner.cname}*)self)"] + [f"a{i}" for i in range(len(ps))])
        sig = f"static {info.cname}* {name}({', '.join(ps) or 'void'})"
        self.protos.append(sig + ";")
        self.class_tables.append("\n".join([sig + " {"] + pre + [
            f"    {info.cname}* self = ({info.cname}*)lich_obj_dup(&{lit}, sizeof({info.cname}));",
            f"    {init.cname}({args});",
            "    return self;", "}"]))
        return name

    def gen_class_tables(self):
        """vtables, tablas de interfaces y funciones de impresión de cada clase."""
        classes = [i for i in self.structs if i.is_class]
        for info in classes:
            self.ensure_class(info)
        for info in classes:
            cn = info.cname
            # impresión: to_str() si existe, si no Clase(campo: valor, ...)
            fmt = f"lich_fmtc_{cn}"
            ts = self.find_method(info, "to_str")
            L = [f"static void {fmt}(const void* p) {{"]
            if ts is not None and ts.has_self and len(ts.params) == 1 and T.is_str(ts.ret):
                L.append(f"    lich_sb_str({ts.cname}(({ts.owner.cname}*)p));")
            else:
                L.append(f"    const {cn}* v = (const {cn}*)p;")
                head = info.name + "("
                L.append(f"    lich_sb_lit({c_string(head)}, {len(head.encode())});")
                shown = [(fn_, ft, cn_) for fn_, ft, _, cn_ in info.fields if not info.field_owner.get(fn_, (0, False))[1]]
                for i, (fn_, ft, cn_) in enumerate(shown):
                    lab = (", " if i else "") + fn_ + ": "
                    L.append(f"    lich_sb_lit({c_string(lab)}, {len(lab.encode())});")
                    L.append(f"    {self.fmt_append(f'v->{cn_}', ft, quoted=True)};")
                L.append('    lich_sb_lit(")", 1);')
            L.append("}")
            self.protos.append(f"static void {fmt}(const void* p);")
            self.fmt_bodies.append("\n".join(L))
        for info in classes:
            cn = info.cname
            ms = [self.find_method(info, s) for s in info.slots]
            body = ", ".join(f"(lich_vfn){m.cname}" for m in ms) or "NULL"
            T_ = [f"static const lich_vfn {cn}__vtm[] = {{ {body} }};"]
            its = self.all_ifaces(info)
            for itf in its:
                self.resolve_iface(itf)
                ims = ", ".join(f"(lich_vfn){self.find_method(info, n).cname}" for n, _, _ in itf.methods) or "NULL"
                T_.append(f"static const lich_vfn {cn}__it_{itf.cname}[] = {{ {ims} }};")
            if its:
                T_.append(f"static const lich_itab {cn}__itab[] = {{ " +
                          ", ".join(f"{{ {itf.id}, {cn}__it_{itf.cname} }}" for itf in its) + " };")
            drop = self.find_method(info, "deinit")
            T_.append(f"static const lich_vt {cn}__vt = {{ {'&' + info.parent.cname + '__vt' if info.parent else 'NULL'}, "
                      f"{c_string(info.name)}, {cn}__vtm, {cn + '__itab' if its else 'NULL'}, {len(its)}, "
                      f"lich_fmtc_{cn}, {'(void (*)(void*))' + drop.cname if drop else 'NULL'} }};")
            self.class_vtables = getattr(self, "class_vtables", [])
            self.class_vtables.append("\n".join(T_))

    @staticmethod
    def op_cname(name):
        table = {"op+": "op_add", "op-": "op_sub", "op*": "op_mul", "op/": "op_div", "op%": "op_mod",
                 "op==": "op_eq", "op<": "op_lt"}
        return table.get(name, name)

    def resolve_enum(self, info):
        saved = self.mod
        self.mod = info.mod
        nxt = 0
        names = set()
        for nm, ve in info.node.variants:
            if nm in names:
                self.error(f"variante '{nm}' repetida", info.node)
            names.add(nm)
            if ve is not None:
                v = self.const_eval(ve)
                if v is None:
                    self.error("el valor de una variante debe ser una constante entera", ve)
                nxt = v
            info.variants.append((nm, nxt))
            nxt += 1
        self.mod = saved

    def resolve_fn(self, fi):
        if fi.ret is not None:
            return
        if fi.resolving:
            self.error(f"no se puede inferir el tipo de retorno de '{fi.name}' (recursión)", fi.node,
                       hint="escribe el tipo de retorno explícitamente con ->")
        fi.resolving = True
        saved_mod, saved_fn = self.mod, self.fn
        self.mod = fi.mod
        d = fi.node
        params = []
        for i, p in enumerate(d.params):
            if p.name == "self" and p.type is None:
                if fi.owner is None:
                    self.error("'self' sólo se puede usar en métodos de un struct", p)
                if i != 0:
                    self.error("'self' debe ser el primer parámetro", p)
                fi.has_self = True
                params.append(("self", T.ptr(T.struct(fi.owner))))
            else:
                params.append((p.name, self.resolve_type(p.type)))
        fi.params = params
        fi.defaults = [(getattr(p, "default", None), fi.mod) for p in d.params]
        if fi.owner and d.op:
            if not fi.has_self or len(params) != 2:
                self.error(f"el operador {d.op} necesita (self, otro)", d)
        if d.ret == "infer" and fi.owner is not None and fi.has_self:
            # fn start(self) => self.add(x): si sobrescribe un método sin retorno, se respeta esa firma
            base = None
            if fi.owner.is_class and fi.owner.parent is not None:
                base = self.find_method(fi.owner.parent, fi.name)
            for itf in (self.all_ifaces(fi.owner) if fi.owner.is_class else []):
                self.resolve_iface(itf)
                for mname, _, mret in itf.methods:
                    if mname == fi.name and T.is_void(mret):
                        d.ret = None
            if base is not None and base is not fi and base.node.ret != "infer":
                self.resolve_fn(base)
                if T.is_void(base.ret):
                    d.ret = None
            if d.ret is None and d.body and isinstance(d.body[0], N.Return):
                d.body = [N.ExprStmt(d.body[0].value, line=d.body[0].line, col=d.body[0].col)]
        if d.ret == "infer":
            ctx = FnCtx(T.VOID, fi.name)
            self.fn = ctx
            ctx.scopes.append(Scope())
            for nm, t in params:
                ctx.scopes[-1].vars[nm] = VarInfo(nm, "self" if nm == "self" else "l_" + nm, t, False, borrowed=True)
            saved_out = self.out
            self.out = []
            _, rt = self.expr(d.body[0].value)
            self.out = saved_out
            fi.ret = T.default(rt)
            if fi.ret.kind == "nil":
                self.error("no se puede inferir el tipo de retorno", d)
        else:
            fi.ret = self.resolve_type(d.ret)
        self.mod, self.fn = saved_mod, saved_fn
        fi.resolving = False

    # ============================================================ tipos C
    def ctype(self, t):
        k = t.kind
        if k == "prim":
            return T.C_PRIM[t.name]
        if k == "ptr":
            if t.elem.kind == "prim" and t.elem.name == "void":
                return "void*"
            return self.ctype(t.elem) + "*"
        if k == "list":
            return "lich_list"
        if k == "map":
            return "lich_map"
        if k == "arr":
            name = "lich_arr_" + T.mangle(t)
            self.arr_types[name] = t
            return name
        if k == "fn":
            if t.id not in self.fn_typedefs:
                name = f"lich_fn{len(self.fn_typedefs) + 1}"
                self.fn_typedefs[t.id] = (name, t)
            return self.fn_typedefs[t.id][0]
        if k in ("struct", "enum"):
            return t.info.cname
        if k == "iface":
            return "lich_iface"
        if k == "uint":
            return "int64_t"
        if k == "ufloat":
            return "double"
        if k == "nil":
            return "void*"
        return "void"

    def zero(self, t):
        if t.kind in ("struct", "list", "map", "arr", "iface") or T.is_str(t):
            return f"({self.ctype(t)}){{0}}"
        if t.kind in ("ptr", "fn", "nil") or t == T.CSTR:
            return "NULL"
        if t == T.BOOL:
            return "false"
        return "0"

    # ============================================================ emisión
    def emit(self, line):
        self.out.append("    " * self.ind + line)

    def emit_line_dir(self, node):
        if node is not None and getattr(node, "line", 0):
            p = self.mod.path.replace("\\", "/")
            self.out.append(f'#line {node.line} "{p}"')

    def capture(self, fn_):
        saved, saved_ind = self.out, self.ind
        self.out = []
        self.ind = 0
        fn_()
        res = self.out
        self.out, self.ind = saved, saved_ind
        return res

    # ============================================================ ámbitos
    def push_scope(self, is_loop=False):
        s = Scope(is_loop)
        self.fn.scopes.append(s)
        return s

    def pop_scope(self):
        s = self.fn.scopes.pop()
        self.emit_cleanups(s)
        for v in s.vars.values():
            if not v.used and not v.borrowed and v.node is not None and not v.name.startswith("_"):
                self.warn(f"la variable '{v.name}' nunca se usa", v.node, "W0001",
                          hint=f"bórrala, o llámala '_{v.name}' si es intencionado")
        return s

    def emit_cleanups(self, s, skip=None):
        for lines in reversed(s.cleanups):
            if skip is not None and getattr(lines, "tag", None) == skip:
                continue
            for ln in lines:
                self.emit(ln)

    def auto_cleanup(self, v, t, node):
        """Código para liberar automáticamente una variable `auto`."""
        if t.kind == "list":
            code = f"lich_list_free_strs(&{v.cname});" if T.is_str(t.elem) else f"lich_list_free(&{v.cname});"
        elif t.kind == "map":
            code = f"lich_map_free_sv(&{v.cname});" if T.is_str(t.val) else f"lich_map_free(&{v.cname});"
        elif t.kind == "ptr":
            code = f"lich_free({v.cname});"
        elif t.kind == "struct" and "free" in t.info.methods:
            fi = t.info.methods["free"]
            self.resolve_fn(fi)
            if not fi.has_self or len(fi.params) != 1:
                self.error(f"auto necesita que {t.info.name}.free() no reciba argumentos", node)
            code = f"{fi.cname}(&{v.cname});"
        elif T.is_str(t):
            return None
        else:
            self.error(f"'auto' libera listas, mapas, punteros y structs con free(); {T.tname(t)} no necesita liberarse",
                       node, hint="usa var en su lugar")
        cl = Cleanup([code])
        cl.tag = v.name
        return cl

    def check_auto_copy(self, e, what="guardar"):
        """Un valor `auto` no puede copiarse a otro sitio (evita liberarlo dos veces)."""
        if isinstance(e, N.Name):
            v = self.find_var(e.name)
            if v is not None and getattr(v, "auto", False):
                self.error(f"'{e.name}' es auto: no se puede {what} en otro sitio porque se liberaría dos veces", e,
                           hint=f"usa {e.name}.clone() para una copia, o devuélvelo con return para moverlo")

    def declare_local(self, name, typ, mutable, node=None, borrowed=False):
        if name == "_":
            name = self.new_id("u")[1:]
        n = self.fn.names.get(name, 0)
        self.fn.names[name] = n + 1
        cname = f"l_{name}" if n == 0 else f"l_{name}_{n}"
        v = VarInfo(name, cname, typ, mutable, borrowed=borrowed)
        self.fn.scopes[-1].vars[name] = v
        return v

    def find_var(self, name):
        if self.fn:
            for s in reversed(self.fn.scopes):
                if name in s.vars:
                    return s.vars[name]
        return None

    def visible_names(self):
        names = set(self.mod.scope)
        if self.fn:
            for s in self.fn.scopes:
                names |= set(s.vars)
        return names

    # ============================================================ coerción
    def coerce(self, code, src, dst, node, what="el valor"):
        if src is dst:
            return code
        sk, dk = src.kind, dst.kind
        if T.is_num(src) and T.is_num(dst):
            if T.is_float(src) and T.is_int(dst):
                self.error(f"no se puede convertir implícitamente {T.tname(src)} a {T.tname(dst)} (perderías decimales)",
                           node, hint=f"conviértelo explícitamente: ({self.src_hint(node)}) as {T.tname(dst)}")
            if sk in ("uint", "ufloat"):
                return f"(({self.ctype(dst)}){code})" if dst in (T.F32,) or T.bits(dst) < 32 else code
            return f"(({self.ctype(dst)})({code}))"
        if sk == "nil" and (dk in ("ptr", "fn") or dst == T.CSTR):
            return "NULL"
        # ---- clases e interfaces
        if sk == "nil" and dk == "iface":
            return "((lich_iface){0})"
        if T.is_class(src) and T.is_class(dst):
            a, b = src.elem.info, dst.elem.info
            if self.is_subclass(a, b):
                return f"(({b.cname}*)({code}))"
            hint = f"si sabes que es un {b.name}, conviértelo: obj as {b.name}" if self.is_subclass(b, a) else None
            self.error(f"tipos incompatibles: {what} es un {a.name}, que no es un {b.name}", node, hint=hint)
        if T.is_class(src) and dk == "iface":
            if dst.info not in self.all_ifaces(src.elem.info):
                self.error(f"la clase {src.elem.info.name} no implementa la interfaz {dst.info.name}", node,
                           hint=f"decláralo así:  class {src.elem.info.name} is {dst.info.name}  (y escribe sus métodos)")
            self.resolve_iface(dst.info)
            return f"lich_as_iface({code}, {dst.info.id})"
        if dk == "ptr" and sk == "ptr":
            if T.is_void(dst.elem) or T.is_void(src.elem):
                return f"(({self.ctype(dst)})({code}))"
        if T.is_str(src) and dst == T.CSTR:
            if code.startswith("LICH_S(") and code.endswith(")"):
                return code[len("LICH_S("):-1]
            return f"lich_str_cstr({code})"
        if src == T.CSTR and T.is_str(dst):
            return f"lich_str_from_cstr({code})"
        if T.is_str(src) and dst.kind == "ptr" and dst.elem == T.U8:
            pass
        self.error(f"tipos incompatibles: {what} es {T.tname(src)} pero se esperaba {T.tname(dst)}", node,
                   hint=self.coerce_hint(src, dst))

    def coerce_hint(self, src, dst):
        if T.is_str(dst) and T.is_num(src):
            return "convierte el número a texto con .to_str() o \"{x}\""
        if T.is_num(dst) and T.is_str(src):
            return "convierte el texto con .to_int() o .to_float()"
        if dst == T.BOOL and T.is_num(src):
            return "compara explícitamente, por ejemplo: x != 0"
        if dst.kind == "ptr" and src.kind == "struct":
            return "toma la dirección con &valor"
        if src.kind == "ptr" and dst.kind == "struct":
            return "desreferencia con *puntero"
        return None

    def src_hint(self, node):
        if isinstance(node, N.Name):
            return node.name
        return "valor"

    def unify_num(self, a, b):
        if T.is_untyped(a) and T.is_untyped(b):
            return T.UFLOAT if T.UFLOAT in (a, b) else T.UINT
        if T.is_untyped(a):
            a, b = b, a
        if T.is_untyped(b):
            if b is T.UFLOAT and T.is_int(a):
                return T.F64
            return a
        if T.is_float(a) or T.is_float(b):
            if T.is_float(a) and T.is_float(b):
                return a if T.bits(a) >= T.bits(b) else b
            return a if T.is_float(a) else b
        if T.bits(a) != T.bits(b):
            return a if T.bits(a) > T.bits(b) else b
        return a

    # ============================================================ lvalues
    def is_lvalue(self, e):
        if isinstance(e, N.Name):
            v = self.find_var(e.name)
            if v:
                return True
            s = self.mod.scope.get(e.name)
            return bool(s and s[0] == "var")
        if isinstance(e, N.Field):
            if isinstance(e.obj, N.Name):
                s = None if self.find_var(e.obj.name) else self.mod.scope.get(e.obj.name)
                if s and s[0] == "module":
                    inner = s[1].scope.get(e.name)
                    return bool(inner and inner[0] == "var")
            if id(e) in self.prop_nodes:
                return False  # propiedad calculada: es el resultado de una llamada
            return True  # campo de struct o puntero (se comprueba al generar)
        if isinstance(e, N.Index):
            return True
        if isinstance(e, N.Unary) and e.op == "*":
            return True
        return False

    def addr(self, e, code, t):
        """Dirección de un valor (o de un temporal si no es lvalue)."""
        if self.is_lvalue(e) and not (isinstance(e, N.Field) and self._field_is_rvalue(e)):
            if code.startswith("(*") and code.endswith(")"):
                return code[2:-1]
            return f"&({code})"
        return f"({self.ctype(t)}[]){{{code}}}"

    def _field_is_rvalue(self, e):
        # obj.campo es lvalue sólo si obj es lvalue o puntero
        obj = e.obj
        if isinstance(obj, N.Call):
            return True
        if isinstance(obj, N.Field) and id(obj) in self.prop_nodes:
            return True
        if isinstance(obj, N.Field):
            return self._field_is_rvalue(obj) and not self.is_lvalue(obj)
        return False

    def root_name(self, e):
        while True:
            if isinstance(e, N.Name):
                return e
            if isinstance(e, N.Field):
                e = e.obj
                continue
            return None

    # ============================================================ expresiones
    def expr(self, e, expected=None):
        m = getattr(self, "x_" + type(e).__name__, None)
        if m is None:
            self.error(f"expresión no soportada: {type(e).__name__}", e)
        return m(e, expected)

    def x_Int(self, e, expected):
        v = e.value
        if v > 0x7FFFFFFFFFFFFFFF:
            return f"{v}ULL", T.UINT
        if expected is not None and T.is_float(expected):
            return f"{v}.0", T.UFLOAT
        return (f"{v}LL" if v > 0x7FFFFFFF else str(v)), T.UINT

    def x_Float(self, e, expected):
        r = repr(e.value)
        if "inf" in r:
            return "INFINITY", T.UFLOAT
        if "." not in r and "e" not in r:
            r += ".0"
        return r, T.UFLOAT

    def x_Bool(self, e, expected):
        return ("true" if e.value else "false"), T.BOOL

    def x_Nil(self, e, expected):
        return "NULL", T.NIL

    def x_Sizeof(self, e, expected):
        t = self.resolve_type(e.type)
        return f"((int64_t)sizeof({self.ctype(t)}))", T.I64

    def x_Str(self, e, expected):
        if all(isinstance(p, str) for p in e.parts):
            s = "".join(e.parts)
            return f"LICH_S({c_string(s)})", T.STR
        pieces = ["lich_sb_begin()"]
        for p in e.parts:
            if isinstance(p, str):
                pieces.append(f"lich_sb_lit({c_string(p)}, {len(p.encode('utf-8'))})")
            elif isinstance(p[0], N.DollarPath):
                pieces += self.dollar_pieces(p[0])
            else:
                pe, spec = p
                code, t = self.expr(pe)
                if T.is_void(t):
                    self.error("no se puede interpolar una expresión sin valor (void)", pe)
                pieces.append(self.fmt_append(code, T.default(t), spec=spec, node=pe))
        pieces.append("lich_sb_end()")
        return "(" + ", ".join(pieces) + ")", T.STR

    def x_Name(self, e, expected):
        v = self.find_var(e.name)
        if v:
            v.used = True
            return v.cname, v.type
        s = self.mod.scope.get(e.name)
        if s is None:
            if e.name in BUILTINS:
                self.error(f"'{e.name}' es una función integrada; debe llamarse con ()", e)
            # ¿es una variable local de la función que contiene la lambda?
            outer = getattr(self.fn, "outer", None) if self.fn else None
            while outer is not None:
                if any(e.name in sc.vars for sc in outer.scopes):
                    self.error(f"'{e.name}' es una variable de la función de fuera: las lambdas de Lich aún no capturan variables locales", e,
                               hint=f"pásala como parámetro de la lambda, guárdala en una variable del módulo (var {e.name} = ... fuera de las funciones) o usa una función con nombre")
                outer = getattr(outer, "outer", None)
            self.error(f"'{e.name}' no está definido", e, hint=self.suggest(e.name, self.visible_names()))
        return self.symbol_value(s, e)

    def symbol_value(self, s, e):
        kind, info = s
        if kind == "var":
            self.ensure_global_type(info)
            if info.kind == "tweak":
                if not T.is_num(info.type):
                    self.error("tweak sólo admite números", info.node)
                dv = self.const_eval(info.node.value, info.mod)
                default = repr(float(dv)) if dv is not None else None
                if default is None:
                    fv = info.node.value
                    if isinstance(fv, N.Float):
                        default = repr(fv.value)
                    elif isinstance(fv, N.Unary) and isinstance(fv.expr, (N.Int, N.Float)):
                        default = repr(-float(fv.expr.value))
                    else:
                        self.error("el valor de un tweak debe ser un número literal", info.node)
                path = info.mod.path.replace("\\", "/")
                return (f"(({self.ctype(info.type)})lich_tweak({info.tweak_id}, {c_string(path)}, "
                        f"{info.node.line}, {default}))"), info.type
            return info.cname, info.type
        if kind == "fn":
            self.resolve_fn(info)
            return info.cname, info.ftype()
        if kind == "module":
            self.error(f"'{info.name}' es un módulo; accede a sus miembros con '.'", e)
        if kind in ("struct", "enum", "alias"):
            self.error(f"'{getattr(info, 'name', '')}' es un tipo, no un valor", e,
                       hint="para crear un valor llama al tipo: Punto(1, 2)")
        self.error("símbolo inválido", e)

    def ensure_global_type(self, v):
        if v.type is not None:
            return
        d = v.node
        saved_mod, saved_fn = self.mod, self.fn
        self.mod = v.mod
        self.fn = None
        if d.type is not None:
            v.type = self.resolve_type(d.type)
        else:
            if d.value is None:
                self.error(f"'{d.name}' necesita un tipo o un valor inicial", d)
            v.type = None
            saved_out = self.out
            self.out = []
            _, t = self.expr(d.value)
            self.out = saved_out
            if t.kind == "nil" or T.is_void(t):
                self.error("no se puede inferir el tipo", d, hint="indica el tipo: var x: *Nodo = nil")
            v.type = T.default(t)
        if v.kind == "const" and d.value is not None:
            cv = self.const_eval(d.value)
            if cv is not None and T.is_int(v.type):
                v.const_value = cv
        self.mod, self.fn = saved_mod, saved_fn

    def x_EnumShort(self, e, expected):
        if expected is None or expected.kind != "enum":
            self.error(f"no se sabe a qué enum pertenece '.{e.name}'", e,
                       hint="escribe el nombre completo, por ejemplo Estado.Activo")
        return self.enum_variant(expected.info, e.name, e)

    def enum_variant(self, info, name, e):
        for nm, _ in info.variants:
            if nm == name:
                return f"{info.cname}__{nm}", T.enum(info)
        self.error(f"el enum {info.name} no tiene la variante '{name}'", e,
                   hint=self.suggest(name, [n for n, _ in info.variants]))

    def x_Field(self, e, expected):
        # módulo.miembro / Tipo.Variante
        if isinstance(e.obj, N.Name) and not self.find_var(e.obj.name):
            s = self.mod.scope.get(e.obj.name)
            if s and s[0] == "module":
                inner = s[1].scope.get(e.name)
                if inner is None:
                    self.error(f"el módulo '{e.obj.name}' no tiene '{e.name}'", e,
                               hint=self.suggest(e.name, s[1].scope))
                if inner[0] == "enum":
                    self.error(f"'{e.name}' es un enum; usa {e.obj.name}.{e.name}.Variante", e)
                saved = self.mod
                self.mod = s[1]
                try:
                    return self.symbol_value(inner, e)
                finally:
                    self.mod = saved
            if s and s[0] == "enum":
                return self.enum_variant(s[1], e.name, e)
            if s and s[0] == "struct":
                self.error(f"'{e.name}' no es un valor de {e.obj.name}", e,
                           hint="los métodos estáticos se llaman con (): Tipo.crear()")
        if isinstance(e.obj, N.Field) and isinstance(e.obj.obj, N.Name):
            s = self.mod.scope.get(e.obj.obj.name)
            if s and s[0] == "module" and not self.find_var(e.obj.obj.name):
                inner = s[1].scope.get(e.obj.name)
                if inner and inner[0] == "enum":
                    return self.enum_variant(inner[1], e.name, e)
        code, t = self.expr(e.obj)
        return self.field_of(code, t, e.name, e)

    def field_of(self, code, t, name, e):
        base = t
        deref = False
        if t.kind == "ptr" and t.elem.kind == "struct":
            base = t.elem
            deref = True
        if base.kind == "struct":
            info = base.info
            self.resolve_struct(info)
            for fn_, ft, _, cn in info.fields:
                if fn_ == name:
                    own, priv = info.field_owner.get(fn_, (info, False))
                    if priv:
                        self.check_private(own, name, e)
                    if deref and info.is_class and code != "self":
                        code = f"LICH_NN({code}, {c_string(info.name + '.' + name)})"
                    return (f"{code}->{cn}" if deref else f"{code}.{cn}"), ft
            pf = self.find_method(info, name) if info.is_class else info.methods.get(name)
            if pf is not None and "prop" in (pf.node.attrs or []):
                # propiedad calculada: obj.area  ==  obj.area()
                # Su resultado es un valor temporal (no un lvalue): se marca el nodo para que
                # addr() no genere &(llamada), que es C inválido (p. ej. a.mitad.escala(2)).
                self.prop_nodes.add(id(e))
                self.resolve_fn(pf)
                if getattr(pf.node, "private", False):
                    self.check_private(pf.owner, name, e, "propiedad")
                if deref:
                    recv = code
                    callee = pf.cname
                    if info.is_class and self.needs_virtual(info, name):
                        callee = self.vthunk(info, pf, name)
                    elif pf.owner is not info:
                        recv = f"(({pf.owner.cname}*)({code}))"
                else:
                    recv = f"(({info.cname}[]){{{code}}})"
                    callee = pf.cname
                return f"{callee}({recv})", pf.ret
            if name in info.methods or (info.is_class and self.find_method(info, name)):
                self.error(f"'{name}' es un método; llámalo con ()", e,
                           hint=f"escribe {name}(...) o, si quieres usarlo como campo, decláralo con 'prop {name} -> tipo => ...'")
            self.error(f"{info.name} no tiene el campo '{name}'", e,
                       hint=self.suggest(name, [f[0] for f in info.fields] + list(info.methods)))
        if t.kind == "ptr" and (t.elem.kind in ("list", "map", "arr") or T.is_str(t.elem)):
            code, t = f"(*{code})", t.elem
        if name == "len":
            if t.kind in ("list", "map") or T.is_str(t):
                return f"({code}).len", T.I64
            if t.kind == "arr":
                return f"((int64_t){t.n})", T.I64
        if name == "ptr" and t.kind == "list":
            return f"(({self.ctype(t.elem)}*)({code}).data)", T.ptr(t.elem)
        if name == "ptr" and T.is_str(t):
            return f"((uint8_t*)({code}).ptr)", T.ptr(T.U8)
        if name == "cstr" and T.is_str(t):
            return self.coerce(code, T.STR, T.CSTR, e), T.CSTR
        if name == "ptr" and t.kind == "arr":
            return f"(({code}).a)", T.ptr(t.elem)
        self.error(f"el tipo {T.tname(t)} no tiene el campo '{name}'", e)

    def x_Index(self, e, expected):
        code, t = self.expr(e.obj)
        if t.kind == "ptr" and (t.elem.kind in ("list", "map", "arr") or T.is_str(t.elem)):
            code, t = f"(*{code})", t.elem
        idx = e.index
        if isinstance(idx, N.Range):
            a = "0" if idx.start is None else self.int_expr(idx.start)
            if idx.end is None:
                b = f"({code}).len" if t.kind == "list" or T.is_str(t) else None
            else:
                b = self.int_expr(idx.end)
                if idx.inclusive:
                    b = f"({b}) + 1"
            if T.is_str(t):
                return f"lich_str_slice({code}, {a}, {b}, LICH_LOC)", T.STR
            if t.kind == "list":
                return (f"lich_list_slice({self.addr(e.obj, code, t)}, {a}, {b}, sizeof({self.ctype(t.elem)}), LICH_LOC)",
                        t)
            self.error(f"no se puede rebanar un valor de tipo {T.tname(t)}", e)
        unchecked = self.fn is not None and getattr(self.fn, "unchecked", False)
        if t.kind == "list":
            i = self.int_expr(idx)
            ct = self.ctype(t.elem)
            if unchecked:
                return f"((({ct}*)({code}).data)[{i}])", t.elem
            return f"(*({ct}*)lich_list_at({self.addr(e.obj, code, t)}, {i}, sizeof({ct}), LICH_LOC))", t.elem
        if t.kind == "arr":
            i = self.int_expr(idx)
            if unchecked:
                return f"({code}).a[{i}]", t.elem
            return f"({code}).a[lich_chk({i}, {t.n}, LICH_LOC)]", t.elem
        if T.is_str(t):
            return f"lich_str_at({code}, {self.int_expr(idx)}, LICH_LOC)", T.U8
        if t.kind == "ptr":
            return f"({code})[{self.int_expr(idx)}]", t.elem
        if t.kind == "map":
            k = self.map_key(t, idx)
            vt = self.ctype(t.val)
            sfx = "s" if T.is_str(t.key) else "i"
            return f"(*({vt}*)lich_map_get_{sfx}({self.addr(e.obj, code, t)}, {k}, LICH_LOC))", t.val
        self.error(f"no se puede indexar un valor de tipo {T.tname(t)}", e)

    def int_expr(self, e):
        code, t = self.expr(e, T.I64)
        if not T.is_int(t):
            self.error(f"se esperaba un entero pero es {T.tname(t)}", e)
        return code

    def map_key(self, mt, ke):
        code, t = self.expr(ke, mt.key)
        code = self.coerce(code, t, mt.key, ke, "la clave")
        if T.is_str(mt.key):
            return code
        return f"(int64_t)({code})"

    def x_Unary(self, e, expected):
        if e.op == "&":
            code, t = self.expr(e.expr)
            if isinstance(e.expr, N.Call):
                return f"({self.ctype(t)}[]){{{code}}}", T.ptr(t)
            return self.addr(e.expr, code, t), T.ptr(t)
        code, t = self.expr(e.expr, expected)
        if e.op == "-":
            if t.kind == "struct" and "op-" in t.info.methods:
                self.error("el '-' unario no se puede sobrecargar; multiplica por -1", e)
            if not T.is_num(t):
                self.error(f"no se puede negar un valor de tipo {T.tname(t)}", e)
            return f"(-{code})", t
        if e.op == "not":
            if t != T.BOOL:
                self.error(f"'not' necesita un bool, no {T.tname(t)}", e)
            return f"(!{code})", T.BOOL
        if e.op == "~":
            if not T.is_int(t):
                self.error("'~' necesita un entero", e)
            return f"(~{code})", t
        if e.op == "*":
            if t.kind != "ptr":
                self.error(f"sólo se pueden desreferenciar punteros, no {T.tname(t)}", e)
            if T.is_void(t.elem):
                self.error("no se puede desreferenciar *void; conviértelo primero con 'as'", e)
            return f"(*{code})", t.elem
        self.error("operador desconocido", e)

    def in_op(self, e):
        """x in rango / lista / texto / mapa  (y 'not in')"""
        r = e.right
        neg = e.op == "not in"
        if isinstance(r, N.Range):
            if r.start is None or r.end is None:
                self.error("el rango de 'in' necesita inicio y fin", r)
            x, xt = self.expr(e.left)
            a, at = self.expr(r.start, xt if not T.is_untyped(xt) else None)
            b, bt = self.expr(r.end, xt if not T.is_untyped(xt) else None)
            if not (T.is_num(xt) and T.is_num(at) and T.is_num(bt)):
                self.error("'in' con un rango necesita números", e)
            fam = "f" if (T.is_float(xt) or T.is_float(at) or T.is_float(bt)) else "i"
            code = f"lich_in_range_{fam}({x}, {a}, {b}, {1 if r.inclusive else 0})"
        else:
            _, rt = self.expr(r)
            if rt.kind == "ptr" and (rt.elem.kind in ("list", "map") or T.is_str(rt.elem)):
                rt = rt.elem
            if rt.kind == "list":
                code, _ = self.expr(N.Call(N.Field(r, "contains", line=e.line, col=e.col), [(None, e.left)],
                                           line=e.line, col=e.col))
            elif rt.kind == "map":
                code, _ = self.expr(N.Call(N.Field(r, "has", line=e.line, col=e.col), [(None, e.left)],
                                           line=e.line, col=e.col))
            elif T.is_str(rt):
                rc, _ = self.expr(r)
                x, xt = self.expr(e.left)
                if T.is_str(xt):
                    code = f"lich_str_contains({rc}, {x})"
                elif T.is_int(xt):
                    code = f"lich_str_has_byte({rc}, (int64_t)({x}))"
                else:
                    self.error(f"'in' con un texto necesita un str o un carácter, no {T.tname(xt)}", e.left)
            else:
                self.error(f"'in' funciona con rangos, listas, textos y mapas, no con {T.tname(rt)}", r)
        return (f"(!{code})" if neg else code), T.BOOL

    def x_Binary(self, e, expected):
        op = e.op
        if op in ("in", "not in"):
            return self.in_op(e)
        if op == "??":
            return self.coalesce_op(e, expected)
        if op in ("and", "or"):
            l, lt = self.expr(e.left)
            r, rt = self.expr(e.right)
            if lt != T.BOOL or rt != T.BOOL:
                self.error(f"'{op}' necesita valores bool", e, hint="compara explícitamente: x > 0 and y > 0")
            return f"({l} {'&&' if op == 'and' else '||'} {r})", T.BOOL
        # el lado izquierdo da contexto al derecho (enums abreviados, nil)
        exp_l = expected if op in ("+", "-", "*", "/", "%", "**") else None
        l, lt = self.expr(e.left, exp_l)
        r, rt = self.expr(e.right, lt if lt.kind in ("enum", "prim", "ptr") else None)
        if T.is_untyped(lt) and not T.is_untyped(rt) and isinstance(e.left, (N.Int, N.Float)):
            l, lt = self.expr(e.left, rt)
        return self.binop(op, l, lt, r, rt, e)

    def binop(self, op, l, lt, r, rt, e):
        # sobrecarga de operadores en structs
        if lt.kind == "struct" or (lt.kind == "ptr" and lt.elem.kind == "struct" and op not in ("==", "!=")):
            return self.struct_op(op, l, lt, r, rt, e)
        if op in ("==", "!=", "<", ">", "<=", ">="):
            return self.compare(op, l, lt, r, rt, e)
        if T.is_str(lt) or T.is_str(rt):
            if op == "+" and T.is_str(lt) and T.is_str(rt):
                return f"lich_str_cat({l}, {r})", T.STR
            if op == "*" and T.is_str(lt) and T.is_int(rt):
                return f"lich_str_repeat({l}, {r})", T.STR
            self.error(f"no se puede aplicar '{op}' a {T.tname(lt)} y {T.tname(rt)}", e,
                       hint="para unir texto con números usa interpolación: \"puntos: {p}\"" if op == "+" else None)
        if op in ("&", "|", "^", "<<", ">>"):
            if not (T.is_int(lt) and T.is_int(rt)):
                self.error(f"'{op}' necesita enteros", e)
            rt_ = self.unify_num(lt, rt) if op in ("&", "|", "^") else lt
            return self.cast_small(f"({l} {op} {r})", rt_), rt_
        if op in ("+", "-", "*", "/", "%", "**"):
            if lt.kind == "ptr" and T.is_int(rt) and op in ("+", "-"):
                return f"({l} {op} {r})", lt
            if not (T.is_num(lt) and T.is_num(rt)):
                self.error(f"no se puede aplicar '{op}' a {T.tname(lt)} y {T.tname(rt)}", e)
            res = self.unify_num(lt, rt)
            if op == "**":
                if T.is_int(res):
                    return self.cast_small(f"lich_ipow({l}, {r})", res), res
                return f"pow({l}, {r})", res
            if op == "%" and T.is_float(res):
                return f"fmod({l}, {r})", res
            if op in ("/", "%") and T.is_int(res):
                if isinstance(e.right, N.Int):
                    if e.right.value == 0:
                        self.error("división entre cero", e)
                else:
                    r = f"LICH_NZ({r})"
            return self.cast_small(f"({l} {op} {r})", res), res
        self.error(f"operador '{op}' desconocido", e)

    def cast_small(self, code, t):
        if t.kind == "prim" and t.name in T.INTS and T.INTS[t.name][0] < 32:
            return f"(({self.ctype(t)}){code})"
        return code

    def compare(self, op, l, lt, r, rt, e):
        if T.is_num(lt) and T.is_num(rt):
            return f"({l} {op} {r})", T.BOOL
        if T.is_str(lt) and T.is_str(rt):
            if op == "==":
                return f"lich_str_eq({l}, {r})", T.BOOL
            if op == "!=":
                return f"(!lich_str_eq({l}, {r}))", T.BOOL
            return f"(lich_str_cmp({l}, {r}) {op} 0)", T.BOOL
        if lt == T.BOOL and rt == T.BOOL and op in ("==", "!="):
            return f"({l} {op} {r})", T.BOOL
        if lt.kind == "enum" and rt is lt:
            return f"({l} {op} {r})", T.BOOL
        if lt.kind in ("list", "arr") and rt is lt and op in ("==", "!="):
            h = self.eq_helper(lt, e)
            ct = self.ctype(lt)
            code = f"{h}(({ct}[]){{{l}}}, ({ct}[]){{{r}}})"
            return (code if op == "==" else f"(!{code})"), T.BOOL
        if (lt.kind == "iface" or rt.kind == "iface") and op in ("==", "!="):
            a = f"({l}).o" if lt.kind == "iface" else l
            b = f"({r}).o" if rt.kind == "iface" else r
            return f"((void*)({a}) {op} (void*)({b}))", T.BOOL
        if (lt.kind in ("ptr", "fn", "nil") or lt == T.CSTR) and (rt.kind in ("ptr", "fn", "nil") or rt == T.CSTR) \
                and op in ("==", "!="):
            return f"((void*)({l}) {op} (void*)({r}))", T.BOOL
        self.error(f"no se pueden comparar {T.tname(lt)} y {T.tname(rt)} con '{op}'", e)

    def struct_op(self, op, l, lt, r, rt, e):
        st = lt if lt.kind == "struct" else lt.elem
        info = st.info
        self.resolve_struct(info)

        def call(name, a, at, ae, b, bt, be):
            fi = info.methods.get(name)
            if fi is None:
                return None
            self.resolve_fn(fi)
            pt = fi.params[1][1]
            bc = self.coerce(b, bt, pt, be, "el operando derecho")
            recv = a if at.kind == "ptr" else self.addr(ae, a, at)
            return f"{fi.cname}({recv}, {bc})", fi.ret

        le, re_ = e.left, e.right
        if op in ("+", "-", "*", "/", "%"):
            res = call("op" + op, l, lt, le, r, rt, re_)
            if res:
                return res
        elif op in ("==", "!="):
            res = call("op==", l, lt, le, r, rt, re_)
            if res:
                return (res[0], T.BOOL) if op == "==" else (f"(!{res[0]})", T.BOOL)
        elif op in ("<", ">", "<=", ">="):
            if op in ("<", ">="):
                res = call("op<", l, lt, le, r, rt, re_)
            else:
                if rt is not lt:
                    res = None
                else:
                    res = call("op<", r, rt, re_, l, lt, le)
            if res:
                return (res[0], T.BOOL) if op in ("<", ">") else (f"(!{res[0]})", T.BOOL)
        self.error(f"el struct {info.name} no define el operador '{op}'", e,
                   hint=f"defínelo dentro del struct:  op {op if op in ('+', '-', '*', '/', '%') else ('==' if op in ('==', '!=') else '<')} (self, otro: {info.name}) -> ...")

    def dollar_pieces(self, dp):
        """"$a.b.c": sigue los puntos mientras sean campos o propiedades; el resto es texto ("$archivo.txt")."""
        code, t = self.expr(N.Name(dp.name, line=dp.line, col=dp.col))
        rest = ""
        for i, nm in enumerate(dp.tail):
            if self.has_member(t, nm):
                code, t = self.field_of(code, t, nm, dp)
            else:
                rest = "." + ".".join(dp.tail[i:])
                break
        if T.is_void(t):
            self.error("no se puede interpolar una expresión sin valor (void)", dp)
        out = [self.fmt_append(code, T.default(t), node=dp)]
        if rest:
            out.append(f"lich_sb_lit({c_string(rest)}, {len(rest.encode('utf-8'))})")
        return out

    def has_member(self, t, name):
        """¿t.name es un campo, una propiedad o .len? (para resolver "$a.b" en los textos)"""
        base = t.elem if t.kind == "ptr" and t.elem.kind == "struct" else t
        if base.kind == "struct":
            info = base.info
            self.resolve_struct(info)
            if any(f[0] == name for f in info.fields):
                return True
            pf = self.find_method(info, name) if info.is_class else info.methods.get(name)
            return pf is not None and "prop" in (pf.node.attrs or [])
        return name == "len" and (t.kind in ("list", "map", "arr") or T.is_str(t))

    def x_SafeNav(self, e, expected):
        """obj?.campo / obj?.metodo(args): si obj es nil, el resultado es nil, 0, false o "" (y el método no se llama)."""
        code, t = self.expr(e.obj)
        if not (t.kind in ("ptr", "iface")):
            self.error(f"'?.' es para objetos que pueden ser nil; {T.tname(t)} nunca es nil", e,
                       hint="usa '.' normal")
        tmp = self.new_id("sn")
        ct = self.ctype(t)
        test = f"{tmp}.o" if t.kind == "iface" else tmp
        if self.fn is None:
            self.fn = FnCtx(T.VOID, "init")
            self.fn.scopes.append(Scope())
            created = True
        else:
            created = False
        self.push_scope()
        self.fn.scopes[-1].vars[tmp] = VarInfo(tmp, tmp, t, False, borrowed=True)
        ref = N.Name(tmp, line=e.line, col=e.col)
        if e.args is None:
            inner, it = self.expr(N.Field(ref, e.name, line=e.line, col=e.col))
        else:
            inner, it = self.expr(N.Call(N.Field(ref, e.name, line=e.line, col=e.col), e.args, line=e.line, col=e.col))
        self.pop_scope()
        if created:
            self.fn = None
        if T.is_void(it):
            return f"({{ {ct} {tmp} = ({code}); if ({test}) {{ {inner}; }} }})", T.VOID
        return f"({{ {ct} {tmp} = ({code}); {test} ? ({inner}) : {self.zero(it)}; }})", it

    def coalesce_op(self, e, expected):
        """a ?? b: a si tiene valor (objeto no nil, texto no vacío); si no, b (que sólo se evalúa entonces)."""
        l, lt = self.expr(e.left, expected)
        r, rt = self.expr(e.right, lt if not T.is_untyped(lt) else expected)
        tmp = self.new_id("co")
        if T.is_str(lt):
            r = self.coerce(r, rt, T.STR, e.right)
            return f"({{ lich_str {tmp} = ({l}); {tmp}.len ? {tmp} : ({r}); }})", T.STR
        if lt.kind == "iface":
            r = self.coerce(r, rt, lt, e.right)
            return f"({{ lich_iface {tmp} = ({l}); {tmp}.o ? {tmp} : ({r}); }})", lt
        if lt.kind in ("ptr", "fn") or lt == T.CSTR:
            res = lt
            if T.is_class(lt) and T.is_class(rt):
                res = self.common_class(lt, rt) or lt
            r = self.coerce(r, rt, res, e.right)
            return f"({{ {self.ctype(res)} {tmp} = ({self.coerce(l, lt, res, e.left)}); {tmp} ? {tmp} : ({r}); }})", res
        self.error(f"'??' necesita a la izquierda un objeto, un puntero o un texto (no {T.tname(lt)})", e,
                   hint="para números usa una condición:  x if x != 0 else otro")

    def common_class(self, a, b):
        """Antepasado común de dos clases (Perro y Gato -> Animal)."""
        if not (T.is_class(a) and T.is_class(b)):
            return None
        x = a.elem.info
        while x is not None:
            if self.is_subclass(b.elem.info, x):
                return T.ptr(T.struct(x))
            x = x.parent
        return None

    def x_IsCheck(self, e, expected):
        code, t = self.expr(e.expr)
        if T.is_class(t):
            obj = code
        elif t.kind == "iface":
            obj = f"({code}).o"
        else:
            self.error(f"'is' comprueba clases e interfaces; {T.tname(t)} no es un objeto", e)
        dst = self.resolve_type(e.type)
        if T.is_class(dst):
            self.ensure_class(dst.elem.info)
            return f"lich_is({obj}, &{dst.elem.info.cname}__vt)", T.BOOL
        if dst.kind == "iface":
            return f"(lich_itab_find({obj}, {dst.info.id}) != NULL)", T.BOOL
        self.error(f"después de 'is' va una clase o una interfaz, no {T.tname(dst)}", e)

    def x_IfExpr(self, e, expected):
        c, ct = self.expr(e.cond)
        if ct != T.BOOL:
            self.error("la condición debe ser bool", e.cond)
        a, at = self.expr(e.then, expected)
        b, bt = self.expr(e.other, expected or (at if not T.is_untyped(at) else None))
        if at is bt:
            return f"({c} ? {a} : {b})", at
        cc = self.common_class(at, bt)
        if cc is not None:
            return f"({c} ? {self.coerce(a, at, cc, e.then)} : {self.coerce(b, bt, cc, e.other)})", cc
        if T.is_num(at) and T.is_num(bt):
            return f"({c} ? {a} : {b})", self.unify_num(at, bt)
        if bt.kind == "nil":
            return f"({c} ? {a} : {self.coerce(b, bt, at, e.other)})", at
        if at.kind == "nil":
            return f"({c} ? {self.coerce(a, at, bt, e.then)} : {b})", bt
        self.error(f"las dos ramas deben tener el mismo tipo ({T.tname(at)} vs {T.tname(bt)})", e)

    def x_Cast(self, e, expected):
        dst = self.resolve_type(e.type)
        code, src = self.expr(e.expr, dst if T.is_num(dst) else None)
        if src is dst:
            return code, dst
        if (T.is_class(src) or src.kind == "iface") and (T.is_class(dst) or dst.kind == "iface"):
            obj = code if T.is_class(src) else f"({code}).o"
            if T.is_class(dst):
                di = dst.elem.info
                if T.is_class(src) and self.is_subclass(src.elem.info, di):
                    return f"(({di.cname}*)({code}))", dst
                if T.is_class(src) and not self.is_subclass(di, src.elem.info):
                    self.error(f"un {src.elem.info.name} nunca puede ser un {di.name} (no están emparentadas)", e)
                self.ensure_class(di)
                return f"(({di.cname}*)lich_obj_cast({obj}, &{di.cname}__vt, LICH_LOC))", dst
            self.resolve_iface(dst.info)
            if T.is_class(src) and dst.info in self.all_ifaces(src.elem.info):
                return self.coerce(code, src, dst, e), dst
            return f"lich_iface_cast({obj}, {dst.info.id}, {c_string(dst.info.name)}, LICH_LOC)", dst
        ok = False
        if (T.is_num(src) or src == T.BOOL or src.kind == "enum") and (T.is_num(dst) or dst.kind == "enum"):
            ok = True
        elif src.kind in ("ptr", "nil", "fn") and dst.kind in ("ptr", "fn"):
            ok = True
        elif src.kind == "ptr" and T.is_int(dst) or T.is_int(src) and dst.kind == "ptr":
            return f"(({self.ctype(dst)})(uintptr_t)({code}))", dst
        elif T.is_str(src) and dst == T.CSTR:
            return self.coerce(code, src, dst, e), dst
        elif src == T.CSTR and T.is_str(dst):
            return f"lich_str_from_cstr({code})", dst
        elif src == T.CSTR and dst.kind == "ptr" or src.kind == "ptr" and dst == T.CSTR:
            ok = True
        elif dst == T.BOOL and T.is_num(src):
            return f"(({code}) != 0)", dst
        if not ok:
            hint = None
            if T.is_str(dst):
                hint = "para convertir a texto usa .to_str() o interpolación \"{x}\""
            elif T.is_str(src) and T.is_num(dst):
                hint = "para convertir texto a número usa .to_int() o .to_float()"
            self.error(f"no se puede convertir {T.tname(src)} a {T.tname(dst)} con 'as'", e, hint=hint)
        return f"(({self.ctype(dst)})({code}))", dst

    def x_ListLit(self, e, expected):
        if expected is not None and expected.kind == "arr":
            if len(e.items) not in (expected.n, 0) and not (len(e.items) == 1):
                self.error(f"el arreglo espera {expected.n} elementos, no {len(e.items)}", e)
            items = [self.coerce(*self.expr(it, expected.elem), expected.elem, it, "el elemento") for it in e.items]
            if len(items) == 1 and expected.n > 1:
                items = items * expected.n
            return f"({self.ctype(expected)}){{{{{', '.join(items)}}}}}", expected
        if not e.items:
            if expected is not None and expected.kind == "list":
                return "(lich_list){0}", expected
            self.error("no se puede inferir el tipo de una lista vacía", e,
                       hint="indica el tipo: var nums: [i32] = []")
        et = expected.elem if expected is not None and expected.kind == "list" else None
        if et is None and len(e.items) > 1:
            # [Perro(...), Gato(...)] -> [Animal]: busca la clase común
            saved = self.out
            self.out = []
            types = [self.expr(it)[1] for it in e.items]
            self.out = saved
            if all(T.is_class(x) for x in types):
                common = types[0]
                for x in types[1:]:
                    common = self.common_class(common, x) if common is not None else None
                if common is not None:
                    et = common
        codes = []
        for i, it in enumerate(e.items):
            c, t = self.expr(it, et)
            if et is None:
                et = T.default(t)
                if et.kind == "nil":
                    self.error("no se puede inferir el tipo de la lista", it)
            c = self.coerce(c, t, et, it, f"el elemento {i}")
            if T.is_str(et):
                c = f"lich_str_own({c})"
            codes.append(c)
        ct = self.ctype(et)
        return f"lich_list_lit(({ct}[]){{{', '.join(codes)}}}, {len(codes)}, sizeof({ct}))", T.list_(et)

    def x_MapLit(self, e, expected):
        if not e.pairs:
            if expected is not None and expected.kind == "map":
                return "(lich_map){0}", expected
            self.error("no se puede inferir el tipo de un mapa vacío", e,
                       hint="indica el tipo: var edades: {str: i32} = {}")
        kt = vt = None
        if expected is not None and expected.kind == "map":
            kt, vt = expected.key, expected.val
        keys, vals = [], []
        for k, v in e.pairs:
            kc, ktt = self.expr(k, kt)
            if kt is None:
                kt = T.default(ktt)
            vc, vtt = self.expr(v, vt)
            if vt is None:
                vt = T.default(vtt)
            keys.append(self.coerce(kc, ktt, kt, k, "la clave"))
            vc = self.coerce(vc, vtt, vt, v, "el valor")
            if T.is_str(vt):
                vc = f"lich_str_own({vc})"
            vals.append(vc)
        mt = T.map_(kt, vt)
        cv = self.ctype(vt)
        if T.is_str(kt):
            return (f"lich_map_lit_s((lich_str[]){{{', '.join(keys)}}}, ({cv}[]){{{', '.join(vals)}}}, "
                    f"{len(keys)}, sizeof({cv}))"), mt
        if not (T.is_int(kt) or kt.kind == "enum" or kt == T.BOOL):
            self.error("tipo de clave no soportado", e)
        keys = [f"(int64_t)({k})" for k in keys]
        return (f"lich_map_lit_i((int64_t[]){{{', '.join(keys)}}}, ({cv}[]){{{', '.join(vals)}}}, "
                f"{len(keys)}, sizeof({cv}))"), mt

    def x_Lambda(self, e, expected):
        self.uid += 1
        name = f"lich_lambda{self.uid}"
        params = []
        for i, p in enumerate(e.params):
            if p.type is None:
                if expected is not None and expected.kind == "fn" and i < len(expected.params):
                    params.append((p.name, expected.params[i]))
                    continue
                self.error("los parámetros de una lambda necesitan tipo", p)
            params.append((p.name, self.resolve_type(p.type)))
        saved = (self.fn, self.out, self.ind)
        ctx = FnCtx(T.VOID, name)
        ctx.outer = saved[0]          # para explicar bien el error si usa una variable de fuera
        self.fn = ctx
        self.out = []
        self.ind = 1
        self.push_scope()
        for nm, t in params:
            self.declare_local(nm, t, False, borrowed=True)
        code, rt = self.expr(e.body)
        if e.ret is not None:
            ret = self.resolve_type(e.ret)
            code = self.coerce(code, rt, ret, e.body, "el resultado")
        elif expected is not None and expected.kind == "fn" and expected.ret.kind != "infer":
            ret = expected.ret
            if not T.is_void(ret):
                code = self.coerce(code, rt, ret, e.body, "el resultado")
        else:
            ret = T.default(rt)
        body = self.out
        self.fn, self.out, self.ind = saved
        ps = ", ".join(f"{self.ctype(t)} l_{nm}" for nm, t in params) or "void"
        lines = [f"static {self.ctype(ret)} {name}({ps}) {{"] + body
        if T.is_void(ret):
            lines.append(f"    {code};")
        else:
            if T.is_str(ret):
                code = f"lich_str_ret({code})"
            lines.append(f"    return {code};")
        lines.append("}")
        self.protos.append(f"static {self.ctype(ret)} {name}({ps});")
        self.lambdas.append("\n".join(lines))
        return name, T.fn([t for _, t in params], ret)

    def x_New(self, e, expected):
        t = self.resolve_type(e.type)
        if T.is_class(t):
            return self.construct_class(t.elem.info, e.args, e)
        ct = self.ctype(t)
        if t.kind == "struct":
            ctor = self.construct(t.info, e.args, e)
            return f"(({ct}*)lich_dup(({ct}[]){{{ctor}}}, sizeof({ct})))", T.ptr(t)
        if not e.args:
            return f"(({ct}*)lich_alloc(sizeof({ct})))", T.ptr(t)
        if len(e.args) != 1:
            self.error("'new' con un tipo simple acepta un solo valor", e)
        c, vt = self.expr(e.args[0][1], t)
        c = self.coerce(c, vt, t, e.args[0][1])
        return f"(({ct}*)lich_dup(({ct}[]){{{c}}}, sizeof({ct})))", T.ptr(t)

    def x_Range(self, e, expected):
        self.error("un rango (a..b) sólo se puede usar en 'for', 'match' o para rebanar [a..b]", e)

    # ------------------------------------------------------------ llamadas
    def x_Call(self, e, expected):
        f = e.fn
        if isinstance(f, N.Name) and not self.find_var(f.name):
            s = self.mod.scope.get(f.name)
            if s is None and f.name in BUILTINS:
                return self.builtin(f.name, e, expected)
            if s is not None:
                return self.call_symbol(s, e, expected, f)
        if isinstance(f, N.Field):
            # módulo.función(...) / Tipo.estático(...) / valor.método(...)
            if isinstance(f.obj, N.Name) and not self.find_var(f.obj.name):
                s = self.mod.scope.get(f.obj.name)
                if s and s[0] == "module":
                    inner = s[1].scope.get(f.name)
                    if inner is None:
                        self.error(f"el módulo '{f.obj.name}' no tiene '{f.name}'", f,
                                   hint=self.suggest(f.name, s[1].scope))
                    return self.call_symbol(inner, e, expected, f, s[1])
                if s and s[0] == "struct":
                    return self.static_call(s[1], f.name, e, expected)
                if s and s[0] == "alias":
                    at = self.resolve_type(s[1].type, self.mod)
                    at = at.elem if at.kind == "ptr" and at.elem.kind == "struct" else at
                    if at.kind == "struct":
                        return self.static_call(at.info, f.name, e, expected)
            if isinstance(f.obj, N.Field) and isinstance(f.obj.obj, N.Name) and not self.find_var(f.obj.obj.name):
                s = self.mod.scope.get(f.obj.obj.name)
                if s and s[0] == "module":
                    inner = s[1].scope.get(f.obj.name)
                    if inner and inner[0] == "struct":
                        return self.static_call(inner[1], f.name, e, expected)
            return self.method_call(f, e, expected)
        code, t = self.expr(f)
        if t.kind != "fn":
            self.error(f"no se puede llamar a un valor de tipo {T.tname(t)}", e)
        return self.emit_call(code, t.params, t.ret, t.variadic, e.args, e, "la función")

    def call_symbol(self, s, e, expected, fnode, mod=None):
        kind, info = s
        if kind == "fn":
            self.resolve_fn(info)
            return self.emit_call(info.cname, [t for _, t in info.params], info.ret, info.variadic, e.args, e,
                                  f"'{info.name}'", [n for n, _ in info.params], extern=info.is_extern,
                                  defaults=info.defaults)
        if kind == "struct":
            if info.is_class:
                return self.construct_class(info, e.args, e)
            return self.construct(info, e.args, e), T.struct(info)
        if kind == "iface":
            self.error(f"'{info.name}' es una interfaz: no se puede crear directamente", e,
                       hint=f"crea un objeto de una clase que la implemente (class X is {info.name})")
        if kind == "var":
            self.ensure_global_type(info)
            if info.type.kind != "fn":
                self.error(f"'{info.name}' no es una función", e)
            t = info.type
            return self.emit_call(info.cname, t.params, t.ret, t.variadic, e.args, e, f"'{info.name}'")
        if kind == "module":
            self.error(f"'{info.name}' es un módulo, no una función", e)
        if kind == "alias":
            return self.construct_alias(info, e, mod or self.mod)
        self.error("esto no se puede llamar", e)

    def construct_alias(self, d, e, mod):
        """Alias como constructor: type Pos = Punto -> Pos(1, 2); type Puntos = [int] -> Puntos(1, 2)."""
        t = self.resolve_type(d.type, mod)
        st = t.elem if t.kind == "ptr" and t.elem.kind == "struct" else t
        if st.kind == "struct":
            info = st.info
            if info.is_class:
                return self.construct_class(info, e.args, e)
            return self.construct(info, e.args, e), T.struct(info)
        if t.kind == "list":
            if any(nm is not None for nm, _ in e.args):
                self.error(f"{d.name}(...) crea una lista: recibe sólo valores, como {d.name}(1, 2, 3)", e)
            return self.expr(N.ListLit([a for _, a in e.args], line=e.line, col=e.col), t)
        if t.kind == "map":
            if not e.args:
                return self.expr(N.MapLit([], line=e.line, col=e.col), t)
            if len(e.args) != 1 or e.args[0][0] != "=>":
                self.error(f"{d.name}(...) crea un mapa: recibe pares 'clave => valor'", e,
                           hint=f'{d.name}("ana" => 30, "luis" => 25)')
            return self.expr(e.args[0][1], t)
        self.error(f"'{d.name}' es otro nombre para {T.tname(t)}, que no tiene constructor", e,
                   hint=f"para convertir un valor usa 'as':  x as {d.name}")

    def emit_call(self, callee, ptypes, ret, variadic, args, e, what, pnames=None, prefix=(), extern=False,
                  defaults=None):
        k = len(prefix)
        n = len(ptypes) - k
        uptypes = list(ptypes[k:])
        unames = list(pnames[k:]) if pnames else None
        udefs = [d for d, _ in defaults[k:]] if defaults else [None] * n
        dmods = [m for _, m in defaults[k:]] if defaults else [None] * n
        required = sum(1 for d in udefs if d is None)

        def sig():
            if unames:
                return ", ".join(f"{pn}: {T.tname(pt)}" + (" = …" if udefs[i] is not None else "")
                                 for i, (pn, pt) in enumerate(zip(unames, uptypes)))
            return ", ".join(T.tname(p) for p in uptypes)

        def count_error(got):
            exp = f"{n}" if required == n else f"entre {required} y {n}"
            self.error(f"{what} espera {exp} argumento{'s' if n != 1 else ''} pero recibió {got}", e,
                       hint=f"firma: ({sig()})")

        slots = [None] * n
        extras = []
        pos = 0
        named = False
        for nm, a in args:
            if nm is None:
                if named:
                    self.error("los argumentos posicionales van antes que los nombrados", a)
                if pos >= n:
                    if variadic:
                        extras.append(a)
                        continue
                    count_error(len(args))
                slots[pos] = a
                pos += 1
            else:
                if nm == "=>":
                    self.error(f"{what} no acepta pares 'clave => valor' (eso es sólo para map(...))", a)
                named = True
                if not unames:
                    self.error(f"{what} no acepta argumentos con nombre", a)
                if nm not in unames:
                    self.error(f"{what} no tiene el parámetro '{nm}'", a, hint=self.suggest(nm, unames) or f"firma: ({sig()})")
                i = unames.index(nm)
                if slots[i] is not None:
                    self.error(f"el argumento '{nm}' se indicó dos veces", a)
                slots[i] = a
        if any(slots[i] is None and udefs[i] is None for i in range(n)):
            missing = [unames[i] for i in range(n) if slots[i] is None and udefs[i] is None] if unames else []
            if len(args) != n and not named:
                count_error(len(args))
            self.error(f"{what}: falta el argumento '{missing[0] if missing else '?'}'", e, hint=f"firma: ({sig()})")
        codes = list(prefix)
        for i in range(n):
            pt = uptypes[i]
            a = slots[i]
            pn = f"el argumento '{unames[i]}'" if unames else f"el argumento {i + 1}"
            if a is not None:
                c, t = self.expr(a, pt)
                codes.append(self.coerce(c, t, pt, a, pn))
            else:
                saved_mod, saved_fn = self.mod, self.fn
                self.mod, self.fn = dmods[i] or self.mod, None
                try:
                    c, t = self.expr(udefs[i], pt)
                    codes.append(self.coerce(c, t, pt, udefs[i], f"el valor por defecto de {pn}"))
                finally:
                    self.mod, self.fn = saved_mod, saved_fn
        for a in extras:
            c, t = self.expr(a)
            if T.is_str(t):
                c = self.coerce(c, t, T.CSTR, a)
            elif t == T.F32:
                c = f"(double)({c})"
            codes.append(c)
        return f"{callee}({', '.join(codes)})", ret

    def construct(self, info, args, e, vt=False):
        self.resolve_struct(info)
        if info.is_class and not vt:
            return self.construct_class(info, args, e)[0]
        if not info.fields and info.is_extern and not args:
            return f"({info.cname}){{0}}"
        values = {}
        names = [f[0] for f in info.fields]
        pos = 0
        named_seen = False
        for nm, a in args:
            if nm is None:
                if named_seen:
                    self.error("los argumentos posicionales van antes que los nombrados", a)
                if pos >= len(info.fields):
                    self.error(f"{info.name} tiene {len(info.fields)} campos pero se pasaron más valores", a)
                values[names[pos]] = a
                pos += 1
            else:
                named_seen = True
                if nm not in names:
                    self.error(f"{info.name} no tiene el campo '{nm}'", a, hint=self.suggest(nm, names))
                if nm in values:
                    self.error(f"el campo '{nm}' se indicó dos veces", a)
                values[nm] = a
        inits = []
        for fname, ft, default, cn in info.fields:
            if fname in values:
                a = values[fname]
                c, t = self.expr(a, ft)
                c = self.coerce(c, t, ft, a, f"el campo '{fname}'")
            elif default is not None:
                saved = self.mod
                self.mod = info.mod
                saved_fn = self.fn
                self.fn = None
                c, t = self.expr(default, ft)
                c = self.coerce(c, t, ft, default, f"el valor por defecto de '{fname}'")
                self.mod, self.fn = saved, saved_fn
            else:
                continue
            if T.is_str(ft):
                c = f"lich_str_own({c})"
            inits.append(f".{cn} = {c}")
        if vt:
            inits.insert(0, f".lich_vt_ = &{info.cname}__vt")
        return f"({info.cname}){{{', '.join(inits) if inits else '0'}}}"

    def static_call(self, info, name, e, expected):
        self.resolve_struct(info)
        fi = self.find_method(info, name)
        if fi is None:
            self.error(f"{info.name} no tiene el método '{name}'", e, hint=self.suggest(name, info.methods))
        self.resolve_fn(fi)
        if fi.has_self:
            self.error(f"'{name}' necesita una instancia (usa valor.{name}(...))", e)
        return self.emit_call(fi.cname, [t for _, t in fi.params], fi.ret, False, e.args, e, f"'{info.name}.{name}'",
                              [n for n, _ in fi.params], defaults=fi.defaults)

    def check_private(self, owner, member, e, kind="campo"):
        if self.cur_owner is not owner:
            self.error(f"'{member}' es privado de {owner.name}: sólo sus propios métodos pueden usarlo", e,
                       hint=f"añade un método público en {owner.name} que haga lo que necesitas")

    def method_call(self, f, e, expected):
        name = f.name
        if isinstance(f.obj, N.Name) and f.obj.name == "super" and not self.find_var("super"):
            own = self.cur_owner
            if own is None or not own.is_class or own.parent is None:
                self.error("'super' sólo se puede usar dentro de los métodos de una clase que hereda de otra", f.obj)
            fi = self.find_method(own.parent, name)
            if fi is None or not fi.has_self:
                self.error(f"la clase padre {own.parent.name} no tiene el método '{name}'", e,
                           hint=self.suggest(name, list(own.parent.methods)))
            self.resolve_fn(fi)
            return self.emit_call(fi.cname, [pt for _, pt in fi.params], fi.ret, False, e.args, e,
                                  f"'super.{name}'", [n for n, _ in fi.params],
                                  prefix=(f"(({fi.owner.cname}*)self)",), defaults=fi.defaults)
        code, t = self.expr(f.obj)
        if t.kind == "iface":
            info = t.info
            self.resolve_iface(info)
            for i, (mname, ps, ret) in enumerate(info.methods):
                if mname == name:
                    th = self.ithunk(info, i)
                    return self.emit_call(th, [t] + [pt for _, pt in ps], ret, False, e.args, e,
                                          f"'{info.name}.{name}'", ["self"] + [n for n, _ in ps], prefix=(code,))
            if name == "to_str":
                return self.to_str(code, t, e)
            self.error(f"la interfaz {info.name} no tiene el método '{name}'", e,
                       hint=self.suggest(name, [m[0] for m in info.methods]) or
                       f"para usar métodos de la clase, conviértelo: (obj as Clase).{name}()")
        if t.kind == "ptr" and (t.elem.kind in ("list", "map", "arr") or T.is_str(t.elem)):
            code, t = f"(*{code})", t.elem
        base = t.elem if t.kind == "ptr" and t.elem.kind == "struct" else t
        if base.kind == "struct":
            info = base.info
            self.resolve_struct(info)
            fi = self.find_method(info, name) if info.is_class else info.methods.get(name)
            if fi is not None:
                self.resolve_fn(fi)
                if not fi.has_self:
                    self.error(f"'{name}' es un método estático; llámalo como {info.name}.{name}(...)", e)
                if getattr(fi.node, "private", False):
                    self.check_private(fi.owner, name, e, "método")
                if name in ("init", "deinit") and info.is_class:
                    self.error(f"'{name}' se llama solo: {'al crear el objeto con ' + info.name + '(...)' if name == 'init' else 'al liberarlo con free(obj)'}", e)
                recv = code if t.kind == "ptr" else self.addr(f.obj, code, t)
                callee = fi.cname
                if info.is_class and T.is_class(t):
                    if self.needs_virtual(info, name):
                        callee = self.vthunk(info, fi, name)
                    elif fi.owner is not info:
                        recv = f"(({fi.owner.cname}*)({code}))"
                return self.emit_call(callee, [pt for _, pt in fi.params], fi.ret, False, e.args, e,
                                      f"'{info.name}.{name}'", [n for n, _ in fi.params], prefix=(recv,),
                                      defaults=fi.defaults)
            for fn_, ft, _, cn in info.fields:
                if fn_ == name and ft.kind == "fn":
                    acc = f"{code}->{cn}" if t.kind == "ptr" else f"{code}.{cn}"
                    return self.emit_call(acc, ft.params, ft.ret, ft.variadic, e.args, e, f"'{name}'")
            if name == "to_str":
                return self.to_str(code, t, e)
            self.error(f"{info.name} no tiene el método '{name}'", e,
                       hint=self.suggest(name, list(info.methods) + ["to_str"]))
        if name == "to_str":
            if e.args:
                self.error("to_str() no recibe argumentos", e)
            return self.to_str(code, t, e)
        if T.is_str(t):
            return self.str_method(code, t, name, e)
        if t.kind == "list":
            return self.list_method(f.obj, code, t, name, e)
        if t.kind == "map":
            return self.map_method(f.obj, code, t, name, e)
        if t == T.CSTR and name == "to_str":
            return f"lich_str_from_cstr({code})", T.STR
        if t.kind == "enum" and name == "to_int":
            return f"((int64_t)({code}))", T.I64
        if T.is_num(t):
            return self.num_method(code, t, name, e)
        self.error(f"el tipo {T.tname(t)} no tiene el método '{name}'", e)

    def to_str(self, code, t, e):
        t = T.default(t)
        if T.is_str(t):
            return code, T.STR
        return f"(lich_sb_begin(), {self.fmt_append(code, t, node=e)}, lich_sb_end())", T.STR

    def args_of(self, e, types, what):
        if len(e.args) != len(types):
            self.error(f"{what} espera {len(types)} argumento(s) pero recibió {len(e.args)}", e)
        out = []
        for (nm, a), pt in zip(e.args, types):
            c, t = self.expr(a, pt)
            out.append(self.coerce(c, t, pt, a))
        return out

    STR_METHODS = {
        "upper": ([], "STR", "lich_str_upper"), "lower": ([], "STR", "lich_str_lower"),
        "trim": ([], "STR", "lich_str_trim"), "contains": (["STR"], "BOOL", "lich_str_contains"),
        "starts_with": (["STR"], "BOOL", "lich_str_starts_with"), "ends_with": (["STR"], "BOOL", "lich_str_ends_with"),
        "find": (["STR"], "I64", "lich_str_find"), "replace": (["STR", "STR"], "STR", "lich_str_replace"),
        "repeat": (["I64"], "STR", "lich_str_repeat"), "to_int": ([], "I64", "lich_str_to_int"),
        "to_float": ([], "F64", "lich_str_to_float"), "is_number": ([], "BOOL", "lich_str_is_number"),
        "count": (["STR"], "I64", "lich_str_count"), "reverse": ([], "STR", "lich_str_reverse"),
        "last_find": (["STR"], "I64", "lich_str_rfind"), "trim_start": ([], "STR", "lich_str_trim_start"),
        "trim_end": ([], "STR", "lich_str_trim_end"), "char_count": ([], "I64", "lich_str_char_count"),
        "capitalize": ([], "STR", "lich_str_capitalize"), "is_alpha": ([], "BOOL", "lich_str_is_alpha"),
        "is_digit": ([], "BOOL", "lich_str_is_digit"), "is_space": ([], "BOOL", "lich_str_is_space"),
        "is_upper": ([], "BOOL", "lich_str_is_upper"), "is_lower": ([], "BOOL", "lich_str_is_lower"),
        "remove_prefix": (["STR"], "STR", "lich_str_remove_prefix"),
        "remove_suffix": (["STR"], "STR", "lich_str_remove_suffix"),
        "matches": (["STR"], "BOOL", "lich_str_matches"),
    }

    def str_method(self, code, t, name, e):
        if name in self.STR_METHODS:
            ps, ret, cfn = self.STR_METHODS[name]
            args = self.args_of(e, [getattr(T, p) for p in ps], f"str.{name}()")
            return f"{cfn}({', '.join([code] + args)})", getattr(T, ret)
        if name == "split":
            args = self.args_of(e, [T.STR], "str.split()")
            return f"lich_str_split({code}, {args[0]})", T.list_(T.STR)
        if name == "lines":
            self.args_of(e, [], "str.lines()")
            return f"lich_str_lines({code})", T.list_(T.STR)
        if name == "words":
            self.args_of(e, [], "str.words()")
            return f"lich_str_words({code})", T.list_(T.STR)
        if name == "chars":
            self.args_of(e, [], "str.chars()")
            return f"lich_str_chars({code})", T.list_(T.STR)
        if name in ("pad_left", "pad_right", "center"):
            if len(e.args) not in (1, 2):
                self.error(f"{name}(ancho) o {name}(ancho, relleno)", e)
            w = self.int_expr(e.args[0][1])
            fill = 'LICH_S(" ")'
            if len(e.args) == 2:
                fc, ftt = self.expr(e.args[1][1], T.STR)
                fill = self.coerce(fc, ftt, T.STR, e.args[1][1])
            mode = {"pad_left": 0, "pad_right": 1, "center": 2}[name]
            return f"lich_str_pad({code}, {w}, {fill}, {mode})", T.STR
        if name == "slice":
            a, b = self.args_of(e, [T.I64, T.I64], "str.slice()")
            return f"lich_str_slice({code}, {a}, {b}, LICH_LOC)", T.STR
        if name == "is_empty":
            self.args_of(e, [], "str.is_empty()")
            return f"(({code}).len == 0)", T.BOOL
        if name == "byte":
            a, = self.args_of(e, [T.I64], "str.byte()")
            return f"lich_str_at({code}, {a}, LICH_LOC)", T.U8
        self.error(f"str no tiene el método '{name}'", e,
                   hint=self.suggest(name, list(self.STR_METHODS) + ["split", "lines", "slice", "is_empty", "len", "to_str"]))

    def list_method(self, obj, code, t, name, e):
        et = t.elem
        ct = self.ctype(et)
        lv = self.addr(obj, code, t)

        def val(a):
            self.check_auto_copy(a)
            c, vt = self.expr(a, et)
            c = self.coerce(c, vt, et, a, "el elemento")
            if T.is_str(et):
                c = f"lich_str_own({c})"
            return c

        def need_lvalue():
            if not self.is_lvalue(obj):
                self.error(f"'{name}' modifica la lista: debe ser una variable o campo", e)
            # una lista que llega como parámetro es una copia de la "cabecera": si crece aquí,
            # quien llamó no ve los elementos nuevos (y puede quedarse con memoria liberada)
            if name in ("push", "insert", "reserve", "extend", "append") and isinstance(obj, N.Name):
                pv = self.find_var(obj.name)
                if pv is not None and getattr(pv, "is_param", False) and pv.type is not None and pv.type.kind == "list":
                    self.warn(f"'{obj.name}.{name}()' hace crecer una lista que llegó como parámetro: quien llamó no verá los cambios",
                              e, "W0005", hint=f"recibe un puntero ({obj.name}: *[...]) y pasa &lista al llamar, o devuelve la lista con return")

        if name == "get":
            # xs.get(i)  ==  xs[i]   (sin corchetes)
            if len(e.args) != 1:
                self.error("get(i) recibe una posición", e)
            return self.expr(N.Index(obj, e.args[0][1], line=e.line, col=e.col))
        if name == "set":
            # xs.set(i, valor)  ==  xs[i] = valor
            if len(e.args) != 2:
                self.error("set(i, valor) recibe una posición y un valor", e)
            i = self.int_expr(e.args[0][1])
            slot = f"(({ct}*)lich_list_at({lv}, {i}, sizeof({ct}), LICH_LOC))"
            if T.is_str(et):
                c, vt = self.expr(e.args[1][1], et)
                return f"lich_str_assign({slot}, {self.coerce(c, vt, et, e.args[1][1], 'el elemento')})", T.VOID
            return f"(void)(*{slot} = {val(e.args[1][1])})", T.VOID
        if name == "push":
            need_lvalue()
            if len(e.args) != 1:
                self.error("push() recibe un valor", e)
            return f"(void)lich_list_push({lv}, ({ct}[]){{{val(e.args[0][1])}}}, sizeof({ct}))", T.VOID
        if name == "pop":
            need_lvalue()
            self.args_of(e, [], "pop()")
            c = f"(*({ct}*)lich_list_pop({lv}, LICH_LOC))"
            if T.is_str(et):
                c = f"lich_str_take({c})"
            return c, et
        if name == "insert":
            need_lvalue()
            if len(e.args) != 2:
                self.error("insert() recibe (índice, valor)", e)
            i = self.int_expr(e.args[0][1])
            return f"lich_list_insert({lv}, {i}, ({ct}[]){{{val(e.args[1][1])}}}, sizeof({ct}), LICH_LOC)", T.VOID
        if name == "remove":
            need_lvalue()
            i, = self.args_of(e, [T.I64], "remove()")
            c = f"(*({ct}*)lich_list_remove({lv}, {i}, LICH_LOC))"
            if T.is_str(et):
                c = f"lich_str_take({c})"
            return c, et
        if name == "clear":
            self.args_of(e, [], "clear()")
            if T.is_str(et):
                return f"(lich_list_free_strs({lv}))", T.VOID
            return f"lich_list_clear({lv})", T.VOID
        if name == "free":
            need_lvalue()
            self.args_of(e, [], "free()")
            return (f"lich_list_free_strs({lv})" if T.is_str(et) else f"lich_list_free({lv})"), T.VOID
        if name == "reserve":
            need_lvalue()
            n, = self.args_of(e, [T.I64], "reserve()")
            return f"lich_list_reserve({lv}, {n}, sizeof({ct}))", T.VOID
        if name == "clone":
            self.args_of(e, [], "clone()")
            if T.is_str(et):
                return f"lich_list_clone_strs({lv})", t
            return f"lich_list_clone({lv}, sizeof({ct}))", t
        if name in ("contains", "index_of"):
            if len(e.args) != 1:
                self.error(f"{name}() recibe un valor", e)
            c, vt = self.expr(e.args[0][1], et)
            c = self.coerce(c, vt, et, e.args[0][1])
            if T.is_str(et):
                f = f"lich_list_find_str({lv}, {c})"
            elif et.kind in ("struct", "arr", "list", "map"):
                self.error(f"{name}() sólo funciona con números, enums, bool, punteros y str", e)
            else:
                f = f"lich_list_find_mem({lv}, ({ct}[]){{{c}}}, sizeof({ct}))"
            return (f"({f} >= 0)", T.BOOL) if name == "contains" else (f, T.I64)
        if name == "reverse":
            self.args_of(e, [], "reverse()")
            return f"lich_list_reverse({lv}, sizeof({ct}))", T.VOID
        if name == "sort":
            self.args_of(e, [], "sort()")
            k = SORT_KIND.get(et.name if et.kind == "prim" else "")
            if et.kind == "enum":
                k = 5
            if k is None:
                self.error("sort() sólo ordena números y str", e)
            return f"lich_list_sort({lv}, {k})", T.VOID
        if name == "join":
            if not T.is_str(et):
                self.error("join() sólo funciona con [str]", e)
            s, = self.args_of(e, [T.STR], "join()")
            return f"lich_list_join({lv}, {s})", T.STR
        if name in ("first", "last"):
            self.args_of(e, [], f"{name}()")
            idx = "0" if name == "first" else f"({lv})->len - 1"
            return f"(*({ct}*)lich_list_at({lv}, {idx}, sizeof({ct}), LICH_LOC))", et
        if name == "is_empty":
            self.args_of(e, [], "is_empty()")
            return f"(({lv})->len == 0)", T.BOOL
        if name == "slice":
            a, b = self.args_of(e, [T.I64, T.I64], "slice()")
            return f"lich_list_slice({lv}, {a}, {b}, sizeof({ct}), LICH_LOC)", t
        if name in ("map", "filter", "any", "all", "count", "find", "each", "sort_by"):
            return self.list_hof(obj, code, t, name, e)
        if name in ("sum", "min", "max"):
            return self.list_reduce(obj, code, t, name, e)
        self.error(f"las listas no tienen el método '{name}'", e, hint=self.suggest(name, [
            "map", "filter", "any", "all", "count", "find", "each", "sort_by", "sum", "min", "max",
            "push", "pop", "insert", "remove", "clear", "free", "reserve", "clone", "contains", "index_of",
            "reverse", "sort", "join", "first", "last", "is_empty", "slice", "len", "to_str"]))

    def list_hof(self, obj, code, t, name, e):
        """Métodos con función: map, filter, any, all, count, find, each, sort_by."""
        et = t.elem
        if len(e.args) != 1:
            self.error(f"{name}() recibe una función", e, hint=f"ejemplo: lista.{name}(fn(x) => ...)")
        a = e.args[0][1]
        if name == "sort_by":
            exp = T.fn([et, et], T.BOOL)
        elif name == "map":
            exp = T.fn([et], T.INFER)
        elif name == "each":
            exp = T.fn([et], T.VOID)
        else:
            exp = T.fn([et], T.BOOL)
        fc, ft = self.expr(a, exp)
        if ft.kind != "fn":
            self.error(f"{name}() necesita una función, no {T.tname(ft)}", a)
        want = 2 if name == "sort_by" else 1
        if len(ft.params) != want or any(p is not et for p in ft.params):
            self.error(f"la función de {name}() debe recibir {'(a: T, b: T)' if want == 2 else '(x: T)'} "
                       f"con T = {T.tname(et)}, pero recibe ({', '.join(T.tname(p) for p in ft.params)})", a)
        if name in ("filter", "any", "all", "count", "find", "sort_by") and ft.ret != T.BOOL:
            self.error(f"la función de {name}() debe devolver bool", a)
        self.uid += 1
        hn = f"lich_hof{self.uid}"
        ct = self.ctype(et)
        fty = self.ctype(ft)
        lv = self.addr(obj, code, t)
        item = f"(({ct}*)l->data)[i]"
        L = []
        if name == "sort_by":
            L.append(f"static {fty} {hn}_f;")
            L.append(f"static int {hn}_cmp(const void* a, const void* b) {{ {ct} x = *({ct}*)a, y = *({ct}*)b; "
                     f"return {hn}_f(x, y) ? -1 : ({hn}_f(y, x) ? 1 : 0); }}")
            L.append(f"static void {hn}(lich_list* l, {fty} f) {{ {hn}_f = f; if (l->len > 1) "
                     f"qsort(l->data, (size_t)l->len, sizeof({ct}), {hn}_cmp); }}")
            self.protos.append(f"static void {hn}(lich_list* l, {fty} f);")
            self.lambdas.append("\n".join(L))
            return f"{hn}({lv}, {fc})", T.VOID
        if name == "map":
            ut = T.default(ft.ret)
            if T.is_void(ut):
                self.error("la función de map() debe devolver un valor", a, hint="para sólo recorrer usa each()")
            cu = self.ctype(ut)
            val = f"lich_str_own(f({item}))" if T.is_str(ut) else f"f({item})"
            body = (f"lich_list out = {{0}}; lich_list_reserve(&out, l->len, sizeof({cu}));\n"
                    f"    for (int64_t i = 0; i < l->len; i++) {{ {cu} v = {val}; lich_list_push(&out, &v, sizeof({cu})); }}\n"
                    f"    return out;")
            rtype, rt = "lich_list", T.list_(ut)
        elif name == "filter":
            val = f"lich_str_own({item})" if T.is_str(et) else item
            body = (f"lich_list out = {{0}};\n"
                    f"    for (int64_t i = 0; i < l->len; i++) if (f({item})) {{ {ct} v = {val}; lich_list_push(&out, &v, sizeof({ct})); }}\n"
                    f"    return out;")
            rtype, rt = "lich_list", t
        elif name == "any":
            body = f"for (int64_t i = 0; i < l->len; i++) if (f({item})) return true;\n    return false;"
            rtype, rt = "bool", T.BOOL
        elif name == "all":
            body = f"for (int64_t i = 0; i < l->len; i++) if (!f({item})) return false;\n    return true;"
            rtype, rt = "bool", T.BOOL
        elif name == "count":
            body = f"int64_t n = 0;\n    for (int64_t i = 0; i < l->len; i++) if (f({item})) n++;\n    return n;"
            rtype, rt = "int64_t", T.I64
        elif name == "find":
            body = f"for (int64_t i = 0; i < l->len; i++) if (f({item})) return i;\n    return -1;"
            rtype, rt = "int64_t", T.I64
        else:  # each
            body = f"for (int64_t i = 0; i < l->len; i++) f({item});"
            rtype, rt = "void", T.VOID
        sig = f"static {rtype} {hn}(const lich_list* l, {fty} f)"
        self.protos.append(sig + ";")
        self.lambdas.append(f"{sig} {{\n    {body}\n}}")
        return f"{hn}({lv}, {fc})", rt

    def list_reduce(self, obj, code, t, name, e):
        et = t.elem
        if e.args:
            self.error(f"{name}() no recibe argumentos", e)
        if not T.is_num(et):
            self.error(f"{name}() sólo funciona con listas de números", e)
        ct = self.ctype(et)
        self.uid += 1
        hn = f"lich_red{self.uid}"
        lv = self.addr(obj, code, t)
        item = f"(({ct}*)l->data)[i]"
        if name == "sum":
            acc = "double" if T.is_float(et) else ("int64_t" if T.is_signed(et) else "uint64_t")
            body = f"{acc} s = 0;\n    for (int64_t i = 0; i < l->len; i++) s += {item};\n    return s;"
            rt = T.F64 if T.is_float(et) else (T.I64 if T.is_signed(et) else T.prim("u64"))
            rtype = acc
        else:
            cmp_ = "<" if name == "min" else ">"
            body = (f"if (l->len == 0) lich_panic(f, ln, \"{name}() de una lista vacía\");\n"
                    f"    {ct} m = (({ct}*)l->data)[0];\n"
                    f"    for (int64_t i = 1; i < l->len; i++) if ({item} {cmp_} m) m = {item};\n    return m;")
            rt, rtype = et, ct
        sig = f"static {rtype} {hn}(const lich_list* l, const char* f, int ln)"
        self.protos.append(sig + ";")
        self.lambdas.append(f"{sig} {{\n    (void)f; (void)ln;\n    {body}\n}}")
        return f"{hn}({lv}, LICH_LOC)", rt

    def num_method(self, code, t, name, e):
        t = T.default(t)
        isf = T.is_float(t)
        ct = self.ctype(t)
        one = {"abs": None, "sqrt": "sqrt", "floor": "floor", "ceil": "ceil", "round": "round", "sin": "sin",
               "cos": "cos", "tan": "tan", "exp": "exp", "log": "log"}
        if name in one:
            if e.args:
                self.error(f"{name}() no recibe argumentos", e)
            if name == "abs":
                return (f"(({ct})fabs({code}))" if isf else f"(({ct})lich_abs_i({code}))"), t
            rt = t if isf else T.F64
            return f"(({self.ctype(rt)}){one[name]}((double)({code})))", rt
        if name == "pow":
            p, = self.args_of(e, [T.F64], "pow()")
            rt = t if isf else T.F64
            return f"(({self.ctype(rt)})pow((double)({code}), {p}))", rt
        if name in ("min", "max"):
            o, = self.args_of(e, [t], f"{name}()")
            fam = "f" if isf else ("i" if T.is_signed(t) else "u")
            return f"(({ct})lich_{name}_{fam}({code}, {o}))", t
        if name == "clamp":
            a, b = self.args_of(e, [t, t], "clamp()")
            fam = "f" if isf else "i"
            return f"(({ct})lich_clamp_{fam}({code}, {a}, {b}))", t
        if name == "sign":
            return f"((({code}) > 0) - (({code}) < 0))", T.I64
        if name == "to_int":
            return f"((int64_t)({code}))", T.I64
        if name == "to_float":
            return f"((double)({code}))", T.F64
        if name == "is_nan" and isf:
            return f"isnan({code})", T.BOOL
        if name == "to_char" and T.is_int(t):
            return f"lich_str_from_cp({code})", T.STR
        self.error(f"los números no tienen el método '{name}'", e, hint=self.suggest(name, [
            "abs", "sqrt", "floor", "ceil", "round", "pow", "min", "max", "clamp", "sign", "sin", "cos", "tan",
            "exp", "log", "to_int", "to_float", "to_str", "to_char"]))

    def map_method(self, obj, code, t, name, e):
        mv = self.addr(obj, code, t)
        sfx = "s" if T.is_str(t.key) else "i"
        vt = self.ctype(t.val)
        if name == "has":
            if len(e.args) != 1:
                self.error("has() recibe una clave", e)
            k = self.map_key(t, e.args[0][1])
            return f"(lich_map_find_{sfx}({mv}, {k}) != NULL)", T.BOOL
        if name == "get":
            if len(e.args) != 2:
                self.error("get() recibe (clave, valor_por_defecto)", e)
            k = self.map_key(t, e.args[0][1])
            dc, dt = self.expr(e.args[1][1], t.val)
            dc = self.coerce(dc, dt, t.val, e.args[1][1])
            return (f"({vt}){{0}}" if False else
                    f"(lich_map_find_{sfx}({mv}, {k}) ? *({vt}*)lich_map_find_{sfx}({mv}, {k}) : {dc})"), t.val
        if name == "remove":
            if len(e.args) != 1:
                self.error("remove() recibe una clave", e)
            k = self.map_key(t, e.args[0][1])
            return f"lich_map_remove_{sfx}({mv}, {k})", T.BOOL
        if name == "clear":
            return (f"lich_map_clear_sv({mv})" if T.is_str(t.val) else f"lich_map_clear({mv})"), T.VOID
        if name == "free":
            return (f"lich_map_free_sv({mv})" if T.is_str(t.val) else f"lich_map_free({mv})"), T.VOID
        if name == "keys":
            if T.is_str(t.key) or t.key is T.I64:
                return f"lich_map_keys({mv})", T.list_(t.key)
            ck = self.ctype(t.key)
            return f"lich_map_keys_as({mv}, sizeof({ck}))", T.list_(t.key)
        if name == "values":
            if T.is_str(t.val):
                return f"lich_map_values_strs({mv})", T.list_(t.val)
            return f"lich_map_values({mv})", T.list_(t.val)
        if name == "is_empty":
            return f"(({mv})->len == 0)", T.BOOL
        self.error(f"los mapas no tienen el método '{name}'", e,
                   hint=self.suggest(name, ["has", "get", "remove", "clear", "free", "keys", "values", "is_empty", "len"]))

    # ------------------------------------------------------------ integradas
    def builtin(self, name, e, expected):
        args = e.args
        for nm, a in args:
            if nm is not None and not (name == "map" and nm == "=>"):
                self.error("las funciones integradas no aceptan argumentos con nombre", a)
        if name in ("print", "write", "eprint"):
            pieces = ["lich_sb_begin()"]
            for i, (_, a) in enumerate(args):
                if i:
                    pieces.append('lich_sb_lit(" ", 1)')
                if isinstance(a, N.Str) and any(not isinstance(p, str) for p in a.parts):
                    # texto interpolado: se escribe directamente, sin crear un str intermedio
                    for part in a.parts:
                        if isinstance(part, str):
                            pieces.append(f"lich_sb_lit({c_string(part)}, {len(part.encode('utf-8'))})")
                        elif isinstance(part[0], N.DollarPath):
                            pieces += self.dollar_pieces(part[0])
                        else:
                            pe, spec = part
                            pc, pt = self.expr(pe)
                            if T.is_void(pt):
                                self.error("no se puede interpolar una expresión sin valor (void)", pe)
                            pieces.append(self.fmt_append(pc, T.default(pt), spec=spec, node=pe))
                    continue
                c, t = self.expr(a)
                if T.is_void(t):
                    self.error("no se puede imprimir algo que no devuelve valor", a)
                pieces.append(self.fmt_append(c, T.default(t), node=a))
            nl = 0 if name == "write" else 1
            err_ = 1 if name == "eprint" else 0
            pieces.append(f"lich_sb_print({nl}, {err_})")
            return "(" + ", ".join(pieces) + ")", T.VOID
        if name == "assert":
            if len(args) not in (1, 2):
                self.error("assert(condición) o assert(condición, mensaje)", e)
            c, t = self.expr(args[0][1])
            if t != T.BOOL:
                self.error("assert necesita una condición bool", args[0][1])
            if len(args) == 2:
                m, mt = self.expr(args[1][1], T.STR)
                m = self.coerce(m, mt, T.STR, args[1][1])
                return f"lich_assert({c}, lich_str_cstr({m}), LICH_LOC)", T.VOID
            src = self.expr_src(args[0][1])
            return f"lich_assert({c}, {c_string(src)}, LICH_LOC)", T.VOID
        if name == "assert_eq":
            if len(args) != 2:
                self.error("assert_eq(obtenido, esperado) recibe dos valores", e)
            ac, at = self.expr(args[0][1])
            bc, bt = self.expr(args[1][1], at)
            at, bt = T.default(at), T.default(bt)
            ta, tb = self.new_id("a"), self.new_id("b")
            cmp_, _ = self.binop("==", ta, at, tb, bt, N.Binary("==", args[0][1], args[1][1], line=e.line, col=e.col))
            # se evalúa una vez cada lado dentro de una función auxiliar
            self.uid += 1
            hn = f"lich_aeq{self.uid}"
            sig = f"static void {hn}({self.ctype(at)} {ta}, {self.ctype(bt)} {tb}, const char* f, int ln)"
            msg = (f"lich_sb_begin(), lich_sb_lit(\"se esperaba \", 12), {self.fmt_append(tb, bt, quoted=True)}, "
                   f"lich_sb_lit(\" pero se obtuvo \", 16), {self.fmt_append(ta, at, quoted=True)}, lich_sb_end()")
            self.protos.append(sig + ";")
            self.lambdas.append(f"{sig} {{\n    if (!({cmp_})) {{ lich_str m = ({msg}); "
                                f"lich_panic(f, ln, \"assert_eq falló: %s\", lich_str_cstr(m)); }}\n}}")
            return f"{hn}({ac}, {bc}, LICH_LOC)", T.VOID
        if name == "dbg":
            if len(args) != 1:
                self.error("dbg(valor) recibe un valor y lo devuelve tal cual", e)
            a = args[0][1]
            ac, at = self.expr(a, expected)
            at = T.default(at)
            if T.is_void(at):
                self.error("dbg() necesita una expresión con valor", a)
            self.uid += 1
            hn = f"lich_dbg{self.uid}"
            src = self.expr_src(a)
            label = f"{os.path.basename(self.mod.path)}:{e.line}  {src} = "
            tail = f"  ({T.tname(at)})"
            sig = f"static {self.ctype(at)} {hn}({self.ctype(at)} v)"
            self.protos.append(sig + ";")
            self.lambdas.append(
                f"{sig} {{\n    lich_sb_begin(); lich_sb_dbg_tag(); "
                f"lich_sb_lit({c_string(label)}, {len(label.encode())}); {self.fmt_append('v', at, quoted=True)}; "
                f"lich_sb_lit({c_string(tail)}, {len(tail.encode())}); lich_sb_print(1, 1);\n    return v;\n}}")
            return f"{hn}({ac})", at
        if name == "todo":
            return 'lich_panic(LICH_LOC, "sin implementar todavía (todo)")', T.VOID
        if name == "panic":
            if len(args) != 1:
                self.error("panic(mensaje)", e)
            m, mt = self.expr(args[0][1], T.STR)
            m = self.coerce(m, mt, T.STR, args[0][1])
            return f'lich_panic(LICH_LOC, "%s", lich_str_cstr({m}))', T.VOID
        if name == "to_json":
            # to_json(valor): JSON de cualquier valor (structs, clases, listas, mapas...) sin escribir código
            if len(args) != 1:
                self.error("to_json(valor) recibe un valor", e)
            c, t = self.expr(args[0][1])
            t = T.default(t)
            h = self.json_writer(t, args[0][1])
            return f"(lich_sb_begin(), {h}(({self.ctype(t)}[]){{{c}}}), lich_sb_end())", T.STR
        if name == "from_json":
            # from_json(Tipo, texto): crea un valor de ese tipo a partir de JSON
            if len(e.args) != 2 or not isinstance(e.args[0][1], (N.Name, N.Field, N.TypeExpr)):
                self.error("from_json(Tipo, texto): indica el tipo y el texto JSON", e,
                           hint='let p = from_json(Persona, "{\\"nombre\\": \\"Ana\\"}")')
            tn = e.args[0][1]
            if isinstance(tn, N.TypeExpr):
                t = self.resolve_type(tn.type)
            else:
                parts = [tn.name] if isinstance(tn, N.Name) else [tn.obj.name, tn.name]
                t = self.resolve_type(N.TName(parts, line=tn.line, col=tn.col))
            tc, tt = self.expr(e.args[1][1], T.STR)
            tc = self.coerce(tc, tt, T.STR, e.args[1][1], "el texto JSON")
            h = self.json_reader(t, e)
            j, r = self.new_id("j"), self.new_id("r")
            return (f"({{ lich_jv* {j} = lich_json_parse({tc}, LICH_LOC); {self.ctype(t)} {r} = {h}({j}); "
                    f"lich_jv_free({j}); {r}; }})"), t
        if name == "list":
            # list(1, 2, 3)  ==  [1, 2, 3]   (sin corchetes)
            if any(nm is not None for nm, _ in args):
                self.error("list(...) recibe sólo valores: list(1, 2, 3)", e)
            return self.expr(N.ListLit([a for _, a in args], line=e.line, col=e.col), expected)
        if name == "map":
            # map("ana" => 30, "luis" => 25)  ==  {"ana": 30, "luis": 25}
            if not args:
                return self.expr(N.MapLit([], line=e.line, col=e.col), expected)
            if len(args) != 1 or args[0][0] != "=>":
                self.error("map(...) recibe pares 'clave => valor'", e, hint='map("ana" => 30, "luis" => 25)')
            return self.expr(args[0][1], expected)
        if name == "len":
            if len(args) != 1:
                self.error("len(x) recibe un valor", e)
            c, t = self.expr(args[0][1])
            return self.field_of(c, t, "len", e)
        if name == "embed":
            # embed("ruta"): incrusta el archivo en el ejecutable al compilar (como bytes en un str)
            lit = args[0][1] if len(args) == 1 else None
            if not isinstance(lit, N.Str) or any(not isinstance(p, str) for p in lit.parts):
                self.error("embed() recibe la ruta del archivo como texto fijo", e,
                           hint='por ejemplo:  let logo = embed("logo.png")   (relativa a este .lich)')
            rel = "".join(lit.parts)
            ruta = os.path.normpath(os.path.join(os.path.dirname(self.mod.path), rel))
            if not os.path.isfile(ruta):
                self.error(f"embed: no existe el archivo '{rel}'", e, hint=f"se buscó en {ruta} (la ruta es relativa al archivo .lich)")
            if ruta not in self.embed_ids:
                with open(ruta, "rb") as fh:
                    self.embed_ids[ruta] = len(self.embeds)
                    self.embeds.append(fh.read())
            k = self.embed_ids[ruta]
            return f"((lich_str){{ (const char*)lich_embed_{k}, {len(self.embeds[k])}, 0 }})", T.STR
        if name == "chr":
            if len(args) != 1:
                self.error("chr(código) recibe un número", e)
            cp = self.int_expr(args[0][1])
            return f"lich_str_from_cp({cp})", T.STR
        if name == "free":
            if len(args) != 1:
                self.error("free(puntero) recibe un valor", e)
            c, t = self.expr(args[0][1])
            if T.is_class(t):
                return f"lich_obj_free({c})", T.VOID
            if t.kind != "ptr":
                self.error("free() sólo libera punteros; las listas y mapas usan .free()", e)
            return f"lich_free({c})", T.VOID
        if name in ("min", "max", "abs", "clamp"):
            n = {"min": 2, "max": 2, "abs": 1, "clamp": 3}[name]
            if len(args) != n:
                self.error(f"{name}() recibe {n} argumento(s)", e)
            cs, ts = [], []
            for _, a in args:
                c, t = self.expr(a, expected if expected is not None and T.is_num(expected) else None)
                if not T.is_num(t):
                    self.error(f"{name}() necesita números", a)
                cs.append(c)
                ts.append(t)
            rt = ts[0]
            for t in ts[1:]:
                rt = self.unify_num(rt, t)
            frt = T.default(rt)
            if name == "abs":
                if T.is_float(frt):
                    return f"fabs({cs[0]})", rt
                return f"(({self.ctype(frt)})lich_abs_i({cs[0]}))", rt
            fam = "f" if T.is_float(frt) else ("i" if T.is_signed(frt) else "u")
            if name == "clamp":
                fam = "f" if fam == "f" else "i"
            return f"(({self.ctype(frt)})lich_{name}_{fam}({', '.join(cs)}))", rt
        self.error(f"función integrada desconocida {name}", e)

    def expr_src(self, e):
        while True:
            if isinstance(e, N.Binary):
                e = e.left
            elif isinstance(e, (N.Field, N.Index)):
                e = e.obj
            elif isinstance(e, N.Call):
                e = e.fn
            elif isinstance(e, N.Cast):
                e = e.expr
            else:
                break
        try:
            with open(self.mod.path, encoding="utf-8") as f:
                line = f.read().split("\n")[e.line - 1]
            s = line[e.col - 1:].strip()
            depth = 0
            out = []
            for ch in s:
                if ch in "([{":
                    depth += 1
                elif ch in ")]}":
                    if depth == 0:
                        break
                    depth -= 1
                elif ch == "," and depth == 0:
                    break
                out.append(ch)
            return "".join(out).strip()
        except Exception:
            return "condición"

    # ------------------------------------------------------------ formato
    def fmt_append(self, code, t, quoted=False, spec=None, node=None):
        inner = self._fmt_inner(code, t, quoted, spec, node)
        if spec:
            width, align, fill = self.parse_width(spec)
            if width is not None:
                return f"lich_sb_mark(), {inner}, lich_sb_pad({width}, '{align}', '{fill}')"
        return inner

    def parse_width(self, spec):
        s = spec
        if "." in s:
            s = s[:s.index(".")]
        s = s.rstrip("xXbe")
        align, fill = ">", " "
        if s.startswith("<"):
            align = "<"
            s = s[1:]
        elif s.startswith(">"):
            s = s[1:]
        elif s.startswith("0") and len(s) > 1:
            fill = "0"
            s = s[1:]
        if s.isdigit():
            return int(s), align, fill
        return None, align, fill

    def _fmt_inner(self, code, t, quoted, spec, node):
        k = t.kind
        if spec:
            if spec.endswith(("x", "X")) and T.is_int(t):
                return f"lich_sb_hex((uint64_t)({code}), {1 if spec.endswith('X') else 0})"
            if spec.endswith("b") and T.is_int(t):
                return f"lich_sb_bin((uint64_t)({code}))"
            if "." in spec and T.is_num(t):
                p = spec[spec.index(".") + 1:]
                if not p.isdigit():
                    self.error(f"formato '{spec}' inválido", node, hint="ejemplos: {x:.2}  {n:>5}  {n:03}  {n:x}")
                return f"lich_sb_fixed((double)({code}), {p})"
            if self.parse_width(spec)[0] is None:
                self.error(f"formato '{spec}' inválido", node, hint="ejemplos: {x:.2}  {n:>5}  {n:03}  {n:x}")
        if k == "prim":
            n = t.name
            if n in T.INTS:
                return f"lich_sb_i64((int64_t)({code}))" if T.INTS[n][1] else f"lich_sb_u64((uint64_t)({code}))"
            if n == "f64":
                return f"lich_sb_f64({code})"
            if n == "f32":
                return f"lich_sb_f32({code})"
            if n == "bool":
                return f"lich_sb_bool({code})"
            if n == "str":
                return f"lich_sb_quoted({code})" if quoted else f"lich_sb_str({code})"
            if n == "cstr":
                return f"lich_sb_cstr({code})"
        if k == "uint":
            return f"lich_sb_i64((int64_t)({code}))"
        if k == "ufloat":
            return f"lich_sb_f64({code})"
        if T.is_class(t):
            return f"lich_sb_obj({code})"
        if k == "iface":
            return f"lich_sb_obj(({code}).o)"
        if k in ("ptr", "nil"):
            return f"lich_sb_ptr((const void*)({code}))"
        if k == "fn":
            return 'lich_sb_lit("<fn>", 4)'
        if k == "struct":
            info = t.info
            self.resolve_struct(info)
            ts = info.methods.get("to_str")
            if ts is not None:
                self.resolve_fn(ts)
                if ts.has_self and len(ts.params) == 1 and T.is_str(ts.ret):
                    return f"lich_sb_str({ts.cname}(({info.cname}[]){{{code}}}))"
        if k in ("struct", "enum", "list", "map", "arr"):
            name = self.fmt_helper(t)
            if k == "enum":
                return f"{name}({code})"
            return f"{name}(({self.ctype(t)}[]){{{code}}})"
        return 'lich_sb_lit("?", 1)'

    def eq_helper(self, t, node):
        """static bool lich_eq_X(const T* a, const T* b): igualdad elemento a elemento de listas y arreglos."""
        key = "eq:" + t.id
        if key in self.fmt_names:
            return self.fmt_names[key]
        name = "lich_eq_" + T.mangle(t)
        self.fmt_names[key] = name
        ct = self.ctype(t)
        et = t.elem
        ect = self.ctype(et)
        self.protos.append(f"static bool {name}(const {ct}* a, const {ct}* b);")
        if T.is_str(et):
            cmp = "lich_str_eq(x[i], y[i])"
        elif et.kind in ("list", "arr"):
            cmp = f"{self.eq_helper(et, node)}(&x[i], &y[i])"
        elif T.is_num(et) or et == T.BOOL or et.kind in ("enum", "ptr", "fn") or et == T.CSTR:
            cmp = "x[i] == y[i]"
        else:
            self.error(f"no se pueden comparar con '==' listas de {T.tname(et)}", node,
                       hint="compara los elementos uno a uno con un bucle")
        if t.kind == "list":
            body = [f"    if (a->len != b->len) return false;",
                    f"    const {ect}* x = (const {ect}*)a->data; const {ect}* y = (const {ect}*)b->data;",
                    f"    for (int64_t i = 0; i < a->len; i++) if (!({cmp})) return false;",
                    "    return true;"]
        else:
            body = [f"    const {ect}* x = a->a; const {ect}* y = b->a;",
                    f"    for (int64_t i = 0; i < {t.n}; i++) if (!({cmp})) return false;",
                    "    return true;"]
        self.fmt_bodies.append("\n".join([f"static bool {name}(const {ct}* a, const {ct}* b) {{"] + body + ["}"]))
        return name

    # ------------------------------------------------------------ JSON automático
    def json_writer(self, t, node):
        """Genera (una vez por tipo) static void lich_tj_X(const T* v) que escribe el JSON de v."""
        key = "tj:" + t.id
        if key in self.fmt_names:
            return self.fmt_names[key]
        name = "lich_tj_" + T.mangle(t)
        self.fmt_names[key] = name
        ct = self.ctype(t)
        self.protos.append(f"static void {name}(const {ct}* v);")
        L = [f"static void {name}(const {ct}* v) {{"]
        k = t.kind
        if T.is_int(t):
            L.append("    lich_sb_i64((int64_t)*v);" if T.is_signed(t) else "    lich_sb_u64((uint64_t)*v);")
        elif T.is_float(t):
            L.append("    lich_sb_json_num((double)*v);")
        elif t == T.BOOL:
            L.append("    lich_sb_bool(*v);")
        elif T.is_str(t):
            L.append("    lich_sb_json_str(*v);")
        elif t == T.CSTR:
            L.append("    if (*v) lich_sb_json_str(lich_str_from_cstr(*v)); else lich_sb_lit(\"null\", 4);")
        elif k == "enum":
            L.append("    lich_sb_lit(\"\\\"\", 1);")
            L.append(f"    {self.fmt_helper(t)}(*v);")
            L.append("    lich_sb_lit(\"\\\"\", 1);")
        elif k in ("list", "arr"):
            et = t.elem
            ect = self.ctype(et)
            inner = self.json_writer(et, node)
            L.append('    lich_sb_lit("[", 1);')
            if k == "list":
                L.append(f"    for (int64_t i = 0; i < v->len; i++) {{ if (i) lich_sb_lit(\",\", 1); {inner}(&(({ect}*)v->data)[i]); }}")
            else:
                L.append(f"    for (int64_t i = 0; i < {t.n}; i++) {{ if (i) lich_sb_lit(\",\", 1); {inner}(&v->a[i]); }}")
            L.append('    lich_sb_lit("]", 1);')
        elif k == "map":
            inner = self.json_writer(t.val, node)
            vct = self.ctype(t.val)
            L.append('    lich_sb_lit("{", 1); int first = 1;')
            L.append("    for (int64_t i = lich_map_next(v, 0); i >= 0; i = lich_map_next(v, i + 1)) {")
            L.append('        if (!first) lich_sb_lit(",", 1); first = 0;')
            if T.is_str(t.key):
                L.append("        lich_sb_json_str(*lich_map_key_s(v, i));")
            else:
                L.append('        lich_sb_lit("\\"", 1); lich_sb_i64(*lich_map_key_i(v, i)); lich_sb_lit("\\"", 1);')
            L.append('        lich_sb_lit(":", 1);')
            L.append(f"        {inner}(({vct}*)lich_map_val(v, i));")
            L.append("    }")
            L.append('    lich_sb_lit("}", 1);')
        elif k == "struct" or T.is_class(t):
            info = t.info if k == "struct" else t.elem.info
            self.resolve_struct(info)
            acc = "v->" if k == "struct" else "(*v)->"
            if k != "struct":
                L.append('    if (!*v) { lich_sb_lit("null", 4); return; }')
            L.append('    lich_sb_lit("{", 1);')
            first = True
            for fn_, ft, _, cn in info.fields:
                if info.field_owner.get(fn_, (None, False))[1] or ft.kind in ("fn", "iface") or \
                        (ft.kind == "ptr" and not T.is_class(ft)):
                    continue
                lab = ("" if first else ",") + '"' + fn_ + '":'
                first = False
                L.append(f"    lich_sb_lit({c_string(lab)}, {len(lab.encode())});")
                L.append(f"    {self.json_writer(ft, node)}(&{acc}{cn});")
            L.append('    lich_sb_lit("}", 1);')
        elif k == "iface":
            L.append('    lich_sb_lit("null", 4);')
        else:
            self.error(f"no se puede convertir a JSON un valor de tipo {T.tname(t)}", node)
        L.append("}")
        self.fmt_bodies.append("\n".join(L))
        return name

    def json_reader(self, t, node):
        """Genera static T lich_fj_X(const lich_jv* j) que construye un T a partir de JSON."""
        key = "fj:" + t.id
        if key in self.fmt_names:
            return self.fmt_names[key]
        name = "lich_fj_" + T.mangle(t)
        self.fmt_names[key] = name
        ct = self.ctype(t)
        self.protos.append(f"static {ct} {name}(const lich_jv* j);")
        L = [f"static {ct} {name}(const lich_jv* j) {{"]
        k = t.kind
        if T.is_num(t):
            L.append(f"    return ({ct})lich_jv_num(j);")
        elif t == T.BOOL:
            L.append("    return lich_jv_bool(j);")
        elif T.is_str(t):
            L.append("    return lich_jv_str(j);")
        elif k == "enum":
            L.append("    if (j && j->kind == 3) {")
            for nm, val in t.info.variants:
                L.append(f"        if (j->s.len == {len(nm.encode())} && !memcmp(j->s.ptr, {c_string(nm)}, {len(nm.encode())})) return ({ct}){val};")
            L.append("    }")
            L.append(f"    return ({ct})lich_jv_num(j);")
        elif k == "list":
            et = t.elem
            ect = self.ctype(et)
            inner = self.json_reader(et, node)
            L.append("    lich_list l = {0};")
            L.append("    if (j && j->kind == 4) for (int64_t i = 0; i < j->n; i++) "
                     f"{{ {ect} x = {inner}(j->items[i]); lich_list_push(&l, &x, sizeof({ect})); }}")
            L.append("    return l;")
        elif k == "map":
            if not T.is_str(t.key):
                self.error("from_json sólo admite mapas con claves de texto (Map<str, ...>)", node)
            vct = self.ctype(t.val)
            inner = self.json_reader(t.val, node)
            L.append("    lich_map m = {0};")
            L.append(f"    if (j && j->kind == 5) for (int64_t i = 0; i < j->n; i++) {{ {vct} x = {inner}(j->items[i]); "
                     f"lich_map_set_s(&m, lich_str_own(j->keys[i]), &x, sizeof({vct})); }}")
            L.append("    return m;")
        elif k == "struct" or T.is_class(t):
            info = t.info if k == "struct" else t.elem.info
            self.resolve_struct(info)
            saved = (self.out, self.ind)
            self.out = []
            if k == "struct":
                lit = self.construct(info, [], node)
            else:
                self.ensure_class(info)
                lit = self.construct(info, [], node, vt=True)
            pre = self.out
            self.out, self.ind = saved
            L += pre
            if k == "struct":
                L.append(f"    {ct} r = {lit};")
                acc = "r."
            else:
                L.append("    if (!j || j->kind == 0) return NULL;")
                L.append(f"    {info.cname}* r = ({info.cname}*)lich_obj_dup(&{lit}, sizeof({info.cname}));")
                acc = "r->"
            L.append("    const lich_jv* f;")
            for fn_, ft, _, cn in info.fields:
                if ft.kind in ("fn", "iface") or (ft.kind == "ptr" and not T.is_class(ft)):
                    continue
                L.append(f"    if ((f = lich_jv_get(j, {c_string(fn_)})) != NULL) {acc}{cn} = {self.json_reader(ft, node)}(f);")
            L.append("    return r;")
        else:
            self.error(f"from_json no admite el tipo {T.tname(t)}", node)
        L.append("}")
        self.fmt_bodies.append("\n".join(L))
        return name

    def fmt_helper(self, t):
        if t.id in self.fmt_names:
            return self.fmt_names[t.id]
        name = "lich_fmt_" + T.mangle(t)
        self.fmt_names[t.id] = name
        ct = self.ctype(t)
        arg = f"{ct} v" if t.kind == "enum" else f"const {ct}* v"
        self.protos.append(f"static void {name}({arg});")
        self.fmt_queue.append((name, t, arg))
        return name

    def flush_fmt(self):
        while self.fmt_queue:
            name, t, arg = self.fmt_queue.pop()
            L = [f"static void {name}({arg}) {{"]
            if t.kind == "enum":
                L.append("    switch (v) {")
                for nm, val in t.info.variants:
                    L.append(f"        case {val}: lich_sb_lit({c_string(nm)}, {len(nm)}); return;")
                L.append("    }")
                L.append(f"    lich_sb_lit({c_string(t.info.name + '(')}, {len(t.info.name) + 1}); lich_sb_i64(v); lich_sb_lit(\")\", 1);")
            elif t.kind == "struct":
                info = t.info
                head = info.name + "("
                L.append(f"    lich_sb_lit({c_string(head)}, {len(head.encode())});")
                for i, (fn_, ft, _, cn) in enumerate(info.fields):
                    lab = (", " if i else "") + fn_ + ": "
                    L.append(f"    lich_sb_lit({c_string(lab)}, {len(lab.encode())});")
                    L.append(f"    {self.fmt_append(f'v->{cn}', ft, quoted=True)};")
                L.append('    lich_sb_lit(")", 1);')
            elif t.kind == "list":
                et = self.ctype(t.elem)
                L.append('    lich_sb_lit("[", 1);')
                L.append("    for (int64_t i = 0; i < v->len; i++) {")
                L.append('        if (i) lich_sb_lit(", ", 2);')
                L.append(f"        {self.fmt_append(f'(({et}*)v->data)[i]', t.elem, quoted=True)};")
                L.append("    }")
                L.append('    lich_sb_lit("]", 1);')
            elif t.kind == "arr":
                L.append('    lich_sb_lit("[", 1);')
                L.append(f"    for (int64_t i = 0; i < {t.n}; i++) {{")
                L.append('        if (i) lich_sb_lit(", ", 2);')
                L.append(f"        {self.fmt_append('v->a[i]', t.elem, quoted=True)};")
                L.append("    }")
                L.append('    lich_sb_lit("]", 1);')
            elif t.kind == "map":
                vt = self.ctype(t.val)
                L.append('    lich_sb_lit("{", 1); int first = 1;')
                L.append("    for (int64_t i = lich_map_next(v, 0); i >= 0; i = lich_map_next(v, i + 1)) {")
                L.append('        if (!first) lich_sb_lit(", ", 2); first = 0;')
                if T.is_str(t.key):
                    L.append("        lich_sb_quoted(*lich_map_key_s(v, i));")
                else:
                    kc = f"(({self.ctype(t.key)})*lich_map_key_i(v, i))"
                    L.append(f"        {self.fmt_append(kc, t.key, quoted=True)};")
                L.append('        lich_sb_lit(": ", 2);')
                L.append(f"        {self.fmt_append(f'*({vt}*)lich_map_val(v, i)', t.val, quoted=True)};")
                L.append("    }")
                L.append('    lich_sb_lit("}", 1);')
            L.append("}")
            self.fmt_bodies.append("\n".join(L))

    # ============================================================ sentencias
    def block(self, stmts, is_loop=False, pre=None):
        self.push_scope(is_loop)
        if pre:
            pre()
        ended = None
        for s in stmts:
            if ended is not None:
                self.warn("este código nunca se ejecuta", s, "W0002",
                          hint=f"está después de un '{ended}' en el mismo bloque")
                ended = None
            self.stmt(s)
            if isinstance(s, (N.Return, N.Break, N.Continue)):
                ended = type(s).__name__.lower()
        self.pop_scope()

    def stmt(self, s):
        if self.trace and self.fn is not None and getattr(self.fn, "framed", False) and getattr(s, "line", 0):
            self.emit(f"LICH_LN({s.line});")
        self.emit_line_dir(s)
        m = getattr(self, "s_" + type(s).__name__)
        m(s)

    def s_ExprStmt(self, s):
        code, t = self.expr(s.expr)
        if isinstance(s.expr, (N.Name, N.Int, N.Float, N.Str, N.Bool)):
            self.error("esta expresión no hace nada", s,
                       hint="¿querías asignar con '='? ¿o llamar a una función con ()?")
        if isinstance(s.expr, N.Binary) and s.expr.op == "==":
            self.error("comparación sin efecto", s, hint="para asignar usa '=' en vez de '=='")
        self.emit(f"{code};")

    def s_Let(self, s):
        if self.find_var(s.name) and s.name in self.fn.scopes[-1].vars:
            pass  # se permite sombrear
        decl = self.resolve_type(s.type) if s.type is not None else None
        if s.value is None:
            if decl is None:
                self.error(f"'{s.name}' necesita un tipo o un valor inicial", s, hint=f"var {s.name}: i32 = 0")
            if not s.mutable:
                self.error(f"una constante 'let' necesita un valor", s, hint="usa 'var' si la asignarás después")
            v = self.declare_local(s.name, decl, True)
            self.emit(f"{self.ctype(decl)} {v.cname} = {self.zero(decl)};")
            if T.is_str(decl):
                self.fn.scopes[-1].cleanups.append([f"lich_str_drop(&{v.cname});"])
            return
        code, t = self.expr(s.value, decl)
        if T.is_void(t):
            self.error("la expresión no devuelve ningún valor", s.value)
        if decl is not None:
            code = self.coerce(code, t, decl, s.value)
            t = decl
        else:
            if t.kind == "nil":
                self.error("no se puede inferir el tipo de 'nil'", s, hint=f"indica el tipo: var {s.name}: *Tipo = nil")
            if T.is_untyped(t):
                t = T.default(t)
        if s.value is not None:
            self.check_auto_copy(s.value, "copiar")
        v = self.declare_local(s.name, t, s.mutable)
        v.node = s
        if T.is_str(t):
            code = f"lich_str_own({code})"
            self.fn.scopes[-1].cleanups.append([f"lich_str_drop(&{v.cname});"])
        self.emit(f"{self.ctype(t)} {v.cname} = {code};")
        implicit = (self.auto_memory and not self.mod.is_std and t.kind in ("list", "map")
                    and is_fresh_collection(s.value))
        if getattr(s, "auto", None) or implicit:
            v.auto = True
            v.used = True
            cl = self.auto_cleanup(v, t, s)
            if cl is not None:
                self.fn.scopes[-1].cleanups.append(cl)

    def module_target(self, tgt):
        """Si el destino de una asignación empieza por módulo.miembro (conf.x, conf.punto.x,
        conf.lista[0]...), devuelve (nombre del módulo, nodo Field del miembro, símbolo)."""
        e = tgt
        while isinstance(e, (N.Field, N.Index)):
            inner = e.obj
            if isinstance(e, N.Field) and isinstance(inner, N.Name) and not self.find_var(inner.name):
                sym = self.mod.scope.get(inner.name)
                if sym and sym[0] == "module":
                    return inner.name, e, sym[1].scope.get(e.name)
            e = inner
        return None

    def s_Assign(self, s):
        tgt = s.target
        # variables de otro módulo: conf.contador = 5 (se permite si es 'var')
        mtgt = self.module_target(tgt)
        if mtgt is not None:
            mname, mfield, msym = mtgt
            full = f"{mname}.{mfield.name}"
            if msym is None:
                self.expr(mfield)          # da el error «el módulo no tiene...» con sugerencias
            elif msym[0] != "var":
                what = {"fn": "una función", "struct": "un tipo", "enum": "un enum", "module": "un módulo"}.get(msym[0], msym[0])
                self.error(f"no se puede asignar a '{full}': es {what}, no una variable", s)
            elif not msym[1].mutable:
                through_ptr = False
                if tgt is not mfield:
                    _, rt = self.expr(mfield)
                    through_ptr = rt.kind == "ptr"
                if not through_ptr:
                    what = "constante" if msym[1].kind == "const" else "inmutable (let)"
                    self.error(f"no se puede modificar '{full}': es {what} en el módulo '{mname}'", s,
                               hint=f"decláralo con 'var {mfield.name} = ...' en el módulo '{mname}' si debe poder cambiarse desde fuera")
        # mutabilidad
        root = self.root_name(tgt)
        if root is not None:
            v = self.find_var(root.name)
            gsym = None if v else self.mod.scope.get(root.name)
            if v is None and gsym and gsym[0] == "var":
                v = gsym[1]
            if v is not None and not v.mutable:
                through_ptr = False
                if isinstance(tgt, N.Field):
                    _, rt = self.expr(root)
                    through_ptr = rt.kind == "ptr"
                if not through_ptr:
                    what = "constante" if v.kind == "const" else "inmutable (let)"
                    self.error(f"no se puede modificar '{root.name}': es {what}", s,
                               hint=f"declárala con 'var {root.name} = ...' si necesitas cambiarla")
        if isinstance(tgt, N.Index):
            _, ot = self.expr(tgt.obj)
            if ot.kind == "ptr" and ot.elem.kind == "map":
                ot = ot.elem
            if ot.kind == "map":
                return self.assign_map(s, tgt, ot)
        if not isinstance(tgt, (N.Name, N.Field, N.Index)) and not (isinstance(tgt, N.Unary) and tgt.op == "*"):
            self.error("no se puede asignar a esta expresión", s)
        if isinstance(tgt, N.Field) and not (mtgt is not None and mtgt[1] is tgt):
            _, ot = self.expr(tgt.obj)
            base = ot.elem if ot.kind == "ptr" and ot.elem.kind == "struct" else ot
            if base.kind == "struct":
                self.resolve_struct(base.info)
                if not any(f[0] == tgt.name for f in base.info.fields):
                    pf = self.find_method(base.info, tgt.name) if base.info.is_class else base.info.methods.get(tgt.name)
                    if pf is not None and "prop" in (pf.node.attrs or []):
                        self.error(f"'{tgt.name}' es una propiedad calculada de {base.info.name}: sólo se puede leer", tgt,
                                   hint="las propiedades (prop) se calculan a partir de los campos; cambia los campos de los que depende")
        lcode, lt = self.expr(tgt)
        if isinstance(tgt, N.Index) and isinstance(tgt.index, N.Range):
            self.error("no se puede asignar a una rebanada", s)
        if s.op == "=":
            self.check_auto_copy(s.value)
            rcode, rt = self.expr(s.value, lt)
            rcode = self.coerce(rcode, rt, lt, s.value)
        else:
            bop = s.op[:-1]
            simple = T.is_num(lt) and bop not in ("**",) and not (bop == "%" and T.is_float(lt))
            if simple:
                rcode, rt = self.expr(s.value, lt)
                if not T.is_num(rt):
                    self.error(f"no se puede aplicar '{s.op}' con {T.tname(rt)}", s)
                if T.is_float(rt) and T.is_int(lt):
                    self.error(f"'{s.op}' mezclaría decimales en un entero", s, hint="convierte con 'as'")
                self.emit(f"{lcode} {s.op} {rcode};")
                return
            rcode, rt = self.expr(N.Binary(bop, tgt, s.value, line=s.line, col=s.col), lt)
            rcode = self.coerce(rcode, rt, lt, s.value)
        if T.is_str(lt):
            is_global_or_local = isinstance(tgt, (N.Name, N.Index)) or (mtgt is not None and mtgt[1] is tgt)
            if is_global_or_local:
                self.emit(f"lich_str_assign(&{lcode}, {rcode});")
            else:
                self.emit(f"{lcode} = lich_str_own({rcode});")
            return
        self.emit(f"{lcode} = {rcode};")

    def assign_map(self, s, tgt, mt):
        mcode, mt0 = self.expr(tgt.obj)
        if mt0.kind == "ptr":
            mcode = f"(*{mcode})"
        if not self.is_lvalue(tgt.obj):
            self.error("el mapa debe ser una variable o campo", s)
        mv = self.addr(tgt.obj, mcode, mt)
        k = self.map_key(mt, tgt.index)
        sfx = "s" if T.is_str(mt.key) else "i"
        vt = self.ctype(mt.val)
        slot = f"(({vt}*)lich_map_slot_{sfx}({mv}, {k}, sizeof({vt})))"
        if s.op == "=":
            rc, rt = self.expr(s.value, mt.val)
            rc = self.coerce(rc, rt, mt.val, s.value)
        else:
            bop = s.op[:-1]
            if not T.is_num(mt.val) and not (T.is_str(mt.val) and bop == "+"):
                self.error(f"'{s.op}' no se puede usar con valores {T.tname(mt.val)}", s)
            rc, rt = self.expr(s.value, mt.val)
            tmpk = self.new_id("k")
            self.emit("{")
            self.ind += 1
            self.emit(f"{vt}* {tmpk} = {slot};")
            res, _ = self.binop(bop, f"(*{tmpk})", mt.val, rc, rt, N.Binary(bop, tgt, s.value, line=s.line, col=s.col))
            if T.is_str(mt.val):
                self.emit(f"lich_str_assign({tmpk}, {res});")
            else:
                self.emit(f"*{tmpk} = {res};")
            self.ind -= 1
            self.emit("}")
            return
        tmp = self.new_id("v")
        self.emit("{")
        self.ind += 1
        self.emit(f"{vt} {tmp} = {rc};")
        if T.is_str(mt.val):
            self.emit(f"lich_str_assign({slot}, {tmp});")
        else:
            self.emit(f"*{slot} = {tmp};")
        self.ind -= 1
        self.emit("}")

    def cond(self, e):
        c, t = self.expr(e)
        if t != T.BOOL:
            hint = None
            if T.is_num(t):
                hint = "compara explícitamente: x != 0"
            elif t.kind == "ptr":
                hint = "compara con nil: p != nil"
            elif T.is_str(t):
                hint = "usa not texto.is_empty()"
            self.error(f"la condición debe ser bool, no {T.tname(t)}", e, hint=hint)
        return c

    def s_If(self, s):
        for i, (c, body) in enumerate(s.branches):
            cc = self.cond(c)
            self.emit(f"{'if' if i == 0 else '} else if'} ({cc}) {{")
            self.ind += 1
            self.block(body)
            self.ind -= 1
        if s.other is not None:
            self.emit("} else {")
            self.ind += 1
            self.block(s.other)
            self.ind -= 1
        self.emit("}")

    def loop_pre(self):
        if self.fn.mark and self.fn.loop_alloc[-1]:
            self.emit("lich_temp_restore(lich_tm);")

    def s_While(self, s):
        self.fn.loop_alloc.append(may_alloc_temp(s.body) or may_alloc_temp(s.cond))
        self.emit(f"while ({self.cond(s.cond)}) {{")
        self.ind += 1
        self.block(s.body, is_loop=True, pre=self.loop_pre)
        self.ind -= 1
        self.emit("}")
        self.fn.loop_alloc.pop()

    def s_Loop(self, s):
        self.fn.loop_alloc.append(may_alloc_temp(s.body))
        self.emit("for (;;) {")
        self.ind += 1
        self.block(s.body, is_loop=True, pre=self.loop_pre)
        self.ind -= 1
        self.emit("}")
        self.fn.loop_alloc.pop()

    def s_For(self, s):
        self.fn.loop_alloc.append(may_alloc_temp(s.body))
        try:
            self._for(s)
        finally:
            self.fn.loop_alloc.pop()

    def _for(self, s):
        it = s.iter
        self.emit("{")
        self.ind += 1
        self.push_scope()
        if isinstance(it, N.Range):
            self.for_range(s, it)
        else:
            code, t = self.expr(it)
            if s.step is not None:
                self.error("'by' sólo se usa con rangos (for i in 0..10 by 2)", s.step)
            if t.kind == "list":
                self.for_list(s, it, code, t)
            elif t.kind == "arr":
                self.for_arr(s, it, code, t)
            elif T.is_str(t):
                self.for_str(s, code)
            elif t.kind == "map":
                self.for_map(s, it, code, t)
            elif T.is_int(t):
                self.error("no se puede recorrer un número", it, hint=f"usa un rango: for i in 0..{self.expr_src(it)}")
            else:
                self.error(f"no se puede recorrer un valor de tipo {T.tname(t)}", it)
        self.pop_scope()
        self.ind -= 1
        self.emit("}")

    def for_range(self, s, r):
        if r.start is None or r.end is None:
            self.error("el rango de un for necesita inicio y fin", r)
        a, at = self.expr(r.start)
        b, bt = self.expr(r.end, at if not T.is_untyped(at) else None)
        if not (T.is_int(at) and T.is_int(bt)):
            self.error("los rangos de 'for' deben ser de enteros", r,
                       hint="para decimales usa while")
        ty = T.default(self.unify_num(at, bt))
        ct = self.ctype(ty)
        endv = self.new_id("end")
        self.emit(f"{ct} {endv} = {b};")
        if s.var2 is not None:
            self.error("un for sobre un rango sólo admite una variable", s)
        v = self.declare_local(s.var1, ty, False, borrowed=True)
        cmp_ = "<=" if r.inclusive else "<"
        if s.step is None:
            inc = f"{v.cname}++"
            cond = f"{v.cname} {cmp_} {endv}"
        else:
            st, stt = self.expr(s.step, ty)
            if not T.is_int(stt):
                self.error("el paso 'by' debe ser entero", s.step)
            sv = self.const_eval(s.step)
            if sv == 0:
                self.error("el paso no puede ser 0", s.step)
            inc = f"{v.cname} += {st}"
            if sv is not None and sv < 0:
                cond = f"{v.cname} {'>=' if r.inclusive else '>'} {endv}"
            elif sv is not None:
                cond = f"{v.cname} {cmp_} {endv}"
            else:
                stv = self.new_id("st")
                self.emit(f"{ct} {stv} = {st};")
                inc = f"{v.cname} += {stv}"
                cond = (f"({stv} > 0 ? {v.cname} {cmp_} {endv} : "
                        f"{v.cname} {'>=' if r.inclusive else '>'} {endv})")
        self.emit(f"for ({ct} {v.cname} = {a}; {cond}; {inc}) {{")
        self.ind += 1
        self.block(s.body, is_loop=True, pre=self.loop_pre)
        self.ind -= 1
        self.emit("}")

    def for_list(self, s, it, code, t):
        lv = self.new_id("l")
        iv = self.new_id("i")
        self.emit(f"lich_list {lv} = {code};")
        ct = self.ctype(t.elem)
        self.emit(f"for (int64_t {iv} = 0; {iv} < {lv}.len; {iv}++) {{")
        self.ind += 1

        def pre():
            if s.var2 is not None:
                vi = self.declare_local(s.var1, T.I64, False, borrowed=True)
                self.emit(f"int64_t {vi.cname} = {iv};")
                vx = self.declare_local(s.var2, t.elem, False, borrowed=True)
            else:
                vx = self.declare_local(s.var1, t.elem, False, borrowed=True)
            self.emit(f"{ct} {vx.cname} = (({ct}*){lv}.data)[{iv}];")
            self.loop_pre()

        self.block(s.body, is_loop=True, pre=pre)
        self.ind -= 1
        self.emit("}")

    def for_arr(self, s, it, code, t):
        av = self.new_id("a")
        iv = self.new_id("i")
        ct = self.ctype(t)
        if self.is_lvalue(it):
            self.emit(f"{ct}* {av} = &({code});")
        else:
            self.emit(f"{ct}* {av} = ({ct}[]){{{code}}};")
        et = self.ctype(t.elem)
        self.emit(f"for (int64_t {iv} = 0; {iv} < {t.n}; {iv}++) {{")
        self.ind += 1

        def pre():
            if s.var2 is not None:
                vi = self.declare_local(s.var1, T.I64, False, borrowed=True)
                self.emit(f"int64_t {vi.cname} = {iv};")
                vx = self.declare_local(s.var2, t.elem, False, borrowed=True)
            else:
                vx = self.declare_local(s.var1, t.elem, False, borrowed=True)
            self.emit(f"{et} {vx.cname} = {av}->a[{iv}];")
            self.loop_pre()

        self.block(s.body, is_loop=True, pre=pre)
        self.ind -= 1
        self.emit("}")

    def for_str(self, s, code):
        sv = self.new_id("s")
        iv = self.new_id("i")
        self.emit(f"lich_str {sv} = lich_str_own({code});")
        self.fn.scopes[-1].cleanups.append([f"lich_str_drop(&{sv});"])
        self.emit(f"for (int64_t {iv} = 0; {iv} < {sv}.len; {iv}++) {{")
        self.ind += 1

        def pre():
            if s.var2 is not None:
                vi = self.declare_local(s.var1, T.I64, False, borrowed=True)
                self.emit(f"int64_t {vi.cname} = {iv};")
                vx = self.declare_local(s.var2, T.U8, False, borrowed=True)
            else:
                vx = self.declare_local(s.var1, T.U8, False, borrowed=True)
            self.emit(f"uint8_t {vx.cname} = (uint8_t){sv}.ptr[{iv}];")
            self.loop_pre()

        self.block(s.body, is_loop=True, pre=pre)
        self.ind -= 1
        self.emit("}")

    def for_map(self, s, it, code, t):
        mv = self.new_id("m")
        iv = self.new_id("i")
        self.emit(f"const lich_map* {mv} = {self.addr(it, code, t)};")
        self.emit(f"for (int64_t {iv} = lich_map_next({mv}, 0); {iv} >= 0; {iv} = lich_map_next({mv}, {iv} + 1)) {{")
        self.ind += 1

        def pre():
            vk = self.declare_local(s.var1, t.key, False, borrowed=True)
            if T.is_str(t.key):
                self.emit(f"lich_str {vk.cname} = *lich_map_key_s({mv}, {iv});")
            else:
                self.emit(f"{self.ctype(t.key)} {vk.cname} = ({self.ctype(t.key)})*lich_map_key_i({mv}, {iv});")
            if s.var2 is not None:
                vv = self.declare_local(s.var2, t.val, False, borrowed=True)
                cv = self.ctype(t.val)
                self.emit(f"{cv} {vv.cname} = *({cv}*)lich_map_val({mv}, {iv});")
            self.loop_pre()

        self.block(s.body, is_loop=True, pre=pre)
        self.ind -= 1
        self.emit("}")

    def s_Match(self, s):
        code, t = self.expr(s.subject)
        t = T.default(t)
        mv = self.new_id("m")
        self.emit("{")
        self.ind += 1
        self.emit(f"{self.ctype(t)} {mv} = {code};")
        first = True
        has_default = False
        covered = set()
        for pats, body in s.arms:
            if pats is None:
                has_default = True
                if first:
                    self.emit("{")
                else:
                    self.emit("} else {")
            else:
                conds = []
                for p in pats:
                    if isinstance(p, N.Range):
                        if p.start is None or p.end is None:
                            self.error("los rangos en match necesitan inicio y fin", p)
                        a, at = self.expr(p.start, t)
                        b, bt = self.expr(p.end, t)
                        if not (T.is_num(t) and T.is_num(at) and T.is_num(bt)):
                            self.error("los rangos en match sólo funcionan con números", p)
                        conds.append(f"({mv} >= {a} && {mv} {'<=' if p.inclusive else '<'} {b})")
                    else:
                        pc, pt = self.expr(p, t)
                        if t.kind == "enum" and isinstance(p, (N.EnumShort, N.Field)):
                            covered.add(getattr(p, "name", None))
                        c, _ = self.binop("==", mv, t, pc, pt, N.Binary("==", s.subject, p, line=p.line, col=p.col))
                        conds.append(c)
                kw = "if" if first else "} else if"
                self.emit(f"{kw} ({' || '.join(conds)}) {{")
            self.ind += 1
            self.block(body)
            self.ind -= 1
            first = False
        if not first:
            self.emit("}")
        if t.kind == "enum" and not has_default:
            missing = [n for n, _ in t.info.variants if n not in covered]
            if missing:
                self.warn(f"match no cubre {', '.join(missing)} de {t.info.name}", s, "W0003", hint="añade los casos que faltan o una rama _ =>")
        self.ind -= 1
        self.emit("}")

    def s_Every(self, s):
        """every 2s => ...   /   after 3s => ...   (temporizadores sin variables)"""
        ic, it = self.expr(s.interval, T.F64)
        if not T.is_num(it):
            self.error(f"'{'after' if s.once else 'every'}' necesita un tiempo en segundos (p. ej. 2s, 500ms, 1.5)",
                       s.interval)
        tv = self.new_id("ev")
        self.emit("{")
        self.ind += 1
        self.emit(f"static double {tv} = -1.0;")
        self.emit("double lich_now = lich_clock();")
        if s.once:
            dv = self.new_id("evd")
            self.emit(f"static int {dv} = 0;")
            self.emit(f"if ({tv} < 0) {tv} = lich_now;")
            self.emit(f"if (!{dv} && lich_now - {tv} >= (double)({ic})) {{")
            self.ind += 1
            self.emit(f"{dv} = 1;")
        else:
            iv = self.new_id("evi")
            self.emit(f"double {iv} = (double)({ic});")
            self.emit(f"if ({tv} < 0) {tv} = lich_now + {iv};")
            self.emit(f"if (lich_now >= {tv}) {{")
            self.ind += 1
            self.emit(f"{tv} += {iv}; if ({tv} < lich_now) {tv} = lich_now + {iv};")
        self.block(s.body)
        self.ind -= 1
        self.emit("}")
        self.ind -= 1
        self.emit("}")

    def s_Repeat(self, s):
        """repeat 3 => ...  (bucle sin variable)"""
        cc, ct = self.expr(s.count, T.I64)
        if not T.is_int(ct):
            self.error("repeat necesita un número entero de veces", s.count)
        rv = self.new_id("rep")
        self.fn.loop_alloc.append(may_alloc_temp(s.body))
        self.emit(f"for (int64_t {rv} = 0, {rv}_n = (int64_t)({cc}); {rv} < {rv}_n; {rv}++) {{")
        self.ind += 1
        self.block(s.body, is_loop=True, pre=self.loop_pre)
        self.ind -= 1
        self.emit("}")
        self.fn.loop_alloc.pop()

    def s_Swap(self, s):
        for x in (s.a, s.b):
            if not self.is_lvalue(x):
                self.error("swap necesita dos variables, campos o elementos", x)
        ac, at = self.expr(s.a)
        bc, bt = self.expr(s.b)
        if at is not bt:
            self.error(f"swap necesita dos valores del mismo tipo ({T.tname(at)} y {T.tname(bt)})", s)
        tv = self.new_id("sw")
        self.emit(f"{{ {self.ctype(at)} {tv} = {ac}; {ac} = {bc}; {bc} = {tv}; }}")

    def s_Defer(self, s):
        lines = self.capture(lambda: self.stmt(s.stmt))
        self.fn.scopes[-1].cleanups.append(lines)

    def s_Contract(self, s):
        """requires: se comprueba al entrar · ensures: se comprueba en cada return (con 'result')."""
        if s.kind == "ensures":
            return      # se comprueba en check_ensures()
        self.emit_contract(s, "precondición (requires)")

    def emit_contract(self, s, what):
        c, t = self.expr(s.cond)
        if t != T.BOOL:
            self.error(f"la condición de '{s.kind}' debe ser bool, no {T.tname(t)}", s.cond)
        src = self.expr_src(s.cond)
        fn_name = self.fn.name if self.fn else "?"
        if s.msg is not None:
            mc, mt = self.expr(s.msg)
            if not T.is_str(mt):
                self.error(f"el mensaje de '{s.kind}' debe ser un texto", s.msg)
            self.emit(f"LICH_CONTRACT({c}, {c_string(what + ' incumplida en ' + fn_name + ': ' + src)}, lich_str_cstr({mc}));")
        else:
            self.emit(f"LICH_CONTRACT({c}, {c_string(what + ' incumplida en ' + fn_name + ': ' + src)}, NULL);")

    def check_ensures(self, rv, ret):
        if not self.fn.ensures:
            return
        self.push_scope()
        if rv is not None:
            self.fn.scopes[-1].vars["result"] = VarInfo("result", rv, ret, False, borrowed=True)
        for st in self.fn.ensures:
            self.emit_contract(st, "postcondición (ensures)")
        self.pop_scope()

    def s_Return(self, s):
        ret = self.fn.ret
        if getattr(self.fn, "ensures", None) and s.value is not None and not T.is_void(ret):
            code, t = self.expr(s.value, ret)
            code = self.coerce(code, t, ret, s.value, "el valor devuelto")
            rv = self.new_id("result")
            self.emit(f"{self.ctype(ret)} {rv} = {code};")
            self.check_ensures(rv, ret)
            s = N.Return(N.Name("__lich_ensured", line=s.line, col=s.col), line=s.line, col=s.col)
            self.fn.scopes[-1].vars["__lich_ensured"] = VarInfo("__lich_ensured", rv, ret, False, borrowed=True)
        elif getattr(self.fn, "ensures", None):
            self.check_ensures(None, None)
        all_cleanups = any(sc.cleanups for sc in self.fn.scopes)
        if s.value is None:
            if not T.is_void(ret):
                self.error(f"esta función debe devolver un valor de tipo {T.tname(ret)}", s)
            for sc in reversed(self.fn.scopes):
                self.emit_cleanups(sc)
            self.emit("return;")
            return
        if T.is_void(ret):
            code, t = self.expr(s.value)
            if not T.is_void(t):
                self.error("esta función no devuelve valores (no tiene -> Tipo)", s,
                           hint="añade el tipo de retorno: fn nombre() -> i32")
            self.emit(f"{code};")
            for sc in reversed(self.fn.scopes):
                self.emit_cleanups(sc)
            self.emit("return;")
            return
        code, t = self.expr(s.value, ret)
        code = self.coerce(code, t, ret, s.value, "el valor devuelto")
        if T.is_str(ret):
            code = f"lich_str_ret({code})"
        moved = None
        if isinstance(s.value, N.Name):
            mv = self.find_var(s.value.name)
            if mv is not None and getattr(mv, "auto", False):
                moved = mv.name      # return mueve el valor auto: no se libera
        if all_cleanups:
            rv = self.new_id("ret")
            self.emit(f"{self.ctype(ret)} {rv} = {code};")
            for sc in reversed(self.fn.scopes):
                self.emit_cleanups(sc, skip=moved)
            self.emit(f"return {rv};")
        else:
            self.emit(f"return {code};")

    def loop_exit(self, s, kw):
        for sc in reversed(self.fn.scopes):
            self.emit_cleanups(sc)
            if sc.is_loop:
                self.emit(f"{kw};")
                return
        self.error(f"'{kw}' fuera de un bucle", s)

    def s_Break(self, s):
        self.loop_exit(s, "break")

    def s_Continue(self, s):
        self.loop_exit(s, "continue")

    # ============================================================ funciones
    def gen_function(self, fi):
        self.resolve_fn(fi)
        self.mod = fi.mod
        d = fi.node
        ctx = FnCtx(fi.ret, fi.name)
        ctx.unchecked = "unchecked" in (getattr(d, "attrs", None) or [])
        self.fn = ctx
        self.cur_owner = fi.owner
        self.out = []
        self.ind = 1
        self.push_scope()
        cparams = []
        for nm, t in fi.params:
            if nm == "self":
                ctx.scopes[-1].vars["self"] = VarInfo("self", "self", t, False, borrowed=True)
                cparams.append(f"{self.ctype(t)} self")
            else:
                v = self.declare_local(nm, t, False, borrowed=True)
                v.is_param = True
                cparams.append(f"{self.ctype(t)} {v.cname}")
        if self.trace:
            label = fi.name if fi.name != "test" else "test"
            if fi.owner is not None:
                label = f"{fi.owner.name}.{fi.name}"
            if fi.mod.name != "main":
                label = f"{fi.mod.name}.{label}"
            self.emit_line_dir(d)
            self.emit(f"LICH_FRAME({c_string(label)});")
            ctx.framed = True
            if fi.owner is not None and fi.owner.is_class and fi.has_self:
                self.emit(f"if (!self) lich_nil_call({c_string(label)}, LICH_LOC);")
        if "abstract" in (getattr(d, "attrs", None) or []):
            if fi.owner is None or not fi.owner.is_class:
                self.error(f"'{fi.name}' no tiene cuerpo: sólo los métodos de una clase pueden ser abstractos", d,
                           hint="escribe el cuerpo de la función debajo, indentado")
            self.emit(f'lich_panic(LICH_LOC, "el método abstracto \'%s\' no está implementado en la clase de este objeto", '
                      f'{c_string(fi.owner.name + "." + fi.name)});')
        ctx.ensures = [st for st in (d.body or []) if isinstance(st, N.Contract) and st.kind == "ensures"]
        if has_loop(d.body):
            ctx.mark = True
            self.emit("int64_t lich_tm = lich_temp_mark();")
        ended = None
        for st in (d.body or []):
            if ended is not None:
                self.warn("este código nunca se ejecuta", st, "W0002",
                          hint=f"está después de un '{ended}'")
                ended = None
            self.stmt(st)
            if isinstance(st, (N.Return, N.Break, N.Continue)):
                ended = type(st).__name__.lower()
        last = d.body[-1] if d.body else None
        if ctx.ensures and T.is_void(fi.ret) and not isinstance(last, N.Return):
            self.check_ensures(None, None)
        self.pop_scope()
        if not T.is_void(fi.ret) and not isinstance(last, N.Return) and "abstract" not in (getattr(d, "attrs", None) or []):
            self.emit(f'lich_panic(LICH_LOC, "la función \'%s\' terminó sin devolver un valor", {c_string(fi.name)});')
        attrs = list(getattr(d, "attrs", None) or [])
        quals = "static "
        if "export" in attrs:
            quals = "LICH_EXPORT "
            self.exports.append((fi, cparams))
        if "inline" in attrs:
            quals += "inline __attribute__((always_inline)) "
        if "noinline" in attrs:
            quals += "__attribute__((noinline)) "
        if "hot" in attrs:
            quals += "__attribute__((hot)) "
        if "cold" in attrs:
            quals += "__attribute__((cold)) "
        sig = f"{quals}{self.ctype(fi.ret)} {fi.cname}({', '.join(cparams) or 'void'})"
        self.protos.append(sig + ";")
        body = [sig + " {"] + self.out + ["}"]
        self.bodies.append("\n".join(body))
        self.fn = None
        self.cur_owner = None

    def gen_extern(self, fi):
        self.resolve_fn(fi)
        if fi.mod.has_cinclude:
            return
        ps = [self.ctype(t) for _, t in fi.params]
        if fi.variadic:
            ps.append("...")
        self.protos.append(f"extern {self.ctype(fi.ret)} {fi.cname}({', '.join(ps) or 'void'}) "
                           f"__asm__(LICH_SYM(\"{fi.name}\"));")

    def gen_test(self, m, d):
        self.mod = m
        self.uid += 1
        fi = FnInfo(f"test{self.uid}", f"lich_test{self.uid}", m, N.FnDecl(
            "test", [], None, d.body, False, False, None, None, line=d.line, col=d.col))
        fi.ret = T.VOID
        self.gen_function(fi)
        self.tests.append((d.name, fi.cname))

    def gen_globals(self, m):
        self.mod = m
        for d in m.ast.decls:
            if isinstance(d, (N.ConstDecl, N.GlobalDecl)):
                v = m.scope[d.name][1]
                self.ensure_global_type(v)

    def global_init(self, v):
        d = v.node
        self.mod = v.mod
        ct = self.ctype(v.type)
        if d.value is None:
            return f"static {ct} {v.cname};", None
        ctx = FnCtx(T.VOID, "init")
        self.fn = ctx
        ctx.scopes.append(Scope())
        self.out = []
        code, t = self.expr(d.value, v.type)
        code = self.coerce(code, t, v.type, d.value)
        self.fn = None
        if v.kind == "const" and (T.is_num(v.type) or v.type == T.BOOL) and \
                isinstance(d.value, (N.Int, N.Float, N.Bool, N.Unary)) and not self.out:
            return f"static const {ct} {v.cname} = {code};", None
        if T.is_str(v.type):
            code = f"lich_str_own({code})"
        return f"static {ct} {v.cname};", f"    {v.cname} = {code};"

    # ============================================================ programa
    def compile(self):
        entry_mod = self.load(self.entry, "main")
        for m in self.order:
            self.declare(m)
        for m in self.order:
            self.bind_uses(m)
        for info in self.structs:
            self.resolve_struct(info)
        for info in self.enums:
            self.resolve_enum(info)
        for info in self.ifaces:
            self.resolve_iface(info)
        for info in self.structs:
            if info.is_class:
                self.ensure_class(info)
        for info in self.structs:
            if info.is_class:
                self.check_ifaces(info)
        for m in self.order:
            self.gen_globals(m)
        main_fn = None
        sym = entry_mod.scope.get("main")
        if sym and sym[0] == "fn":
            main_fn = sym[1]
        if not (self.test_mode or self.bench_mode or self.lib_mode) and main_fn is None:
            self.mod = entry_mod
            raise LichError("el programa no tiene una función 'main'", entry_mod.path, 1, 1,
                            hint="añade:\n\nfn main()\n    print(\"¡Hola!\")")
        # funciones y métodos (se recogen hasta 12 errores antes de parar)
        errors = []

        def guarded(fn_, *a):
            try:
                fn_(*a)
            except LichError as ex:
                errors.append(ex)
                self.fn = None
                self.ind = 0
                if len(errors) >= 12:
                    raise MultiError(errors)

        for m in self.order:
            for d in m.ast.decls:
                if isinstance(d, N.FnDecl):
                    fi = m.scope[d.name][1]
                    if fi.is_extern:
                        guarded(self.gen_extern, fi)
                    else:
                        guarded(self.gen_function, fi)
                elif isinstance(d, N.StructDecl):
                    info = m.scope[d.name][1]
                    for fi in info.methods.values():
                        guarded(self.gen_function, fi)
                elif isinstance(d, N.TestDecl) and self.test_mode and (not m.is_std or m is entry_mod):
                    guarded(self.gen_test, m, d)
        if self.bench_mode:
            for m, d in self.benches:
                if m.is_std and m is not entry_mod:
                    continue
                self.mod = m
                self.uid += 1
                fi = FnInfo(f"bench{self.uid}", f"lich_bench{self.uid}", m, N.FnDecl(
                    "bench", [], None, d.body, False, False, None, None, line=d.line, col=d.col))
                fi.ret = T.VOID
                guarded(self.gen_function, fi)
                self.bench_fns.append((d.name, fi.cname))
        if len(errors) == 1:
            raise errors[0]
        if errors:
            raise MultiError(errors)
        # globales
        gdecls, ginits = [], []
        for m in self.order:
            for d in m.ast.decls:
                if isinstance(d, (N.ConstDecl, N.GlobalDecl)):
                    v = m.scope[d.name][1]
                    decl, init = self.global_init(v)
                    gdecls.append(decl)
                    if init:
                        ginits.append(init)
        if main_fn is not None:
            self.resolve_fn(main_fn)
        self.gen_class_tables()
        self.flush_fmt()
        return self.assemble(main_fn, gdecls, ginits)

    def assemble(self, main_fn, gdecls, ginits):
        L = ["/* Generado por el compilador de Lich. No editar a mano. */",
             "#include \"lich_rt.h\""]
        for h in self.cincludes:
            L.append(f"#include {h}" if h.startswith("<") else f'#include "{h}"')
        L.append("")
        for k, data in enumerate(self.embeds):     # archivos incrustados con embed()
            L.append(f"static const unsigned char lich_embed_{k}[{len(data) + 1}] = {{")
            for i in range(0, len(data), 32):
                L.append("    " + ",".join(str(b) for b in data[i:i + 32]) + ",")
            L.append("    0 };")
        # declaraciones adelantadas
        for info in self.structs:
            if info.is_extern and info.mod.has_cinclude:
                continue
            L.append(f"typedef struct {info.cname} {info.cname};")
        # ctype() puede registrar más tipos mientras se emiten; iterar hasta estabilizar
        for info in self.enums:
            L.append(f"typedef int32_t {info.cname};")
            vals = ", ".join(f"{info.cname}__{n} = {v}" for n, v in info.variants)
            L.append(f"enum {{ {vals} }};")
        struct_defs = []
        emitted = set()

        def emit_def(t):
            if t.id in emitted:
                return
            if t.kind == "struct":
                info = t.info
                if info.is_extern and info.mod.has_cinclude:
                    emitted.add(t.id)
                    return
                emitted.add(t.id)
                for _, ft, _, _ in info.fields:
                    if ft.kind in ("struct", "arr"):
                        emit_def(ft)
                fl = [f"    {self.decl_c(ft, cn)};" for _, ft, _, cn in info.fields]
                if info.is_class:
                    fl.insert(0, "    const lich_vt* lich_vt_;")
                fl = fl or ["    char _vacio;"]
                struct_defs.append(f"struct {info.cname} {{\n" + "\n".join(fl) + "\n};")
            elif t.kind == "arr":
                emitted.add(t.id)
                if t.elem.kind in ("struct", "arr"):
                    emit_def(t.elem)
                name = self.ctype(t)
                struct_defs.append(f"struct {name} {{ {self.decl_c(t.elem, f'a[{t.n}]')}; }};")

        for info in self.structs:
            for _, ft, _, _ in info.fields:
                self.ctype(ft)
        done_arr = set()
        while True:
            pending = [n for n in self.arr_types if n not in done_arr]
            if not pending:
                break
            for n in pending:
                done_arr.add(n)
                self.ctype(self.arr_types[n].elem)
        fn_lines = []
        seen_fn = set()
        while True:
            pend = [k for k in self.fn_typedefs if k not in seen_fn]
            if not pend:
                break
            for k in pend:
                seen_fn.add(k)
                name, t = self.fn_typedefs[k]
                ps = ", ".join(self.ctype(p) for p in t.params) or "void"
                if t.variadic:
                    ps += ", ..."
                fn_lines.append(f"typedef {self.ctype(t.ret)} (*{name})({ps});")
        # typedefs de arreglos fijos después de registrar los tipos de función
        for n in list(self.arr_types):
            L.append(f"typedef struct {n} {n};")
        L += fn_lines
        for info in self.structs:
            emit_def(T.struct(info))
        for n, t in list(self.arr_types.items()):
            emit_def(t)
        L += struct_defs
        L.append("")
        L += gdecls
        L.append("")
        L += self.protos
        L.append("")
        L += getattr(self, "class_vtables", [])
        L += self.class_tables
        L += self.lambdas
        L += self.bodies
        L += self.fmt_bodies
        L.append("")
        L.append("static void lich_init_globals(void) {")
        L += ginits
        L.append("}")
        L.append("")
        if self.lib_mode:
            L.append("__attribute__((constructor)) static void lich_lib_init(void) {")
            L.append("    lich_rt_init(0, NULL);")
            L.append("    lich_init_globals();")
            L.append("}")
            return "\n".join(x for x in L if x is not None) + "\n"
        L.append("int main(int argc, char** argv) {")
        L.append("    lich_rt_init(argc, argv);")
        L.append("    lich_init_globals();")
        if self.bench_mode:
            L.append('    printf("\\n");')
            for name, cfn in self.bench_fns:
                L.append(f"    lich_bench_run({c_string(name)}, {cfn});")
            L.append('    if (%d == 0) printf("  (no hay bloques bench)\\n");' % len(self.bench_fns))
            L.append("    return 0;")
            L.append("}")
            return "\n".join(x for x in L if x is not None) + "\n"
        if self.test_mode:
            L.append("    int passed = 0;")
            for name, cfn in self.tests:
                L.append(f"    passed += lich_test_run({c_string(name)}, {cfn});")
            L.append(f"    return lich_test_summary(passed, {len(self.tests)});")
        else:
            call_args = self.main_cli(main_fn, L)
            if T.is_void(main_fn.ret):
                L.append(f"    {main_fn.cname}({call_args});")
                L.append("    lich_rt_exit();")
                L.append("    return 0;")
            else:
                L.append(f"    int r = (int){main_fn.cname}({call_args});")
                L.append("    lich_rt_exit();")
                L.append("    return r;")
        L.append("}")
        return "\n".join(x for x in L if x is not None) + "\n"

    def main_cli(self, main_fn, L):
        """fn main(archivo: str, veces: int = 1, verbose: bool = false): la línea de órdenes
        se analiza sola (posicionales, --nombre valor, --bandera, --help, errores claros)."""
        if not main_fn.params:
            return ""
        nombres, tipos, defs, args = [], [], [], []
        decl = main_fn.node
        for i, (pname, pt) in enumerate(main_fn.params):
            dflt = main_fn.defaults[i][0] if i < len(main_fn.defaults) else None
            if T.is_str(pt):
                kind, conv = "str", f"lich_cli_str({i})"
            elif pt == T.BOOL:
                kind, conv = "bool", f"lich_cli_bool({i})"
            elif pt in (T.F64, T.F32):
                kind, conv = "float", f"({self.ctype(pt)})lich_cli_float({i})"
            elif T.is_int(pt):
                kind, conv = "int", f"({self.ctype(pt)})lich_cli_int({i})"
            elif pt.kind == "list" and T.is_str(pt.elem) and i == len(main_fn.params) - 1:
                kind, conv = "list", "lich_cli_rest()"
            else:
                self.error(f"el parámetro '{pname}' de main debe ser str, int, float, bool o [str] (el último)", decl,
                           hint="main recibe los argumentos de la línea de órdenes")
            if dflt is None or kind == "list":
                dv = "NULL" if kind != "bool" else '"0"'
            elif isinstance(dflt, (N.Int, N.Float)):
                dv = c_string(str(dflt.value))
            elif isinstance(dflt, N.Bool):
                dv = '"1"' if dflt.value else '"0"'
            elif isinstance(dflt, N.Str) and all(isinstance(p, str) for p in dflt.parts):
                dv = c_string("".join(dflt.parts))
            elif isinstance(dflt, N.Unary) and dflt.op == "-" and isinstance(dflt.expr, (N.Int, N.Float)):
                dv = c_string("-" + str(dflt.expr.value))
            else:
                self.error(f"el valor por defecto de '{pname}' en main debe ser un literal (número, texto o true/false)", decl)
            nombres.append(c_string(pname.replace("_", "-")))
            tipos.append(c_string(kind))
            defs.append(dv)
            args.append(conv)
        n = len(nombres)
        doc = getattr(decl, "doc", None) or ""
        if not doc:      # comentarios ## justo encima de fn main
            try:
                with open(self.mod.path, encoding="utf-8") as fh:
                    lineas = fh.read().split("\n")
                j = decl.line - 2
                partes = []
                while j >= 0 and lineas[j].strip().startswith("##"):
                    partes.insert(0, lineas[j].strip()[2:].strip())
                    j -= 1
                doc = "\n".join(partes)
            except (OSError, AttributeError):
                doc = ""
        L.append(f"    static const char* cli_n[] = {{ {', '.join(nombres)} }};")
        L.append(f"    static const char* cli_k[] = {{ {', '.join(tipos)} }};")
        L.append(f"    static const char* cli_d[] = {{ {', '.join(defs)} }};")
        L.append(f"    lich_cli_parse(argc, argv, {n}, cli_n, cli_k, cli_d, {c_string(doc)});")
        return ", ".join(args)

    def decl_c(self, t, name):
        return f"{self.ctype(t)} {name}"


FRESH_METHODS = {"split", "lines", "words", "chars", "keys", "values", "clone", "filter", "map", "slice"}


def is_fresh_collection(e):
    """¿La expresión crea una lista/mapa NUEVO (que nadie más comparte)?"""
    if isinstance(e, (N.ListLit, N.MapLit)):
        return True
    return isinstance(e, N.Call) and isinstance(e.fn, N.Field) and e.fn.name in FRESH_METHODS


def compile_file(entry, std_dir, search_dirs=(), test_mode=False, mode=None, auto_memory=False):
    c = Compiler(entry, std_dir, search_dirs, test_mode)
    c.auto_memory = auto_memory
    c.bench_mode = mode == "bench"
    c.lib_mode = mode == "lib"
    code = c.compile()
    return code, c


def export_header(comp, name):
    """Cabecera C para usar una biblioteca de Lich desde C, C++, C#, Python (ctypes)..."""
    g = name.upper().replace("-", "_")
    L = [f"/* {name}.h — generado por Lich. Biblioteca nativa: enlaza {name}.dll / lib{name}.so */",
         f"#ifndef {g}_H", f"#define {g}_H", "#include <stdint.h>", "#include <stdbool.h>",
         "#ifdef __cplusplus", 'extern "C" {', "#endif",
         "#ifndef LICH_RT_H",
         "typedef struct { const char* ptr; int64_t len; int64_t own; } lich_str;",
         "typedef struct { void* data; int64_t len, cap, esize; } lich_list;",
         "#endif"]
    for fi, cparams in comp.exports:
        L.append(f"{comp.ctype(fi.ret)} {fi.cname}({', '.join(cparams) or 'void'});")
    L += ["#ifdef __cplusplus", "}", "#endif", f"#endif"]
    return "\n".join(L) + "\n"
