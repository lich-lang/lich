# Interoperabilidad con otros lenguajes

Lich compila a C, así que se entiende con casi cualquier lenguaje.

```svg
<svg viewBox="0 0 680 200" xmlns="http://www.w3.org/2000/svg" font-family="Segoe UI, sans-serif" font-size="13">
  <rect x="260" y="70" width="160" height="60" rx="14" fill="#1c1c22" stroke="#9a82ff" stroke-width="2"/>
  <text x="340" y="105" text-anchor="middle" fill="#dddde3" font-weight="700" font-size="16">Lich</text>
  <g fill="#1c1c22" stroke="#6a6a78">
    <rect x="20" y="20" width="140" height="40" rx="10"/><rect x="20" y="140" width="140" height="40" rx="10"/>
    <rect x="520" y="20" width="140" height="40" rx="10"/><rect x="520" y="140" width="140" height="40" rx="10"/>
    <rect x="270" y="0" width="140" height="40" rx="10" transform="translate(0,150)"/>
  </g>
  <text x="90" y="45" text-anchor="middle" fill="#a9cf9a">Python</text>
  <text x="90" y="165" text-anchor="middle" fill="#7fd3ef">C / C++</text>
  <text x="590" y="45" text-anchor="middle" fill="#b39dff">C# / .NET</text>
  <text x="590" y="165" text-anchor="middle" fill="#f2b880">Rust, Go, Zig…</text>
  <text x="340" y="175" text-anchor="middle" fill="#e8d5a3">cualquier programa (procesos)</text>
  <g stroke="#9a82ff" stroke-width="1.5"><line x1="160" y1="40" x2="262" y2="85"/><line x1="160" y1="160" x2="262" y2="115"/>
  <line x1="520" y1="40" x2="418" y2="85"/><line x1="520" y1="160" x2="418" y2="115"/><line x1="340" y1="130" x2="340" y2="150"/></g>
</svg>
```

| Quiero… | Cómo |
|---|---|
| usar librerías de **Python** desde Lich | módulo `python` |
| usar una librería de **C** desde Lich | `extern fn` + `link` ([Interoperabilidad con C](11-interop-c.md)) |
| usar código **Lich** desde Python, C#, C++, Rust… | `lich build --lib` (genera .dll/.so, .h y envoltorios) |
| ejecutar otro programa y leer su salida | módulo `process` |
| intercambiar datos | `json`, `csv`, archivos o red (`net`, `web`) |

## Python desde Lich

El módulo `python` carga el Python instalado en el equipo (no hace falta al compilar)
y mantiene sus variables entre llamadas, como una consola:

```lich
use python

fn main()
    if not python.available()
        print("Sin Python:", python.error())
        return
    print("Python", python.version())
    python.run("import math")
    print(python.eval("math.factorial(20)"))       // 2432902008176640000
    python.set("nombre", "Ana")
    print(python.eval("nombre.upper()"))           // ANA
    if not python.run("1 / 0")
        print("Python dijo:", python.error())      // division by zero
```

| Función | |
|---|---|
| `available()` `version()` `error()` | comprobar y diagnosticar |
| `run(código)` | ejecuta sentencias; `false` si lanzó una excepción |
| `eval(expresión)` | evalúa y devuelve el resultado como texto |
| `set(nombre, texto)` / `set_num(nombre, número)` | pasar datos a Python |
| `import(módulo)` / `run_file(ruta)` | importar módulos o ejecutar archivos `.py` |

Los resultados vuelven como texto: conviértelos con `.to_int()`, `.to_float()` o
`json.parse()` (en Python usa `json.dumps(...)` para estructuras).

> **Consejo:** si tienes varios Python, elige uno con la variable `LICH_PYTHON_DLL`
> (por ejemplo `C:\Python312\python312.dll`).

## Lich desde otros lenguajes

Marca con `export` las funciones que quieres ofrecer y compila como biblioteca:

```lich
## Suma dos números.
export fn sumar(a: int, b: int) -> int => a + b
export fn saludar(nombre: str) -> str => "Hola, $nombre, desde Lich"
export fn es_par(n: int) -> bool => n % 2 == 0
```

```powershell
lich build mates.lich --lib
```

Genera, listos para usar:

| Archivo | Para |
|---|---|
| `mates.dll` / `libmates.so` | la biblioteca nativa |
| `mates.h` | C |
| `mates.hpp` | C++ (con `std::string`) |
| `mates.py` | Python (ctypes, sin dependencias) |
| `Mates.cs` | C# / .NET (P/Invoke) |

**Python:**

```python
import mates
print(mates.sumar(2, 40), mates.saludar("Ana"), mates.es_par(7))   # 42 Hola, Ana, desde Lich False
```

**C#** (copia `mates.dll` junto a tu ejecutable y añade `Mates.cs` al proyecto):

```cs
Console.WriteLine(Mates.sumar(20, 22) + " " + Mates.saludar("Luis"));
```

**C++:**

```c
#include "mates.hpp"
std::cout << mates::saludar("Eva") << "\n";
```

**Rust** (usa `mates.h` con `bindgen`, o declara las funciones):

```text
#[link(name = "mates")]
extern "C" { fn sumar(a: i64, b: i64) -> i64; }
fn main() { unsafe { println!("{}", sumar(1, 2)); } }
```

Tipos admitidos en las funciones `export`: enteros, decimales, `bool` y `str`. Las
funciones con listas o structs se exportan en el `.h` pero los envoltorios las
omiten (con un comentario).

> **Atención:** la biblioteca y el programa que la usa deben ser de la misma
> arquitectura (x64 con x64, ARM64 con ARM64). Usa `--target` para elegir.

## Otros programas

```lich
use process

fn main()
    let r = process.run("git --version")
    print(r)
```
