# Funciones

## Declaración

```lich
fn saludar(nombre: str)
    print("Hola, {nombre}")

fn sumar(a: i32, b: i32) -> i32
    return a + b

fn area(r: f64) -> f64 => 3.14159 * r * r      # cuerpo de una línea
fn cuadrado(x: i32) => x * x                   # tipo de retorno inferido (i32)
```

* Los parámetros siempre llevan tipo y son de **sólo lectura**.
* `-> Tipo` indica qué devuelve. Sin él, la función no devuelve nada.
* Con `=> expresión` el valor se devuelve automáticamente y el tipo de
  retorno se puede omitir.
* Las funciones se pueden usar antes de declararlas (el orden no importa).
* Si una función con tipo de retorno llega al final sin `return`, el
  programa se detiene con un mensaje claro.

## Valores por defecto y argumentos con nombre

```lich
fn ventana(titulo: str, ancho: i64 = 800, alto: i64 = 600, pantalla_completa: bool = false)
    ...

ventana("Juego")                                  # usa los valores por defecto
ventana("Juego", 1280, 720)
ventana("Juego", pantalla_completa: true)         # salta a un parámetro por su nombre
ventana(alto: 400, titulo: "Mini")
```

Los parámetros con valor por defecto van al final. Los argumentos con nombre
van después de los posicionales.

## Pasar datos

* Números, `bool`, enums y structs se pasan **por valor** (copia).
* `str`, listas y mapas se pasan por valor pero comparten su contenido
  (son "vistas" ligeras).
* Para que una función **modifique** algo del llamador, pásale un puntero:

```lich
fn curar(j: *Jugador, cantidad: i32)
    j.vida += cantidad        # el puntero se desreferencia solo

var heroe = Jugador("Ana")
curar(&heroe, 20)
```

## Funciones como valores

```lich
fn doble(x: i32) -> i32 => x * 2

fn aplicar(f: fn(i32) -> i32, v: i32) -> i32 => f(v)

fn main()
    print(aplicar(doble, 21))                   # 42
    let triple = fn(x: i32) => x * 3            # lambda
    print(aplicar(triple, 5))                   # 15
    print(aplicar(fn(x: i32) => x + 1, 9))      # 10

    var acciones: [fn()] = []
```

El tipo de una función se escribe `fn(Param1, Param2) -> Retorno`.
Cuando el contexto ya indica el tipo, los parámetros de la lambda no necesitan
tipo: `nums.filter(fn(x) => x > 2)`.
Las **lambdas** son de una expresión y **no capturan** variables locales
(sólo pueden usar sus parámetros, globales y otras funciones). Para lógica
más larga, declara una función con nombre y pásala.

## Recursión

```lich
fn fib(n: i64) -> i64
    if n < 2 => return n
    return fib(n - 1) + fib(n - 2)
```

## Funciones externas (C)

Cualquier función de C se declara con `extern fn` y se llama sin coste extra.
Ver [Interoperabilidad con C](11-interop-c.md).
