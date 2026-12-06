# Editores: Scrakk Studio, Neovim, Helix, Zed y más

Lich no trae un editor propio: se integra en los que ya usas. Para **VS Code** hay
extensión oficial ([capítulo aparte](30-vscode.md)); para todos los editores
modernos basados en **tree-sitter** hay una **gramática oficial** en
`editors/tree-sitter-lich`.

![Resaltado con tree-sitter](img/tree-sitter-lich.png)

## Qué es tree-sitter (en 1 minuto)

[tree-sitter](https://tree-sitter.github.io) es un generador de analizadores que
usan casi todos los editores nuevos. Funciona en dos piezas:

1. **La gramática** (`grammar.js` + `src/scanner.c`): describe la forma del lenguaje.
   tree-sitter la convierte en un analizador muy rápido (`parser.c`, y de ahí una
   biblioteca nativa o un `.wasm`) que construye el **árbol sintáctico** del archivo
   mientras escribes, incluso con errores a medias.
2. **Las consultas** (`queries/*.scm`): pequeños archivos que dicen al editor qué
   hacer con ese árbol. Están escritas en un formato tipo Lisp (S-expresiones, de ahí
   la extensión `.scm`, de *Scheme*).

Por ejemplo, esta consulta de `highlights.scm` dice «el nombre de una función
declarada se pinta como función»:

```scheme
(function_definition
  name: (identifier) @function)
```

* `(function_definition ...)` busca ese tipo de nodo en el árbol.
* `name:` es el campo hijo que nos interesa.
* `@function` es la **captura**: el nombre con el que el editor decide el color.

Puedes ver el árbol de cualquier archivo con:

```powershell
cd editors/tree-sitter-lich
npx tree-sitter parse ../../examples/hola.lich
```

## Las consultas de Lich

| Archivo | Para qué sirve en el editor |
|---|---|
| `highlights.scm` | colores: palabras clave, tipos, funciones, textos, interpolaciones `{x}` y `$x`… |
| `locals.scm` | ámbitos, definiciones y usos (resaltar todas las apariciones, renombrar) |
| `tags.scm` | símbolos: esquema del archivo, migas de pan, «ir a símbolo» |
| `folds.scm` | qué bloques se pueden plegar |
| `indents.scm` | sangría automática al pulsar Enter |
| `injections.scm` | otros lenguajes dentro de Lich: **SQL** en `db.query("…")`, Python en `python.run("…")`, JSON… |
| `textobjects.scm` | seleccionar/mover «la función», «el parámetro», «la clase» |
| `rainbows.scm` | paréntesis de colores |

## Scrakk Studio

[Scrakk Studio](https://scrakk.art) carga los lenguajes desde su carpeta `langs/`:
una carpeta por lenguaje con `manifest.json`, `grammar.json`, `grammars/<id>.wasm` y
`queries/*.scm`. Lich genera exactamente ese formato:

```powershell
lich run tools/build_grammar.lich        # genera, prueba, compila a .wasm y empaqueta
```

El resultado queda en `editors/scrakk/lich/`. Para añadirlo a Scrakk:

1. Copia la carpeta `lich` dentro de `langs/` de Scrakk Studio.
2. Añade la entrada de `lich` (la de `editors/scrakk/lich/manifest.json`) a
   `langs/manifest.json` y a `langs/index.json`, junto a las de los demás lenguajes.
3. Reinicia Scrakk y abre un `.lich`.

> **Para el equipo de Scrakk:** el paquete usa ABI 15 de tree-sitter, licencia MIT y
> declara la procedencia y el sha256 de cada archivo en `grammar.json`, como el resto
> de `langs/`.

## Neovim (nvim-treesitter)

```lua
local parser_config = require("nvim-treesitter.parsers").get_parser_configs()
parser_config.lich = {
  install_info = {
    url = "ruta/a/lich/editors/tree-sitter-lich",
    files = { "src/parser.c", "src/scanner.c" },
  },
  filetype = "lich",
}
vim.filetype.add({ extension = { lich = "lich" } })
```

Luego `:TSInstall lich` y copia `queries/*.scm` a `~/.config/nvim/queries/lich/`.

## Helix

En `languages.toml`:

```toml
[[language]]
name = "lich"
scope = "source.lich"
file-types = ["lich"]
comment-token = "//"
indent = { tab-width = 4, unit = "    " }

[[grammar]]
name = "lich"
source = { path = "ruta/a/lich/editors/tree-sitter-lich" }
```

Después `hx --grammar build` y copia las consultas a `runtime/queries/lich/`.

## Zed

Una extensión de Zed apunta al repositorio de la gramática en su `extension.toml`
(`[grammars.lich]`) y copia las consultas en `languages/lich/`. La gramática ya trae
todo lo necesario.

## Mejorar la gramática

1. Edita `grammar.js` (o `src/scanner.c` para indentación y textos).
2. `npx tree-sitter generate` y `npx tree-sitter test` (pruebas en `test/corpus/`).
3. Comprueba que todo el código real se sigue analizando sin errores:

   ```powershell
   npx tree-sitter parse --quiet --stat (Get-ChildItem ..\.. -Recurse -Filter *.lich).FullName
   ```

4. Si añades sintaxis nueva al compilador, añádela también aquí, con una prueba en
   `test/corpus/`.
