# Control total o piloto automático

Lich deja elegir, en cada parte del programa, cuánto controlas tú y cuánto
decide el lenguaje. Puedes mezclar ambos estilos en el mismo proyecto.

| Tema | Automático (cómodo) | Manual (control fino) |
|---|---|---|
| Memoria de textos | siempre automática | — |
| Listas y mapas | `auto x = ...` o `memory = "auto"` en el proyecto | `.free()` / `defer` |
| Punteros | `auto p = new Nodo(...)` | `new` + `free(p)` |
| Optimización | `lich build --release` | perfiles, `--native`, `--lto`, `@inline`, `@hot`, `@cold` |
| Seguridad de índices | comprobada siempre | `@unchecked` por función, `bounds = false` por perfil |
| Plataforma | la de tu máquina | `--target linux-arm64`, `macos-arm64`, `wasm`... |
| Compilador de C | detectado solo | `--cc clang`, `LICH_CC=zig` |
| Tipos | inferidos (`let x = 5`) | explícitos (`let x: u8 = 5`) |
| Temporizadores | `every 2s`, `after 3s` | `time.now()` y tus propias variables |
| Depuración | trazas de pila automáticas en `lich run` | `--debug` + gdb, `dbg()`, `--emit-c` |

## Memoria: tres niveles

### 1. Manual (máximo control)

```lich
var enemigos: [Enemigo] = []
defer enemigos.free()
```

### 2. Por variable: `auto`

```lich
auto palabras = texto.split(" ")       # se libera al salir del bloque
```

### 3. Todo el proyecto: `memory = "auto"`

En `lich.toml`:

```toml
[build]
memory = "auto"
```

Con esto, las listas y mapas **nuevos** que guardes en una variable local
(literales `[...]`/`{...}` y resultados de `split`, `lines`, `words`, `chars`,
`keys`, `values`, `clone`, `filter`, `map`, `slice`) se liberan solos, con las
mismas comprobaciones de seguridad que `auto`. El resto sigue siendo manual.

## Perfiles de compilación

```toml
[profile.debug]
bounds = true          # comprobar índices (recomendado mientras desarrollas)

[profile.release]
lto = true             # optimización entre módulos
bounds = false         # quitar comprobaciones (sólo si ya está bien probado)
native = true          # optimizar para tu procesador exacto
target = "linux-x64"   # plataforma por defecto del build release
cflags = ["-ffast-math"]
```

Las opciones de la línea de órdenes tienen prioridad sobre el perfil.

## Atributos por función

Ver [Funciones únicas](25-funciones-unicas.md#atributos-de-control):
`@inline`, `@noinline`, `@hot`, `@cold`, `@unchecked`, `@export`.

## Bajo nivel cuando lo necesitas

* Punteros y aritmética de punteros (`*T`, `&x`, `p + n`, `p[i]`).
* Memoria cruda (`mem.alloc`, `mem.copy`, `mem.fill`).
* Structs con la misma disposición que en C (`extern struct`).
* Cualquier función de C con `extern fn`, código C propio con `csource`.
* Ver el C exacto que se genera: `lich emit`.
