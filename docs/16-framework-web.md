# Framework web: `web`

Servidor HTTP nativo (sin dependencias), rutas con parámetros, archivos
estáticos, formularios, JSON y cliente HTTP.

```
lich new mi_web -t web
cd mi_web
lich run          # → http://localhost:8080
```

## Servidor mínimo

```lich
use web

fn inicio(req: web.Request) -> web.Response
    return web.html("<h1>¡Hola!</h1>")

fn main()
    var app = web.App()
    app.get("/", inicio)
    app.listen(8080)
```

Cada petición se registra en la consola:

```
  ⚡ Lich web escuchando en http://localhost:8080   (Ctrl+C para salir)

  GET    /api/saludo                  200  1.71 ms
  GET    /                            200  0.38 ms
```

## Rutas

```lich
app.get("/", inicio)
app.post("/login", login)
app.put("/notas/:id", actualizar)
app.delete("/notas/:id", borrar)
app.get("/archivos/*", comodin)        # cualquier cosa debajo
app.static_dir("/public", "public")    # sirve archivos de la carpeta public/
```

Los parámetros `:nombre` se leen con `req.param("nombre")`.

## Request

| Campo / método | |
|---|---|
| `req.method`, `req.path`, `req.body`, `req.query_string` | `str` |
| `req.headers`, `req.query`, `req.params` | `{str: str}` |
| `req.header("Content-Type")` | sin distinguir mayúsculas |
| `req.query_or("pagina", "1")` | parámetro `?pagina=` con valor por defecto |
| `req.param("id")` | parámetro de ruta |
| `req.form()` | campos de un formulario POST |

## Response

| Función | |
|---|---|
| `web.text(s)` | `text/plain` |
| `web.html(s)` | `text/html` |
| `web.json(s)` | `application/json` |
| `web.status(código, s)` | código personalizado |
| `web.redirect(url)` | 302 |
| `web.not_found()` | 404 |
| `Response(status: 201, content_type: "...", body: s, headers: "X-A: 1\r\n")` | a medida |

## JSON

```lich
fn api(req: web.Request) -> web.Response
    var j = web.Json()
    j.obj_begin()
    j.key("nombre")
    j.str("Ana")
    j.key("edad")
    j.int(31)
    j.key("aficiones")
    j.arr_begin()
    j.str("ajedrez")
    j.str("escalada")
    j.arr_end()
    j.obj_end()
    return web.json(j.done())
```

`{"nombre":"Ana","edad":31,"aficiones":["ajedrez","escalada"]}`

Otros: `j.num(f)`, `j.bool(b)`, `j.null()`, `web.json_escape(s)`.

## Varios hilos

```lich
app.listen(8080, threads: 8)      # atiende 8 peticiones a la vez
```

Si los manejadores modifican variables globales compartidas, protégelas con
`thread.Mutex` (ver `std/thread.lich`).

## Plantillas

```lich
let pagina = web.render(r"<h1>{{titulo}}</h1><div>{{{contenido_html}}}</div>",
                        {"titulo": "Hola <mundo>", "contenido_html": "<b>sí</b>"})
let desde_archivo = web.render_file("plantillas/inicio.html", {"usuario": nombre})
```

`{{clave}}` se escapa para HTML; `{{{clave}}}` se inserta tal cual. Escribe
las plantillas como texto crudo `r"..."` o en archivos aparte.

## JSON en peticiones, cookies y CORS

```lich
fn crear(req: web.Request) -> web.Response
    let datos = req.json()                   # cuerpo JSON → json.Value
    let usuario = req.cookie("sesion")
    var r = web.json("{\"ok\": true}")
    r.cookie("sesion", "abc123", max_age: 3600)
    r.header("X-Version", "1")
    return r

var app = web.App(cors: true)                # permite llamadas desde otras webs
```

## Estado de la aplicación

Usa variables globales del módulo:

```lich
var visitas = 0
var mensajes: [str] = []

fn contar(req: web.Request) -> web.Response
    visitas += 1
    return web.text("Visita número {visitas}")
```

## Utilidades

`web.url_decode(s)`, `web.parse_query("a=1&b=2")`, `web.escape_html(s)`,
`web.mime(ruta)`, y cliente HTTP: `web.get("example.com", 80, "/")`.

## Producción

* Compila con `lich build --release`: un único ejecutable sin dependencias.
* Usa `threads:` según los núcleos (`thread.cpu_count()`).
* Para HTTPS ponlo detrás de un proxy (Caddy, nginx); TLS nativo está en el `ROADMAP`.
