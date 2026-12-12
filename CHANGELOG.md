# Cambios de Lich

## [Sin publicar]

-

## [0.2.0 Alpha.0] - 2026-12-11

### Motor 2D y rendimiento

- **Dibujo por lotes** con atlas automático, recorte por cámara y contadores (`draw_calls`, `vertices`...): 10 000 sprites pasan de 73 a unos 2 000 FPS.
- **Bucle de juego**: paso fijo con interpolación, límite de FPS, pausa, cámara lenta y `game.allocations()`; módulo `pool`.
- **Dibujo 2D**: origen, volteo y tinte de sprites, orden por capa y Y, cuatro modos de mezcla, polígonos, arcos, curvas, degradados, 9-slice, resolución virtual, lienzos, efectos de pantalla, shaders propios e incluidos, luces 2D con sombras (`light`), texto TTF con ajuste, contorno, sombra, color por trozo y kerning, JPEG.
- **Cámara y animación**: `camera` (seguimiento suave, zona muerta, límites, temblor, pantalla dividida, parallax), `anim` (fundido entre fotogramas, estados, eventos, Aseprite y TexturePacker), `seq` y emisores de partículas con siete efectos.
- **Física y mundo**: `physics.World` con cajas, círculos, cápsulas y polígonos, rampas, plataformas de un sentido, capas, disparadores, rayos y rejilla espacial; controladores `Platformer` y `TopDown`; mapas de Tiled con autotiles; `nav` con A* y campo de visión.
- **Sonido, entrada y datos**: `audio` (grupos, música OGG/WAV en streaming, fundidos, sonido posicional), `input` (acciones, ejes, mandos, teclas cambiables), `save`, `res` (carga en segundo plano y recarga en caliente), `loc` (idiomas).
- **Perfilador** `profile` y superposición `game.draw_profile`; `process.start` para lanzar programas sin esperar.
- Banco `tools/bench_juego.lich` con ocho escenas y tabla antes/después en `docs/19-rendimiento.md`.
- Plantillas nuevas: `lich new -t platformer` y `lich new -t topdown`.
- **Depuración en el juego** (`debug`): formas de colisión, caminos, valores vigilados, consola con órdenes propias y grabar y repetir partidas idénticas.
- **Menús y HUD** (`menu`): menús con teclado, mando y ratón, barras de vida con rastro y rejilla de inventario.
- **Física con giros**: `rotates: true`, bisagras, cuerdas y muelles (`add_hinge`, `add_rope`, `add_spring`).
- **Tiled completo**: capas en base64 con zlib o gzip, mapas infinitos, isométricos, escalonados y hexagonales (`to_screen`, `to_cell`).
- `tools/probar_entrada.lich`: comprueba en un minuto el teclado, el ratón y el mando reales.
- Documentación renovada: portada con las novedades, [guía del motor 2D](docs/46-guia-motor-2d.md) con galería, tiempo de lectura y enlace para mejorar cada página.
- Documento nuevo: [estado del motor 2D y qué falta](docs/45-estado-motor-2d.md).

### Lenguaje y errores

- `"{" + x + "}"` ya no se toma como una interpolación.
- Error claro al usar una palabra reservada como nombre, con una alternativa.
- Error claro cuando una lambda usa una variable de la función de fuera.
- Aviso nuevo W0005: hacer crecer una lista que llegó como parámetro.
- Error E0103 si una declaración se llama igual que un módulo que usas.
- Corregido: `"{x:.2}"` con números enormes leía memoria de más.
- Corregido: los resultados de `prop` como valor temporal, asignar un `var` de otro módulo y usar un alias `type` como constructor.

### Plataformas

- Windows: si el dispositivo de sonido por defecto falla, se usa la primera salida real.
- Linux y macOS (raylib): compilan las funciones nuevas; el orden por capa, el modo de mezcla "pantalla", los lienzos anidados y el kerning tienen límites (ver la documentación).

### Editores

- VS Code: 15 fragmentos nuevos (mundo físico, controladores, cámara, animaciones, secuencias, partículas, entrada, audio, guardado, A*, zonas del perfilador) y las plantillas nuevas.

## [0.1.0 Alpha.0]

- Primera versión pública.
