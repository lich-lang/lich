# Documentación de Lich

> Hermoso como Python, rápido como C.

**La forma más cómoda de leerla:** `lich docs`. Abre la
versión web, que funciona **sin conexión**, con buscador, temas claro/oscuro y
ejercicios con soluciones. Se genera con `lich run tools/build_docs.lich` en
`docs/site/index.html`.

> ¿Nunca has programado? Empieza por [Programar desde cero](00-programar-desde-cero.md)
> y [Aprende Lich paso a paso](40-aprende-paso-a-paso.md).

## Empezar
* [Programar desde cero](00-programar-desde-cero.md) — para quien empieza de cero
* [Aprende Lich paso a paso](40-aprende-paso-a-paso.md) — 14 pasos con ejercicios y soluciones
* [Introducción](01-introduccion.md) — qué es Lich y cómo funciona
* [Instalación](02-instalacion.md)
* [Primeros pasos](03-primeros-pasos.md)
* [Editores: VS Code, Scrakk y otros](31-editores.md) — gramática tree-sitter

## El lenguaje
* [Sintaxis básica](04-sintaxis-basica.md) — variables, tipos, operadores, texto
* [Control de flujo](05-control-de-flujo.md) — if, bucles, match, defer
* [Funciones](06-funciones.md)
* [Structs y enums](07-structs-y-enums.md)
* [Clases y objetos](28-clases-y-objetos.md) — herencia, interfaces, `init`, `private`
* [Lich moderno](41-lenguaje-moderno.md) — `?.` `??`, contratos, `prop`, abstractas, JSON, `main` con argumentos, `embed`
* [Colecciones](08-colecciones.md) — listas, mapas, arreglos
* [Memoria y punteros](09-memoria-y-punteros.md)
* [Módulos y paquetes](10-modulos-y-paquetes.md)
* [Escribir con cualquier teclado](29-teclado-facil.md)
* [Funciones únicas](25-funciones-unicas.md)
* [Control total o piloto automático](26-control-y-automatico.md)

## Librerías y frameworks
* [Librería estándar](12-libreria-estandar.md)
* [Guía del motor 2D](46-guia-motor-2d.md) — qué módulo usar para cada cosa, con un juego completo y galería
* [Juegos (`game`)](13-framework-juegos.md)
* [Apps y escenas (`app`, `scene`)](34-apps-y-escenas.md)
* [Escritorio (`ui`)](14-framework-escritorio.md)
* [3D (`gfx`)](15-graficos-3d.md)
* [Vulkan](35-vulkan.md)
* [Web (`web`)](16-framework-web.md)
* [Datos (`data`, `stats`, `store`)](33-datos.md)
* [Bases de datos (`sql`)](42-bases-de-datos.md) — SQLite, PostgreSQL, MySQL
* [Regex, imágenes y shaders (`regex`, `image`, `spirv`)](43-texto-e-imagenes.md)

## Herramientas
* [La orden `lich`](18-herramientas.md)
* [Visual Studio Code](30-vscode.md) — instalar y publicar la extensión
* [Editores con tree-sitter](31-editores.md) — Scrakk Studio, Neovim, Helix, Zed
* [Versiones y entornos](32-versiones-y-entornos.md) — varias versiones, entornos virtuales y global
* [Versiones y canales](27-versiones-y-canales.md)
* [Plataformas](17-plataformas.md)
* [Rendimiento](19-rendimiento.md)
* [Interoperabilidad con C](11-interop-c.md)
* [Interoperabilidad con otros lenguajes](36-interoperabilidad.md) — Python, C#, C++, Rust

## Practicar
* [Cuaderno de ejercicios](37-ejercicios.md) — con soluciones
* [Galería de ejemplos](38-ejemplos.md)
* [Chuleta](39-chuleta.md)
* [Errores: cómo leerlos](21-errores-comunes.md)

## Por dentro
* [Ficha técnica completa](44-ficha-tecnica.md) — todo lo que tiene, lo que no y sus limitaciones
* [Estado del motor 2D](45-estado-motor-2d.md) — auditoría de 0.2.0 y qué falta para estar completo
* [Referencia del lenguaje](20-referencia.md)
* [Cómo funciona por dentro](23-como-funciona.md)
* [Cómo mejorar Lich](22-mejorar-lich.md)
* [Ruta para aprender y expandir Lich](24-aprender-y-expandir.md)

También: [Hoja de ruta](../ROADMAP.md) ·
[Propuestas de mejora](evolucion/README.md)
