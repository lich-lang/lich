# Programar desde cero

Este capítulo es para quien **nunca ha programado**. No hace falta saber
matemáticas ni inglés: sólo curiosidad. Al terminar sabrás qué es un programa,
cómo se escribe uno en Lich y cómo se convierte en algo que tu ordenador ejecuta.

> **Para principiantes:** lee este capítulo con tu editor abierto (VS Code o Scrakk
> Studio, ver [Editores](30-vscode.md)). Copia cada ejemplo, ejecútalo y mira qué pasa. Equivocarse es
> parte del aprendizaje: Lich te dirá qué ha fallado y cómo arreglarlo.

## ¿Qué es un programa?

Un programa es una **lista de instrucciones** que el ordenador sigue en orden, de
arriba abajo, como una receta de cocina:

```lich
fn main()
    print("Hola")              // 1. escribe Hola
    print("¿Qué tal?")         // 2. después escribe ¿Qué tal?
```

`fn main()` es el **punto de partida**: el ordenador empieza siempre por ahí. Las
líneas que van debajo, con 4 espacios delante, son las instrucciones de `main`.
El texto que va después de `//` es un **comentario**: una nota para personas que el
ordenador ignora.

## Del texto al programa

Tú escribes texto (el *código fuente*, archivos `.lich`). Lich lo traduce a
instrucciones que entiende el procesador (un *ejecutable*). Esa traducción se llama
**compilar**, y es lo que hace que Lich sea tan rápido.

```svg
<svg viewBox="0 0 720 150" xmlns="http://www.w3.org/2000/svg" font-family="Segoe UI, sans-serif" font-size="14">
  <defs><marker id="a0" markerWidth="10" markerHeight="10" refX="8" refY="5" orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="#9a82ff"/></marker></defs>
  <rect x="10" y="35" width="170" height="80" rx="12" fill="#1c1c22" stroke="#9a82ff"/>
  <text x="95" y="68" text-anchor="middle" fill="#dddde3" font-weight="600">hola.lich</text>
  <text x="95" y="92" text-anchor="middle" fill="#9a9aa8">lo que tú escribes</text>
  <line x1="180" y1="75" x2="270" y2="75" stroke="#9a82ff" stroke-width="2" marker-end="url(#a0)"/>
  <rect x="275" y="35" width="170" height="80" rx="12" fill="#1c1c22" stroke="#6fc3df"/>
  <text x="360" y="68" text-anchor="middle" fill="#dddde3" font-weight="600">lich (compilador)</text>
  <text x="360" y="92" text-anchor="middle" fill="#9a9aa8">revisa y traduce</text>
  <line x1="445" y1="75" x2="535" y2="75" stroke="#9a82ff" stroke-width="2" marker-end="url(#a0)"/>
  <rect x="540" y="35" width="170" height="80" rx="12" fill="#1c1c22" stroke="#5fb38a"/>
  <text x="625" y="68" text-anchor="middle" fill="#dddde3" font-weight="600">hola.exe</text>
  <text x="625" y="92" text-anchor="middle" fill="#9a9aa8">lo que ejecuta el PC</text>
</svg>
```

Con `lich run hola.lich` (o [[Ctrl+F5]] en VS Code) se hacen los dos pasos a la vez:
compilar y ejecutar.

## Variables: cajas con nombre

Una **variable** guarda un dato para usarlo después. Imagina una caja con una
etiqueta:

```lich
fn main()
    let nombre = "Ana"         // caja "nombre" con el texto Ana
    var puntos = 0             // caja "puntos" con el número 0
    puntos = puntos + 10       // var se puede cambiar; let no
    print("$nombre tiene $puntos puntos")
```

* `let` crea una caja que **no** cambia (más seguro).
* `var` crea una caja que **sí** puede cambiar.
* Dentro de un texto, `$nombre` pone el valor de la variable. También vale `{nombre}`.

```svg
<svg viewBox="0 0 560 130" xmlns="http://www.w3.org/2000/svg" font-family="Segoe UI, sans-serif" font-size="14">
  <rect x="20" y="40" width="150" height="70" rx="10" fill="#1c1c22" stroke="#9a82ff"/>
  <rect x="20" y="20" width="80" height="26" rx="6" fill="#9a82ff"/><text x="60" y="38" text-anchor="middle" fill="#fff">nombre</text>
  <text x="95" y="82" text-anchor="middle" fill="#a9cf9a" font-size="18">"Ana"</text>
  <rect x="210" y="40" width="150" height="70" rx="10" fill="#1c1c22" stroke="#ff8fa3"/>
  <rect x="210" y="20" width="80" height="26" rx="6" fill="#ff8fa3"/><text x="250" y="38" text-anchor="middle" fill="#121216">puntos</text>
  <text x="285" y="82" text-anchor="middle" fill="#f2b880" font-size="18">10</text>
  <text x="400" y="70" fill="#9a9aa8">let → no cambia</text>
  <text x="400" y="94" fill="#9a9aa8">var → sí cambia</text>
</svg>
```

