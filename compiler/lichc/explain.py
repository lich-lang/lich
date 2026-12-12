"""Catálogo de errores de Lich: códigos, explicaciones largas y ejemplos.

Cada error del compilador recibe un código (E0101, E0201...) según su mensaje.
`lich explain E0201` muestra la explicación completa con un ejemplo incorrecto
y su corrección. Para añadir un error nuevo basta con añadir una entrada aquí.
"""
import re

# código: (título, [patrones del mensaje], explicación, ejemplo_mal, ejemplo_bien)
CATALOG = {
    # ---------------------------------------------------------------- E00xx sintaxis
    "E0001": ("Indentación inconsistente", [r"indentación inconsistente", r"indentación inesperada"],
              "Lich usa la indentación para saber qué líneas forman un bloque. Cada nivel debe sumar "
              "exactamente los mismos espacios (recomendado: 4). Este error aparece al volver a un nivel "
              "que nunca existió, o al mezclar tabuladores y espacios.",
              "fn main()\n    print(1)\n  print(2)      # 2 espacios: no coincide con ningún nivel",
              "fn main()\n    print(1)\n    print(2)"),
    "E0002": ("Se esperaba otro símbolo", [r"se esperaba '.*' pero", r"se esperaba fin de línea"],
              "El analizador encontró algo distinto de lo que la gramática exige en ese punto. Suele "
              "deberse a un paréntesis sin cerrar, una coma olvidada o dos sentencias en la misma línea.",
              "print(\"hola\" \"mundo\")", "print(\"hola\", \"mundo\")"),
    "E0003": ("Se esperaba un bloque", [r"se esperaba un bloque"],
              "Después de `if`, `for`, `while`, `fn`... va un bloque indentado en las líneas siguientes, o "
              "una sola sentencia tras `=>` en la misma línea.",
              "if x > 0 print(x)", "if x > 0 => print(x)\n\nif x > 0\n    print(x)"),
    "E0004": ("Texto sin cerrar", [r"texto sin cerrar", r"interpolación '\{' sin cerrar", r"interpolación vacía"],
              "Un texto empieza con \" y debe cerrarse en la misma línea (usa \"\"\" para varias líneas). "
              "Dentro de un texto, `{` empieza una interpolación: para una llave literal escribe `{{`.",
              "let css = \"body { color: red }\"", "let css = \"body {{ color: red }}\"\nlet css2 = r\"body { color: red }\""),
    "E0005": ("Declaración fuera de lugar", [r"se esperaba una declaración", r"no se pueden declarar funciones dentro"],
              "En el nivel superior de un archivo sólo puede haber declaraciones (fn, struct, enum, use, "
              "const, var...). El código que se ejecuta va dentro de una función, normalmente `main`.",
              "print(\"hola\")", "fn main()\n    print(\"hola\")"),
    "E0006": ("Operador no válido en Lich", [r"Lich usa 'not'", r"usa 'elif'", r"no se pueden encadenar"],
              "Lich usa palabras para la lógica (`and`, `or`, `not`), `elif` en vez de `else if`, y no "
              "permite encadenar comparaciones.",
              "if !listo && a < b < c", "if not listo and a < b and b < c"),
    "E0007": ("Expresión esperada", [r"se esperaba una expresión", r"se esperaba un tipo", r"se esperaba un parámetro", r"se esperaba un nombre", r"se esperaba (el|la|una?) "],
              "En esa posición debe ir un valor (número, texto, variable, llamada...) o un tipo.",
              "let x = ", "let x = 10"),
    # ---------------------------------------------------------------- E01xx nombres
    "E0101": ("Nombre no definido", [r"no está definido", r"tipo desconocido", r"aún no capturan variables locales"],
              "Usas un nombre que no existe en este punto: puede ser una errata, una variable declarada en "
              "otro bloque, o un módulo que falta importar con `use`.",
              "fn main()\n    let total = 5\n    print(totl)", "fn main()\n    let total = 5\n    print(total)"),
    "E0102": ("Módulo o miembro inexistente", [r"no se encontró el módulo", r"el módulo '.*' no tiene", r"no es un módulo"],
              "El módulo no existe en las rutas de búsqueda (junto al archivo, src/, packages/, std/) o no "
              "contiene ese nombre.",
              "use maths\nfn main()\n    print(maths.sqrt(2))", "use math\nfn main()\n    print(math.sqrt(2))"),
    "E0103": ("Nombre duplicado", [r"ya está declarado", r"ya existe en", r"repetid", r"es a la vez algo declarado"],
              "Dos declaraciones del mismo módulo (o dos campos/variantes) tienen el mismo nombre.",
              "fn f()\n    print(1)\nfn f()\n    print(2)", "fn f()\n    print(1)\nfn g()\n    print(2)"),
    "E0104": ("Falta la función main", [r"no tiene una función 'main'"],
              "Todo programa empieza a ejecutarse en `fn main()`.",
              "fn hola()\n    print(\"hola\")", "fn main()\n    print(\"hola\")"),
    "E0105": ("Campo o método inexistente", [r"no tiene el campo", r"no tiene el método", r"no tiene la variante"],
              "El valor no tiene ese campo o método. Revisa la ortografía (el compilador sugiere el más parecido) "
              "y el tipo del valor.",
              "struct P\n    vida: i32\nfn main()\n    print(P(1).vidas)", "struct P\n    vida: i32\nfn main()\n    print(P(1).vida)"),
    # ---------------------------------------------------------------- E02xx tipos
    "E0201": ("Tipos incompatibles", [r"tipos incompatibles", r"no se puede convertir", r"no se pueden comparar",
                                      r"no se puede aplicar"],
              "El valor tiene un tipo distinto del que se espera. Lich sólo convierte automáticamente cuando no "
              "se pierde información (entero → decimal, entero pequeño → grande). Para el resto usa `as`, "
              "`.to_str()`, `.to_int()`...",
              "let edad: i32 = \"30\"", "let edad: i32 = \"30\".to_int() as i32"),
    "E0202": ("Se perderían decimales", [r"perderías decimales", r"mezclaría decimales"],
              "Convertir un decimal en entero recorta la parte decimal, así que Lich exige que lo pidas "
              "explícitamente con `as`.",
              "let x: i32 = 2.7", "let x = 2.7 as i32      # 2\nlet y = math.round(2.7) as i32   # 3"),
    "E0203": ("La condición debe ser bool", [r"la condición debe ser bool", r"necesita un bool", r"necesita valores bool",
                                             r"necesita una condición bool"],
              "`if`, `while`, `and`, `or` y `not` trabajan con `true`/`false`. Un número o texto no se "
              "convierte solo en verdadero o falso: compáralo explícitamente.",
              "if vidas\n    seguir()", "if vidas > 0\n    seguir()"),
    "E0204": ("No se puede inferir el tipo", [r"no se puede inferir", r"necesita un tipo o un valor"],
              "Lich deduce el tipo del valor inicial. Una lista o mapa vacíos, o `nil`, no dan pistas: "
              "escribe el tipo.",
              "var xs = []", "var xs: [i32] = []"),
    "E0205": ("Operador no definido para el struct", [r"no define el operador"],
              "Para usar + - * / % == < con tus structs, define el operador dentro del struct con `op`.",
              "struct V\n    x: f32\nlet c = V(1) + V(2)",
              "struct V\n    x: f32\n    op + (self, o: V) -> V => V(self.x + o.x)"),
    "E0206": ("Valor sin uso o sin efecto", [r"no hace nada", r"comparación sin efecto", r"no devuelve ningún valor",
                                             r"sin valor \(void\)"],
              "Una línea calcula algo pero no lo usa (por ejemplo, `x == 5` en vez de `x = 5`), o se usa el "
              "resultado de una función que no devuelve nada.",
              "x == 5", "x = 5"),
    "E0207": ("Índice o clave inválidos", [r"se esperaba un entero", r"no se puede indexar", r"no se puede rebanar",
                                           r"las claves de un mapa"],
              "Los índices de listas y textos son enteros; las claves de mapas son str, enteros, enums o bool.",
              "let x = lista[1.5]", "let x = lista[1]"),
    # ---------------------------------------------------------------- E03xx funciones
    "E0301": ("Número de argumentos incorrecto", [r"espera \d+ argumento", r"recibe \d+ argumento", r"recibe un",
                                                  r"recibe \("],
              "La llamada no pasa tantos argumentos como parámetros tiene la función (sin contar los que "
              "tienen valor por defecto). La pista muestra la firma.",
              "fn sumar(a: i32, b: i32) -> i32 => a + b\nprint(sumar(1))", "print(sumar(1, 2))"),
    "E0302": ("Problema con return", [r"debe devolver un valor", r"no devuelve valores", r"terminó sin devolver"],
              "Una función con `-> Tipo` debe terminar con `return valor` en todos los caminos; una sin tipo "
              "de retorno no puede devolver valores.",
              "fn doble(x: i32) -> i32\n    x * 2", "fn doble(x: i32) -> i32\n    return x * 2\n\nfn doble2(x: i32) => x * 2"),
    "E0303": ("Argumento con nombre no válido", [r"argumentos con nombre", r"posicionales van antes", r"se indicó dos veces"],
              "Los argumentos con nombre (`nombre: valor`) van después de los posicionales y cada uno una vez.",
              "Punto(x: 1, 2)", "Punto(1, y: 2)"),
    "E0304": ("Llamada inválida", [r"no se puede llamar", r"no es una función", r"es un módulo", r"es un tipo, no un valor",
                                   r"es un método", r"método estático", r"necesita una instancia", r"que no tiene constructor"],
              "Sólo se pueden llamar funciones, métodos y tipos (para construir structs).",
              "let n = 5\nn()", "fn n() => 5\nprint(n())"),
    # ---------------------------------------------------------------- E04xx mutabilidad / control
    "E0401": ("Modificar algo inmutable", [r"no se puede modificar", r"no se puede asignar", r"necesita un valor"],
              "`let` declara un valor que no cambia; `const` es constante del módulo. Usa `var` si lo vas a "
              "modificar.",
              "let puntos = 0\npuntos += 10", "var puntos = 0\npuntos += 10"),
    "E0402": ("break/continue fuera de un bucle", [r"fuera de un bucle"],
              "`break` y `continue` sólo tienen sentido dentro de `for`, `while` o `loop`.",
              "fn f()\n    break", "fn f()\n    for i in 0..10\n        if i == 5 => break"),
    "E0403": ("Rango fuera de lugar", [r"un rango \(a\.\.b\)", r"rangos de 'for'", r"rango de un for", r"rangos en match",
                                       r"'by' sólo", r"el paso"],
              "Los rangos `a..b` se usan en `for`, en `match` y para rebanar `texto[a..b]`. Los de `for` son "
              "de enteros.",
              "let r = 0..10", "for i in 0..10 => print(i)"),
    "E0404": ("Bucle sobre algo no recorrible", [r"no se puede recorrer"],
              "`for x in ...` funciona con rangos, listas, arreglos, textos y mapas.",
              "for i in 10\n    print(i)", "for i in 0..10\n    print(i)"),
    # ---------------------------------------------------------------- E05xx structs / memoria
    "E0501": ("Struct mal construido", [r"campos pero se pasaron", r"no puede contenerse a sí mismo", r"el arreglo espera"],
              "Al construir un struct pasa como mucho tantos valores como campos tiene. Un struct no puede "
              "contenerse por valor (usa un puntero `*Tipo`).",
              "struct Nodo\n    sig: Nodo", "struct Nodo\n    sig: *Nodo"),
    "E0502": ("Uso incorrecto de punteros", [r"desreferenciar", r"sólo libera punteros", r"'self' sólo", r"'self' debe"],
              "`*p` lee el valor de un puntero; `&x` obtiene la dirección; `free(p)` libera lo creado con `new`. "
              "Las listas y mapas se liberan con `.free()`.",
              "var xs = [1, 2]\nfree(xs)", "var xs = [1, 2]\nxs.free()"),
    "E0503": ("La lista debe ser una variable", [r"modifica la lista", r"el mapa debe ser una variable"],
              "Métodos como `push` cambian la lista, así que deben aplicarse a una variable o campo, no a un "
              "valor temporal.",
              "obtener_lista().push(1)", "var xs = obtener_lista()\nxs.push(1)"),
    # ---------------------------------------------------------------- E09xx herramientas
    # ---------------------------------------------------------------- E06xx clases (POO)
    "E0601": ("Miembro privado", [r"es privado de"],
              "Un campo o método marcado con `private` sólo puede usarse dentro de los métodos de su propia "
              "clase. Así la clase controla cómo se modifican sus datos (encapsulación). Si necesitas leerlo o "
              "cambiarlo desde fuera, añade un método público que lo haga.",
              "class Cuenta\n    private saldo: int\nfn main()\n    let c = Cuenta(10)\n    print(c.saldo)",
              "class Cuenta\n    private saldo: int\n    fn ver_saldo(self) -> int => self.saldo\nfn main()\n"
              "    let c = Cuenta(10)\n    print(c.ver_saldo())"),
    "E0602": ("Interfaz incompleta", [r"dice ser .* pero le falta", r"no coincide con la interfaz", r"no implementa la interfaz"],
              "Una clase que dice `is Interfaz` promete tener todos sus métodos con la misma firma "
              "(mismos parámetros y mismo tipo de retorno). Añade los que falten.",
              "interface Forma\n    fn area(self) -> f64\nclass Cuadrado is Forma\n    lado: f64",
              "interface Forma\n    fn area(self) -> f64\nclass Cuadrado is Forma\n    lado: f64\n"
              "    fn area(self) -> f64 => self.lado * self.lado"),
    "E0603": ("Herencia no válida", [r"herencia circular", r"sólo se puede heredar", r"sólo puede heredar de UNA",
                                     r"sólo las clases pueden heredar", r"cambia la firma del método", r"no se puede heredar",
                                     r"nunca puede ser un", r"la clase padre va primero", r"'super' sólo"],
              "Una clase hereda de UNA sola clase (la primera tras `is`) y puede implementar varias interfaces. "
              "Al sobrescribir un método hay que mantener su firma exacta. `super.metodo()` llama a la versión "
              "del padre.",
              "class Perro is Animal, Mascota   # Mascota también es class",
              "class Perro is Animal, Mascota   # Mascota es una interface\n    fn hablar(self) -> str => super.hablar() + \"!\""),
    "E0604": ("Objeto sin crear o mal usado", [r"es una interfaz: no se puede crear", r"sólo existe en las clases",
                                               r"se llama solo", r"'is' comprueba"],
              "Las interfaces no se crean directamente: se crea un objeto de una clase que la implementa. "
              "`init` y `deinit` sólo existen en clases y se llaman solos (al crear con Clase(...) y al liberar con "
              "free(obj)).",
              "let f = Forma()", "let f: Forma = Cuadrado(2.0)"),
    "E0605": ("Clase abstracta", [r"es una clase abstracta", r"sólo los métodos de una clase pueden ser abstractos"],
              "Un método escrito sin cuerpo dentro de una clase es abstracto: la clase no se puede crear "
              "directamente, sólo sus subclases que implementen todos esos métodos.",
              "class Forma\n    fn area(self) -> f64\nfn main()\n    let f = Forma()",
              "class Forma\n    fn area(self) -> f64\nclass Cuadrado is Forma\n    lado: f64\n"
              "    fn area(self) -> f64 => self.lado * self.lado\nfn main()\n    let f: Forma = Cuadrado(2)"),
    "E0606": ("Propiedad de sólo lectura", [r"es una propiedad calculada"],
              "Una `prop` se calcula a partir de los campos cada vez que se lee; no guarda nada, así que no se "
              "le puede asignar un valor. Cambia los campos de los que depende.",
              "class Rect\n    w, h: f64\n    prop area -> f64 => self.w * self.h\nfn main()\n    let r = Rect(1, 2)\n    r.area = 5",
              "class Rect\n    w, h: f64\n    prop area -> f64 => self.w * self.h\nfn main()\n    let r = Rect(1, 2)\n    r.w = 2.5"),
    "E0607": ("Uso incorrecto de ?. o ??", [r"'\?\?' necesita", r"'\?\.' es para objetos"],
              "`?.` sólo tiene sentido con objetos que pueden ser `nil` (clases, punteros, interfaces). `??` "
              "elige el valor de la derecha cuando el de la izquierda es `nil` o un texto vacío; con números "
              "usa una condición.",
              "let x = 5\nprint(x ?? 0)", "let nombre = jugador?.nombre ?? \"anónimo\""),
    "E0608": ("Contrato mal escrito", [r"la condición de '(requires|ensures)'", r"el mensaje de '(requires|ensures)'"],
              "`requires` y `ensures` reciben una condición `bool` y, opcionalmente, un texto que explica "
              "qué falló. En `ensures`, `result` es el valor que devuelve la función.",
              "fn raiz(x: f64) -> f64\n    requires x",
              "fn raiz(x: f64) -> f64\n    requires x >= 0, \"x no puede ser negativo\"\n    ensures result >= 0\n    return x.sqrt()"),
    "E0901": ("Error del compilador de C", [r"el compilador de C rechazó", r"falló la compilación de"],
              "El C generado no compiló. Si el error señala un archivo .lich, suele ser una función `extern` "
              "con la firma equivocada. Si no, puede ser un fallo de Lich: guarda el C con "
              "`lich build --emit-c salida.c` y repórtalo.",
              "extern fn puts(s: i32)", "extern fn puts(s: cstr) -> i32"),
    "E0902": ("No hay compilador de C", [r"no se encontró un compilador de C", r"no hay un compilador capaz", r"plataforma desconocida", r"aún no están disponibles para WebAssembly"],
              "Lich necesita GCC, Clang, Zig o TCC para producir ejecutables. `lich doctor` explica cómo "
              "instalarlo.",
              "", "winget install MSYS2.MSYS2\npacman -S mingw-w64-ucrt-x86_64-gcc"),
    "E0903": ("Proyecto o archivo no encontrado", [r"no hay nada que compilar", r"no existe el archivo", r"lich.toml inválido",
                                                   r"se usa dentro de un proyecto", r"no se pudo leer", r"ya existe y no está vacía"],
              "La orden necesita un archivo .lich o una carpeta con lich.toml.",
              "lich run", "lich run hola.lich\nlich new mi_app && cd mi_app && lich run"),
}

