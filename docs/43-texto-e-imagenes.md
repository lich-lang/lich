# Expresiones regulares e imágenes (`regex`, `image`, `spirv`)

Tres módulos de la librería estándar escritos sin bibliotecas externas: buscar y
transformar texto con patrones, crear y editar imágenes PNG/ICO, y generar shaders de
GPU desde Lich.

## `regex` — buscar con patrones

```lich
use regex

fn main()
    print(regex.test(r"^\d{4}-\d{2}-\d{2}$", "2026-12-06"))            // true
    print(regex.find_all(r"[a-záéíóúñ]+", "Hola señor Núñez"))        // ["ola", "señor", "úñez"]
    print(regex.replace(r"(\w+) (\w+)", "hola mundo", "$2 $1"))        // mundo hola
    print(regex.split(r",\s*", "a, b,c"))                               // ["a", "b", "c"]

    let email = regex.compile(r"(?<usuario>[\w.]+)@(?<dominio>[\w.]+)")
    let m = email.find("escribe a ana.lopez@correo.es mañana")
    if m != nil
        print(m.text, m.named("usuario"), m.named("dominio"))
```

> **Consejo:** escribe los patrones como texto crudo `r"..."`: así `\d` llega tal
> cual al motor y no tienes que duplicar barras.

Compila una vez y reutiliza: `let r = regex.compile(patron)` y después `r.test`,
`r.find`, `r.find_all`, `r.find_texts`, `r.replace`, `r.replace_with` (con una
función) y `r.split`.

| Sintaxis | Significado |
|---|---|
| `.` | cualquier carácter (UTF-8 completo, no un byte) |
| `[abc]` `[^a-z]` `[á-ú]` | uno de / ninguno de / rangos (con acentos) |
| `\d \w \s` (`\D \W \S`) | dígito, letra o número, espacio (y sus contrarios) |
| `\b` | borde de palabra |
| `^ $` | inicio y fin (de línea con la bandera `"m"`) |
| `* + ? {n} {n,} {n,m}` | repeticiones; añade `?` para la versión perezosa (`.*?`) |
| `( )` `(?: )` `(?<nombre> )` | grupo, grupo sin captura, grupo con nombre |
| `a\|b` | una cosa u otra |
| `(?= )` `(?! )` `(?<= )` `(?<! )` | anticipación y retrospección |
| `\1` | repite lo que capturó el grupo 1 |

Banderas en `regex.compile(patron, banderas)`: `"i"` sin distinguir mayúsculas, `"m"`
`^`/`$` por línea, `"s"` el punto incluye saltos de línea. En `replace`, `$0` es la
coincidencia, `$1`..`$9` los grupos y `${nombre}` un grupo con nombre (en texto crudo).

Si un patrón es inválido, `regex.compile` devuelve `nil` y `regex.error()` explica el
motivo; los atajos (`regex.test`, `regex.replace`...) detienen el programa con ese
mensaje.

## `image` — imágenes PNG e iconos

```lich
use image

fn main()
    // un degradado de 256 x 64 creado píxel a píxel
    let img = image.create(256, 64)
    for y in 0..64
        for x in 0..256
            img.set(x, y, image.rgba(x, 92, 255 - x))
    img.round_corners(16)
    img.save("degradado.png")
    img.resize(32, 8).save("miniatura.png")
    img.crop(0, 0, 64, 64).save_ico("icono.ico")      // .ico con 16–256 px
```

| Función | Qué hace |
|---|---|
| `image.load(ruta)` | carga un PNG (`nil` si no existe o no es válido) |
| `image.create(w, h, color)` | imagen nueva (transparente por defecto) |
| `img.width` · `img.height` | tamaño |
| `img.get(x, y)` · `img.set(x, y, color)` | leer / cambiar un píxel (`0xRRGGBBAA`) |
| `img.crop(x, y, w, h)` | recorte (lo que sale de la imagen queda transparente) |
| `img.resize(w, h)` · `img.resize_width(w)` | escalar con buena calidad |
| `img.draw(otra, x, y)` | pegar otra imagen respetando su transparencia |
| `img.round_corners(radio)` | esquinas redondeadas suavizadas |
| `img.map_pixels(f)` | aplicar una función a cada píxel |
| `img.save(ruta)` · `img.save_ico(ruta)` | guardar PNG / icono de Windows |
| `image.rgba(r, g, b, a)` · `image.red(c)`... | componer y separar colores |

Toda la identidad visual de Lich (iconos, logotipo, banners) se genera con este
módulo: mira `tools/make_logo.lich`.

## `spirv` — shaders de GPU escritos en Lich

SPIR-V es el formato de los shaders de Vulkan. Normalmente se escribe GLSL y se
compila con `glslc` (Vulkan SDK). Con `spirv` puedes construir los shaders
directamente desde Lich, instrucción a instrucción:

```lich
use spirv

fn main()
    let m = spirv.Module()
    m.op(spirv.OP_CAPABILITY, [1])                 // Shader
    let palabras = m.binary()
    print(palabras.len, "palabras; la primera es el número mágico", palabras[0])
    let vertices = spirv.fullscreen_vertex()       // shaders incluidos, listos para vulkan
    print(vertices.len)
```

Así están hechos los shaders del módulo `vulkan` (el plasma del fondo y las formas
suavizadas con `vk.circle`, `vk.round_rect` y `vk.line`): mira `shapes_fragment()`
en `std/spirv.lich` para ver un shader completo con distancias con signo.
