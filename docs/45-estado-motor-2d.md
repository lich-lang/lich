# Estado del motor 2D (Lich 0.2.0)

Auditoría hecha al cerrar la versión 0.2.0: qué tiene el motor 2D de Lich, cómo está de
probado y **qué le falta para estar completo**. Leyenda: ✅ hecho y probado · 🟡 hecho con
límites · ❌ no existe.

"Completo" aquí significa: que un juego 2D comercial pequeño o mediano (plataformas,
vista cenital, puzles, acción) se pueda hacer de principio a fin sólo con Lich, sin
escribir C y sin herramientas de fuera salvo los editores de arte y de mapas.

---

## 1. Lo que hay

| Área | Módulos | Estado | Notas |
|---|---|---|---|
| Ventana, entrada básica, bucle | `game` | ✅ | paso fijo, interpolación, límite de FPS, pausa, cámara lenta |
| Dibujo por lotes | `game` | ✅ | atlas automático, recorte por cámara, contadores; 10 000 sprites en ~0,5 ms |
| Sprites, formas, mezcla | `game` | ✅ | origen, volteo, tinte, orden por capa y Y, 4 modos de mezcla, polígonos, curvas, degradados, 9-slice |
| Pantalla | `game` | ✅ | resolución virtual con escalado entero, lienzos, fundidos, destello, viñeta, pixelado |
| Shaders | `game` | ✅ | propios (GLSL) y tres incluidos |
| Luces 2D | `light` | ✅ | luces de color con sombras de paredes |
| Texto | `game` | ✅ | TTF, ajuste, alineación, contorno, sombra, color por trozo, máquina de escribir, kerning |
| Cámara | `camera` | ✅ | seguimiento suave, zona muerta, anticipación, límites, temblor, transiciones, pantalla dividida, parallax |
| Animación | `anim`, `sprite` | ✅ | fundido entre fotogramas, estados, eventos sin saltos, Aseprite/TexturePacker; 5 000 personajes en 1,4 ms |
| Tweens y secuencias | `tween`, `seq` | ✅ | |
| Partículas | `particles` | ✅ | emisores, curvas, estelas, rebote, 7 efectos hechos |
| Física | `physics` | 🟡 | cajas, círculos, cápsulas, polígonos, rampas, plataformas de un sentido, capas, disparadores, rayos, rejilla; **sin giros ni articulaciones** |
| Personajes | `physics` | ✅ | `Platformer` (coyote time, salto recordado, salto variable) y `TopDown` |
| Mapas | `tilemap` | 🟡 | Tiled JSON (capas, objetos, animaciones, volteos), trozos, autotiles 16/47; **sin mapas infinitos ni capas comprimidas** |
| Navegación | `nav` | ✅ | A*, línea de visión, campo de visión |
| Sonido | `audio` | ✅ | grupos, música OGG/WAV en streaming, fundidos, bucles con punto de vuelta, sonido posicional |
| Entrada | `input` | 🟡 | acciones, ejes, varios mandos, teclas cambiables y guardadas; **probado sólo sin ventana** |
| Escenas y entidades | `scene` | ✅ | etiquetas, grupos, orden, componentes, cámara propia |
| Guardado | `save` | ✅ | ranuras con versión, escritura segura, copia y suma de control |
| Recursos | `res` | ✅ | caché, carga en segundo plano, recarga en caliente |
| Idiomas | `loc` | ✅ | JSON por idioma, huecos y plurales |
| Perfilador | `profile` | ✅ | zonas, informe y superposición en pantalla |
| Pools | `pool` | ✅ | |

## 2. Resultado de la auditoría

Casos límite probados sin ventana: pool lleno y doble liberación, A* sin camino, con
origen bloqueado o fuera del mapa, mundo físico vacío y con paso 0 o negativo, cuerpo
borrado dos veces, secuencia vacía y animación de un solo fotograma en ida y vuelta.
Todos se comportan bien o dan un error claro con ayuda (por ejemplo, `add_box` con
ancho 0 o `pool.release` fuera de rango).

Fallos del lenguaje encontrados y corregidos en esta revisión:

* `"{" + x + "}"` se tomaba como una interpolación y daba un texto equivocado.
* Usar una palabra reservada como nombre (`fn f(from: int)`) daba un error confuso;
  ahora lo dice y propone otro nombre.
* Una lambda que usa una variable de fuera decía "no está definido"; ahora explica que
  las lambdas aún no capturan variables y cómo resolverlo.
* Aviso nuevo **W0005**: hacer crecer (`push`, `insert`...) una lista que llegó como
  parámetro no cambia la de quien llamó.
* `anim` reservaba memoria en cada dibujo (unas 7 600 reservas por fotograma con 5 000
  personajes); ahora ninguna, y es un 40 % más rápido.

## 3. Lo que falta para estar completo

Por orden de importancia para hacer un juego de principio a fin:

1. **Herramientas de depuración en el juego** ❌: dibujar las formas de colisión, los
   disparadores y los caminos de `nav`; una consola para cambiar valores; grabar y
   repetir una partida (las entradas) para reproducir fallos.
2. **Física con giros** ❌: cuerpos que rotan, articulaciones (bisagras, cuerdas) y
   resortes. Hoy los cuerpos son de rotación fija, que basta para plataformas y vista
   cenital pero no para juegos de física.
3. **Interfaz de juego** 🟡: hay `ui` para aplicaciones, pero no un kit para menús de
   juego con mando (foco, navegación con cruceta, barras de vida, inventarios).
4. **Prueba de entrada real** 🟡: `input` funciona sin ventana; falta probarlo con
   teclas y mandos reales en una sesión interactiva.
5. **Mapas de Tiled completos** 🟡: mapas infinitos, capas comprimidas (zlib/gzip),
   mapas isométricos y hexagonales.
6. **Plantillas de proyecto de juego** ✅ (hecho en esta revisión): además de
   `lich new -t game`, ahora hay `-t platformer` y `-t topdown`, con física, cámara,
   animación, controles cambiables y, en la cenital, enemigos que te buscan con A*.
   Falta una plantilla con menú, opciones y guardado.
7. **Exportar a web y móvil** ❌: hoy sólo Windows, Linux y macOS de escritorio.
8. **Editor visual** ❌: no hay editor de escenas propio; se usan Tiled y Aseprite.
9. **Backend raylib igualado** 🟡: en Linux y macOS (raylib) no se aplica el orden por
   capa, el modo de mezcla "pantalla" es aproximado, los lienzos no se anidan y no hay
   kerning. Además no se ha ejecutado con raylib real, sólo compilado.
10. **Vídeo** ❌: reproducir vídeos (escenas cinemáticas).

Con 1 a 5 resueltos el motor cubriría por completo los juegos 2D de plataformas, vista
cenital, puzles y acción; 7 a 10 son ampliaciones para otras plataformas y flujos de
trabajo.