WARNINGS = {
    "W0001": ("Variable sin usar", "Declaraste una variable y nunca la lees. Bórrala o empieza su nombre con `_` "
                                   "si es intencionado."),
    "W0002": ("Código inalcanzable", "Las líneas que siguen a un `return`, `break` o `continue` en el mismo bloque "
                                     "nunca se ejecutan."),
    "W0003": ("match incompleto", "El `match` sobre un enum no cubre todas las variantes ni tiene `_`."),
    "W0004": ("Módulo importado sin usar", "Importaste un módulo con `use` que no se usa en el archivo."),
    "W0005": ("Lista que crece dentro de una función", "Una lista que llega como parámetro es una copia de su "
              "cabecera (puntero, largo y capacidad): si crece dentro de la función (push, insert...), quien "
              "llamó no ve los elementos nuevos. Recibe un puntero (`xs: *[int]`) y llama con `&lista`, o "
              "devuelve la lista con `return`."),
}


def classify(msg):
    for code, entry in CATALOG.items():
        for pat in entry[1]:
            if re.search(pat, msg):
                return code
    return None


def explain(code, color):
    code = code.upper()
    if not code.startswith(("E", "W")):
        code = "E" + code.zfill(4)
    if code in WARNINGS:
        title, text = WARNINGS[code]
        return f"\n{color('1;33', code)}  {color('1', title)}\n\n  {text}\n"
    if code not in CATALOG:
        return None
    title, _, text, bad, good = CATALOG[code]
    import textwrap
    out = [f"\n{color('1;31', code)}  {color('1', title)}\n"]
    out += ["  " + l for l in textwrap.wrap(text, 78)]
    if bad:
        out.append(f"\n  {color('1;31', '✗ Incorrecto:')}")
        out += ["      " + color("31", l) for l in bad.split("\n")]
    out.append(f"\n  {color('1;32', '✓ Correcto:')}")
    out += ["      " + color("32", l) for l in good.split("\n")]
    out.append("")
    return "\n".join(out)


def index(color):
    out = [f"\n  {color('1', 'Códigos de error de Lich')}   (lich explain <código>)\n"]
    for code, e in CATALOG.items():
        out.append(f"  {color('1;31', code)}  {e[0]}")
    for code, (title, _) in WARNINGS.items():
        out.append(f"  {color('1;33', code)}  {title}")
    return "\n".join(out) + "\n"