## Tipos de datos

Cada dato tiene un **tipo**. Los más usados:

| Tipo | Qué guarda | Ejemplo |
|---|---|---|
| `int` | números enteros | `42`, `-7` |
| `float` | números con decimales | `3.14`, `0.5` |
| `str` | texto | `"hola"` |
| `bool` | verdadero o falso | `true`, `false` |
| `List<int>` | una lista de cosas | `list(1, 2, 3)` o `[1, 2, 3]` |

Lich adivina el tipo solo (`let x = 5` es un `int`), pero puedes escribirlo:
`let x: int = 5`.

## Decidir: if

```lich
fn main()
    let edad = 17
    if edad >= 18
        print("Puedes votar")
    else
        print("Todavía no puedes votar")
```

Lo que va debajo de `if`, con 4 espacios más, sólo se ejecuta si la condición es
verdadera. **La sangría (los espacios) importa:** indica qué instrucciones van
juntas.

## Repetir: for y while

```lich
fn main()
    for i in 1..=5             // i vale 1, 2, 3, 4 y 5
        print("Vuelta $i")

    var vidas = 3
    while vidas > 0            // repite mientras sea verdad
        print("Te quedan $vidas vidas")
        vidas -= 1
```

## Funciones: recetas con nombre

Una **función** agrupa instrucciones para reutilizarlas. Puede recibir datos
(*parámetros*) y devolver un resultado:

```lich
fn doble(x: int) -> int
    return x * 2

fn saludar(nombre: str)
    print("¡Hola, $nombre!")

fn main()
    print(doble(21))           // 42
    saludar("Luis")
```

```svg
<svg viewBox="0 0 600 130" xmlns="http://www.w3.org/2000/svg" font-family="Segoe UI, sans-serif" font-size="14">
  <defs><marker id="a1" markerWidth="10" markerHeight="10" refX="8" refY="5" orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="#9a82ff"/></marker></defs>
  <text x="60" y="70" text-anchor="middle" fill="#f2b880" font-size="22">21</text>
  <line x1="90" y1="65" x2="200" y2="65" stroke="#9a82ff" stroke-width="2" marker-end="url(#a1)"/>
  <rect x="205" y="25" width="190" height="80" rx="14" fill="#1c1c22" stroke="#e8d5a3"/>
  <text x="300" y="60" text-anchor="middle" fill="#e8d5a3" font-weight="600">doble(x)</text>
  <text x="300" y="84" text-anchor="middle" fill="#9a9aa8">devuelve x * 2</text>
  <line x1="395" y1="65" x2="505" y2="65" stroke="#9a82ff" stroke-width="2" marker-end="url(#a1)"/>
  <text x="540" y="70" text-anchor="middle" fill="#f2b880" font-size="22">42</text>
</svg>
```

## Errores: tus aliados

Si escribes algo que Lich no entiende, te lo dice **antes** de ejecutar, con la
línea exacta, qué pasa y cómo arreglarlo:

```text
╭─ ERROR E0101  Nombre no definido
│  'totl' no está definido
│
│  juego.lich · línea 3, columna 11
│     2 │     let total = 5
│     3 │     print(totl)
│       │           ^^^^ aquí
│
│  ✔ Cómo arreglarlo: ¿quisiste decir 'total'?
╰─ Más ayuda: lich explain E0101
```

> **Consejo:** lee el error con calma: la última parte (✔) casi siempre te da la
> solución. Si quieres más detalle, escribe `lich explain E0101` (con el código que
> aparezca).

## ¿Y ahora?

1. Sigue [Aprende Lich paso a paso](40-aprende-paso-a-paso.md): 14 pasos con ejercicios y soluciones.
2. Sigue con [Primeros pasos](03-primeros-pasos.md) y [Sintaxis básica](04-sintaxis-basica.md).
3. Practica con el [cuaderno de ejercicios](37-ejercicios.md).
4. Cuando te sientas cómodo: [Clases y objetos](28-clases-y-objetos.md) para programas grandes.
