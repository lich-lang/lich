# Frameworks de apps y de escenas

Dos frameworks orientados a objetos para programas grandes, construidos sobre
`game` y `ui`:

* **`scene`** — juegos con escenas, entidades, colisiones y cámara.
* **`app`** — aplicaciones de escritorio con pantallas, navegación, avisos y ajustes.

Ambos funcionan igual: **heredas** de sus clases y **sobrescribes** los métodos que
te interesan (ver [Clases y objetos](28-clases-y-objetos.md)).

## Juegos con escenas (scene)

![Juego hecho con scene](img/juego-escenas.png)

```svg
<svg viewBox="0 0 640 170" xmlns="http://www.w3.org/2000/svg" font-family="Segoe UI, sans-serif" font-size="13">
  <rect x="20" y="20" width="250" height="130" rx="12" fill="#1c1c22" stroke="#9a82ff"/>
  <text x="145" y="44" text-anchor="middle" fill="#b39dff" font-weight="700" font-size="15">Scene (tu nivel)</text>
  <text x="36" y="70" fill="#dddde3">start() · update(dt)</text>
  <text x="36" y="92" fill="#dddde3">draw() · draw_ui()</text>
  <text x="36" y="114" fill="#9a9aa8">add(e) · find(tag) · go(otra)</text>
  <text x="36" y="136" fill="#9a9aa8">cámara: cam_x, cam_y, zoom</text>
  <rect x="370" y="20" width="250" height="130" rx="12" fill="#1c1c22" stroke="#7fd3ef"/>
  <text x="495" y="44" text-anchor="middle" fill="#7fd3ef" font-weight="700" font-size="15">Entity (jugador, enemigo…)</text>
  <text x="386" y="70" fill="#dddde3">x, y, w, h, vx, vy, tag, layer</text>
  <text x="386" y="92" fill="#dddde3">update(dt) · draw()</text>
  <text x="386" y="114" fill="#dddde3">on_hit(otra) · destroy()</text>
  <text x="386" y="136" fill="#9a9aa8">overlaps(o) · contains(x, y)</text>
  <line x1="270" y1="85" x2="370" y2="85" stroke="#6a6a78" stroke-width="1.5"/>
  <text x="320" y="78" text-anchor="middle" fill="#9a9aa8">contiene</text>
  <text x="320" y="102" text-anchor="middle" fill="#9a9aa8">muchas</text>
</svg>
```

Cada fotograma, `scene.run` hace por ti:

1. `escena.update(dt)` y `entidad.update(dt)` de todas las entidades vivas,
2. detecta **colisiones** entre entidades y llama a `on_hit` en ambas,
3. quita las entidades destruidas y añade las nuevas,
4. limpia la pantalla, dibuja `escena.draw()`, las entidades por capas (`layer`) con
   la cámara, y por último `escena.draw_ui()` sin cámara (marcador, menús),
5. cierra el fotograma del perfilador (`profile.frame()`): si marcas zonas con
   `profile.zone(...)`, puedes verlas con `game.draw_profile(10, 10)` en `draw_ui`.

```lich
use scene
use game
use rand

class Nave is scene.Entity
    fn update(self, dt: f64)
        var dir = 0.0
        if game.key_down(game.KEY_LEFT) => dir -= 1
        if game.key_down(game.KEY_RIGHT) => dir += 1
        self.x = clamp(self.x + dir * 420 * dt, 0.0, game.width() - self.w)
    fn draw(self)
        game.triangle(self.center_x(), self.y, self.x, self.y + self.h, self.x + self.w, self.y + self.h, game.CYAN)
    fn on_hit(self, other: scene.Entity)
        if other.tag == "roca" => (self.scene as Nivel).perder()

class Roca is scene.Entity
    fn update(self, dt: f64)
        super.update(dt)                         // mueve con vx, vy
        if self.y > game.height() => self.destroy()
    fn draw(self) => game.circle(self.center_x(), self.center_y(), self.w / 2, game.ORANGE)

class Nivel is scene.Scene
    puntos: f64 = 0
    reloj: f64 = 0
    perdido: bool = false

    fn start(self) => self.add(Nave(x: 450, y: 470, w: 40, h: 40, tag: "nave"))
    fn perder(self) => self.perdido = true

    fn update(self, dt: f64)
        if self.perdido
            if game.key_pressed(game.KEY_SPACE) => self.go(Nivel())     // reiniciar
            return
        self.puntos += dt * 10
        self.reloj -= dt
        if self.reloj <= 0
            self.reloj = 0.35
            let r = rand.range(18, 46) as f64
            self.add(Roca(x: rand.range(0, 920) as f64, y: -50, w: r, h: r, vy: 250, tag: "roca"))

    fn draw_ui(self)
        game.text("Puntos: {self.puntos:.0}", 16, 12, 22, game.WHITE)
        if self.perdido => game.text_center("¡Has chocado! Espacio", game.width() / 2, 260, 26, game.YELLOW)

fn main() => scene.run(Nivel(), 960, 540, "Esquiva")
```

