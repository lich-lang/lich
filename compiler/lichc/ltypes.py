"""Sistema de tipos de Lich."""

INTS = {
    "i8": (8, True), "i16": (16, True), "i32": (32, True), "i64": (64, True),
    "u8": (8, False), "u16": (16, False), "u32": (32, False), "u64": (64, False),
}
FLOATS = {"f32": 32, "f64": 64}
ALIASES = {"int": "i64", "uint": "u64", "float": "f64", "byte": "u8", "usize": "u64", "isize": "i64"}
C_PRIM = {
    "i8": "int8_t", "i16": "int16_t", "i32": "int32_t", "i64": "int64_t",
    "u8": "uint8_t", "u16": "uint16_t", "u32": "uint32_t", "u64": "uint64_t",
    "f32": "float", "f64": "double", "bool": "bool", "str": "lich_str",
    "cstr": "const char*", "void": "void",
}

_interned = {}


class Type:
    __slots__ = ("kind", "name", "elem", "key", "val", "n", "params", "ret", "variadic", "info", "id")

    def __init__(self, kind, name=None, elem=None, key=None, val=None, n=None,
                 params=None, ret=None, variadic=False, info=None):
        self.kind = kind
        self.name = name
        self.elem = elem
        self.key = key
        self.val = val
        self.n = n
        self.params = params
        self.ret = ret
        self.variadic = variadic
        self.info = info
        self.id = None

    def __repr__(self):
        return tname(self)


def _intern(t, ident):
    if ident in _interned:
        return _interned[ident]
    t.id = ident
    _interned[ident] = t
    return t


def prim(name):
    name = ALIASES.get(name, name)
    return _intern(Type("prim", name=name), "p:" + name)


def ptr(elem):
    return _intern(Type("ptr", elem=elem), f"*{elem.id}")


def list_(elem):
    return _intern(Type("list", elem=elem), f"[{elem.id}]")


def arr(elem, n):
    return _intern(Type("arr", elem=elem, n=n), f"[{elem.id};{n}]")


def map_(k, v):
    return _intern(Type("map", key=k, val=v), f"{{{k.id}:{v.id}}}")


def fn(params, ret, variadic=False):
    ident = "fn(" + ",".join(p.id for p in params) + (",..." if variadic else "") + ")->" + ret.id
    return _intern(Type("fn", params=tuple(params), ret=ret, variadic=variadic), ident)


def struct(info):
    return _intern(Type("struct", info=info, name=info.name), "s:" + info.cname)


def enum(info):
    return _intern(Type("enum", info=info, name=info.name), "e:" + info.cname)


def iface(info):
    return _intern(Type("iface", info=info, name=info.name), "i:" + info.cname)


def is_class(t):
    """¿Es t una clase? (las clases son punteros a su struct)"""
    return t.kind == "ptr" and t.elem.kind == "struct" and getattr(t.elem.info, "is_class", False)


VOID = prim("void")
BOOL = prim("bool")
STR = prim("str")
CSTR = prim("cstr")
I64 = prim("i64")
I32 = prim("i32")
U8 = prim("u8")
F64 = prim("f64")
F32 = prim("f32")
UINT = _intern(Type("uint"), "untyped-int")
UFLOAT = _intern(Type("ufloat"), "untyped-float")
NIL = _intern(Type("nil"), "nil")
INFER = _intern(Type("infer"), "infer")   # retorno a deducir (lambdas en map)


def is_int(t):
    return t.kind == "uint" or (t.kind == "prim" and t.name in INTS)


def is_float(t):
    return t.kind == "ufloat" or (t.kind == "prim" and t.name in FLOATS)


def is_num(t):
    return is_int(t) or is_float(t)


def is_untyped(t):
    return t.kind in ("uint", "ufloat")


def is_signed(t):
    if t.kind == "uint":
        return True
    return INTS.get(t.name, (0, True))[1]


def bits(t):
    if t.kind == "prim":
        if t.name in INTS:
            return INTS[t.name][0]
        if t.name in FLOATS:
            return FLOATS[t.name]
    return 64


def is_str(t):
    return t.kind == "prim" and t.name == "str"


def is_void(t):
    return t.kind == "prim" and t.name == "void"


def default(t):
    if t.kind == "uint":
        return I64
    if t.kind == "ufloat":
        return F64
    return t


def tname(t):
    k = t.kind
    if k == "prim":
        return t.name
    if k == "ptr":
        if is_class(t):
            return t.elem.name
        return "*" + tname(t.elem)
    if k == "list":
        return f"[{tname(t.elem)}]"
    if k == "arr":
        return f"[{tname(t.elem)}; {t.n}]"
    if k == "map":
        return f"{{{tname(t.key)}: {tname(t.val)}}}"
    if k == "fn":
        ps = ", ".join(tname(p) for p in t.params)
        r = "" if is_void(t.ret) else " -> " + tname(t.ret)
        return f"fn({ps}{', ...' if t.variadic else ''}){r}"
    if k in ("struct", "enum", "iface"):
        return t.name
    if k == "uint":
        return "entero"
    if k == "ufloat":
        return "decimal"
    if k == "nil":
        return "nil"
    return k


def mangle(t):
    k = t.kind
    if k == "prim":
        return t.name
    if k == "ptr":
        return "p_" + mangle(t.elem)
    if k == "list":
        return "l_" + mangle(t.elem)
    if k == "arr":
        return f"a{t.n}_" + mangle(t.elem)
    if k == "map":
        return f"m_{mangle(t.key)}_{mangle(t.val)}"
    if k in ("struct", "enum", "iface"):
        return t.info.cname
    if k == "fn":
        import zlib
        return "f" + str(zlib.crc32(t.id.encode()) % 1000000)
    return k
