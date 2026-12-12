# Aplicaciones de escritorio: `ui`

`ui` es un sistema de interfaz **inmediato**: en cada fotograma describes la
interfaz y cada control devuelve su valor actualizado. No hay callbacks ni
objetos que sincronizar. Está escrito 100% en Lich sobre `game`.

```
lich new mi_app -t desktop
```

```lich
use game
use ui

fn main()
    game.open(520, 380, "Mi aplicación")
    var contador = 0
    var volumen: f32 = 0.5
    var oscuro = true
    var nombre = "Lich"
    while game.running()
        ui.begin(oscuro)
        ui.title("Mi aplicación")
        ui.label("Hola, {nombre}. Has pulsado {contador} veces.")
        if ui.button("Pulsar")
            contador += 1
        volumen = ui.slider("Volumen", volumen, 0, 1)
        oscuro = ui.checkbox("Tema oscuro", oscuro)
        nombre = ui.textbox("Nombre", nombre)
        ui.end()
        game.present()
    game.close()
```

![Ventana hecha con ui: botón, deslizador, casilla y campo de texto (examples/escritorio)](img/escritorio.png)

## Controles

| Control | Devuelve |
|---|---|
| `ui.title(texto)` | — |
| `ui.label(texto)` | — |
| `ui.note(texto)` | — (texto secundario) |
| `ui.button(texto)` | `bool`: `true` al hacer clic |
| `ui.checkbox(texto, valor)` | nuevo `bool` |
| `ui.slider(texto, valor, min, max)` | nuevo `f32` |
| `ui.textbox(texto, valor)` | nuevo `str` (clic para editar, Enter para terminar) |
| `ui.progress(fracción)` | — |
| `ui.separator()`, `ui.space(px)` | — |
| `ui.panel(alto)` | fondo para agrupar controles |
| `ui.row()` … `ui.end_row()` | coloca controles en horizontal |
| `ui.dropdown(texto, opciones, seleccion)` | índice elegido (menú desplegable) |
| `ui.list(opciones, seleccion)` | índice elegido (lista visible) |
| `ui.tabs(nombres, activa)` | pestaña activa |
| `ui.number(texto, valor, min, max)` | entero con botones − y + |
| `ui.image(imagen, ancho_max)` | muestra una imagen |

Diálogos nativos (abrir/guardar archivo, mensajes) y portapapeles: ver
[`game`](13-framework-juegos.md#diálogos-y-portapapeles).

Tema claro u oscuro con `ui.begin(oscuro)`. Los colores están en
`ui.theme()` (struct `Theme`): cámbialos en `std/ui.lich` para tu propio estilo.

## Consejos

* Compila con `lich build --release --gui` para un `.exe` sin consola (o pon
  `gui = true` en `lich.toml`).
* Puedes mezclar `ui` con dibujo libre de `game` (gráficas, lienzos...).
* Para apps con pocas actualizaciones el consumo es bajo gracias a vsync.
