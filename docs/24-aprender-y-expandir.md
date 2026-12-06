# Ruta para aprender Lich (y expandirlo)

## Semana 1 — Fundamentos (sin instalar nada más)

1. [Aprende Lich paso a paso](40-aprende-paso-a-paso.md) — 14 pasos con ejercicios,
   pista y solución en cada uno.
2. `lich repl` — prueba ideas al instante: escribe `2 ** 10`, `"hola".upper()` o
   `[3, 1, 2].sum()` y ve el resultado sin crear archivos.
3. Lee los capítulos 3 a 8 de esta documentación.

> Cuando un error no se entienda, copia su código y ejecuta
> `lich explain E0201`: verás un ejemplo incorrecto y su corrección.

## Semana 2 — Construir algo tuyo

Elige un proyecto pequeño y termínalo:

| Si te gusta... | Empieza con | Y añade |
|---|---|---|
| Juegos | `lich new juego -t game` | `sprite`, `physics`, `particles`, `tween`, sonido con `game.tone` |
| Apps | `lich new app -t desktop` | `ui.dropdown`, `ui.tabs`, `game.open_file_dialog`, `json` para guardar datos |
| Webs/APIs | `lich new api -t web` | `web.render` (plantillas), `req.json()`, cookies, `threads: 4` |
| Terminal | `lich new herramienta -t app` | `cli` (argumentos), `term` (colores, menús), `text.table` |

Usa `lich watch`: cada vez que guardas, se recompila y se ejecuta solo.

## Semana 3 — Dominar

* `lich std` y `lich doc <módulo>`: recorre la librería estándar.
* Lee el código de `std/` (está en Lich): `json.lich` es un analizador
  completo, `ui.lich` una interfaz gráfica, `web.lich` un servidor. Es la mejor
  forma de aprender patrones del lenguaje.
* Capítulos 9 (memoria), 11 (C) y 19 (rendimiento).

## Semana 4 — Expandir el lenguaje

1. Lee [Cómo funciona por dentro](23-como-funciona.md) y ejecuta
   `lich tokens`, `lich ast` y `lich emit` sobre tus programas.
2. Empieza por algo pequeño en `std/`: una función nueva con su `test`.
3. Sigue el ciclo de [Cómo mejorar Lich](22-mejorar-lich.md): propuesta
   (`lich run tools/lep.lich`), implementación (tú o una IA), pruebas
   (`lich run tools/run_tests.lich`) y versión (`lich run tools/release.lich`).

## Proyectos para practicar (de menos a más)

1. Calculadora de propinas en la terminal (`io.input`, formato `{x:.2}`).
2. Lista de tareas que se guarda en JSON (`json`, `fs`).
3. Juego de esquivar con puntuación máxima guardada (`game`, `fs`).
4. Visor de imágenes con diálogo de abrir archivo (`game`, `ui`).
5. API REST de notas con hilos (`web`, `json`, `thread.Mutex`).
6. Chat en red local por UDP (`net`, `thread`).
7. Plataformas 2D con mapa de tiles y física (`tilemap`, `physics`, `sprite`).
8. Un módulo propio publicado como paquete (`lich new x -t lib`, `lich add`).