El ejemplo completo está en `examples/poo_juego`.

**Ideas para seguir:** `self.follow(jugador)` para que la cámara le siga,
`layer` para dibujar el fondo detrás, `self.with_tag("enemigo")` para recorrer un
grupo, `go(OtraEscena())` para menús y niveles.

## Aplicaciones con pantallas (app)

![App de notas](img/app-notas.png)

Una `App` tiene una **pila de pantallas**. Cada `Screen` dibuja su interfaz con
`ui` en `build()`. La barra superior muestra el título y un botón **←** para volver
(también con [[Esc]]).

```lich
use app
use ui

class Nota
    titulo: str
    texto: str

class Lista is app.Screen
    notas: List<Nota>
    fn title(self) -> str => "Mis notas ($(self.notas.len))"
    fn build(self, a: app.App)
        for n in self.notas
            if ui.button(n.titulo) => a.push(Editor(nota: n))
        if ui.button("Nueva nota")
            let n = Nota("Nota {self.notas.len + 1}", "")
            self.notas.push(n)
            a.push(Editor(nota: n))

class Editor is app.Screen
    nota: Nota
    fn title(self) -> str => "Editar"
    fn build(self, a: app.App)
        self.nota.titulo = ui.textbox("Título", self.nota.titulo)
        self.nota.texto = ui.textbox("Texto", self.nota.texto)
        if ui.button("Guardar")
            a.toast("Nota guardada ✓")
            a.back()

fn main() => app.run(app.App(name: "Notas"), Lista())
```

| `App` | |
|---|---|
| `push(pantalla)` / `back()` / `replace(pantalla)` | navegar |
| `toast(texto, segundos)` | aviso temporal abajo |
| `dark` | tema oscuro o claro (se recuerda solo) |
| `setting(clave)` / `set_setting(clave, valor)` | ajustes guardados en `~/.lich/apps/` |
| `quit = true` | cerrar la app |

| `Screen` (sobrescribe) | |
|---|---|
| `title()` | título de la barra |
| `enter(app)` / `leave(app)` | al entrar / salir |
| `build(app)` | la interfaz, cada fotograma |

Los controles disponibles (`button`, `textbox`, `checkbox`, `slider`, `dropdown`,
`list`, `tabs`, `progress`…) están en [Framework de escritorio](14-framework-escritorio.md).

### Secciones con barra lateral

Para apps con varias áreas (como un gestor o una app de ajustes), registra cada
pantalla principal como **sección**: aparece una barra lateral y se cambia de una a
otra con un clic. Cada sección conserva su propia pila de pantallas.

![Gestor de tareas](img/app-tareas.png)

```lich
use app
use ui

class Inicio is app.Screen
    fn title(self) -> str => "Inicio"
    fn build(self, a: app.App)
        ui.label("Bienvenido")

class Ajustes is app.Screen
    fn title(self) -> str => "Ajustes"
    fn build(self, a: app.App)
        a.dark = ui.checkbox("Tema oscuro", a.dark)

fn main()
    let a = app.App(name: "Mi app")
    a.section(Inicio(), "⌂")
    a.section(Ajustes(), "≡")
    app.run(a)
```

### Diálogos de confirmación

Los diálogos no detienen el programa: se abren con `a.confirm(id, pregunta)` y la
respuesta llega en un fotograma posterior con `a.answer(id)`, que devuelve
`app.YES`, `app.NO` o `app.NONE` (todavía sin respuesta). Mientras hay un diálogo, la
interfaz de debajo no responde; [[Enter]] responde «Sí» y [[Esc]] «No».

```lich fragmento
if ui.button("Borrar todo") => a.confirm("borrar", "¿Borrar todas las notas?")
if a.answer("borrar") == app.YES => notas.clear()
```

### Ajustes con tipo, atajos y desplazamiento

* `a.setting_bool("avisos", true)`, `a.setting_int(...)`, `a.setting_float(...)` y
  `a.set_bool/set_int/set_float(...)` guardan ajustes entre ejecuciones (en
  `~/.lich/apps/<nombre>.ini`). El tema claro/oscuro se guarda solo.
* `a.ctrl(game.KEY_S)` es verdadero cuando se pulsa [[Ctrl+S]] (para atajos).
* Si el contenido de una pantalla no cabe, **la rueda del ratón lo desplaza** y
  aparece una barra fina; al cambiar de pantalla vuelve arriba.
* `a.toast("Guardado")` muestra un aviso breve abajo.

El ejemplo completo está en `examples/app_tareas`.
