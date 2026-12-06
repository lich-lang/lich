"""Nodos del árbol sintáctico (AST) de Lich."""


class Node:
    __slots__ = ("line", "col")

    def __init__(self, line=0, col=0):
        self.line = line
        self.col = col


def node(name, fields):
    """Crea una clase de nodo con los campos indicados."""
    fields = tuple(fields.split())

    def __init__(self, *args, line=0, col=0):
        Node.__init__(self, line, col)
        for f, a in zip(fields, args):
            setattr(self, f, a)
        for f in fields[len(args):]:
            setattr(self, f, None)

    def __repr__(self):
        return f"{name}(" + ", ".join(f"{f}={getattr(self, f)!r}" for f in fields) + ")"

    return type(name, (Node,), {"__slots__": fields, "__init__": __init__, "__repr__": __repr__, "_fields": fields})


# ---- tipos (sintaxis) ----
TName = node("TName", "parts")              # ["math", "Vec2"]
TPtr = node("TPtr", "elem")
TList = node("TList", "elem")
TArr = node("TArr", "elem size")            # size: expr
TMap = node("TMap", "key val")
TFn = node("TFn", "params ret")

# ---- expresiones ----
Int = node("Int", "value")
Float = node("Float", "value")
Str = node("Str", "parts")                  # str | (expr, spec)
Bool = node("Bool", "value")
Nil = node("Nil", "")
Name = node("Name", "name")
Field = node("Field", "obj name")
Index = node("Index", "obj index")
Call = node("Call", "fn args")              # args: [(name|None, expr)]
Unary = node("Unary", "op expr")
Binary = node("Binary", "op left right")
Cast = node("Cast", "expr type")
ListLit = node("ListLit", "items")
MapLit = node("MapLit", "pairs")
Lambda = node("Lambda", "params ret body")
New = node("New", "type args")
EnumShort = node("EnumShort", "name")
Sizeof = node("Sizeof", "type")
Range = node("Range", "start end inclusive")
IfExpr = node("IfExpr", "cond then other")
IsCheck = node("IsCheck", "expr type")         # obj is Clase
DollarPath = node("DollarPath", "name tail")     # "$a.b.c" dentro de un texto
TypeExpr = node("TypeExpr", "type")             # un tipo usado como argumento: from_json(List<int>, ...)
SafeNav = node("SafeNav", "obj name args")      # obj?.campo  /  obj?.metodo(args)
Contract = node("Contract", "kind cond msg")    # requires cond, "msg"  /  ensures cond

# ---- sentencias ----
Let = node("Let", "name mutable type value auto")
Assign = node("Assign", "target op value")
ExprStmt = node("ExprStmt", "expr")
If = node("If", "branches other")           # branches: [(cond, block)]
While = node("While", "cond body")
Loop = node("Loop", "body")
For = node("For", "var1 var2 iter step body")
Break = node("Break", "")
Continue = node("Continue", "")
Return = node("Return", "value")
Match = node("Match", "subject arms")       # arms: [(patterns|None, block)]
Defer = node("Defer", "stmt")
Every = node("Every", "interval body once")     # every 2s => ... / after 3s => ...
Repeat = node("Repeat", "count body")
Swap = node("Swap", "a b")

# ---- declaraciones ----
Param = node("Param", "name type default")
FnDecl = node("FnDecl", "name params ret body is_extern variadic op doc attrs private")
FieldDecl = node("FieldDecl", "name type default private")
StructDecl = node("StructDecl", "name fields methods is_extern doc kind bases")   # kind: struct | class
InterfaceDecl = node("InterfaceDecl", "name methods doc")
EnumDecl = node("EnumDecl", "name variants doc")   # variants: [(name, expr|None)]
ConstDecl = node("ConstDecl", "name type value")
GlobalDecl = node("GlobalDecl", "name mutable type value")
UseDecl = node("UseDecl", "path names alias")       # names: None | ["*"] | [..]
LinkDecl = node("LinkDecl", "lib")
CIncludeDecl = node("CIncludeDecl", "header")
CSourceDecl = node("CSourceDecl", "path")
TestDecl = node("TestDecl", "name body")
BenchDecl = node("BenchDecl", "name body")
TweakDecl = node("TweakDecl", "name type value")
TypeAlias = node("TypeAlias", "name type")
Module = node("Module", "decls file")
