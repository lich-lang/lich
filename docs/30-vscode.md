# Visual Studio Code

La extensión oficial convierte VS Code en un entorno completo para Lich.

## Qué hace

* **Reconoce los archivos** `.lich` con colores, icono propio y sangría automática.
* **Encuentra Lich sola**, en este orden: ajuste `lich.path` → entorno virtual
  del proyecto (`.lich-env`) → copia de desarrollo → `PATH` → instalación por
  defecto (`%LOCALAPPDATA%\Programs\Lich`). Así funciona aunque VS Code se abriera
  antes de instalar Lich.
* **Errores en vivo** al abrir y guardar: subrayados en el código, con la pista
  para arreglarlos y un enlace al código de error (`E0201` → explicación completa).
* **Autocompletado**: palabras clave, funciones integradas, módulos tras `use`,
  funciones de la librería tras `math.` o `vk.`, símbolos del archivo y miembros de
  tus clases tras `self.`.
* **Información al pasar el ratón**, **ir a la definición** ([[F12]], también en la
  librería estándar) y **esquema** (Outline) con clases, métodos y campos.
* **Barra de estado**: muestra la versión de Lich en uso y si hay entorno virtual;
  un clic permite cambiar de versión.
* **Ejecutar** con el botón ▶ o [[Ctrl+F5]], compilar en release con [[Ctrl+Shift+B]],
  formatear con [[Shift+Alt+F]].
* **Temas**: *Lich Gótico* (oscuro) y *Lich Pergamino* (claro).

## Instalarla

**Con el instalador de Lich** (casilla *Extensión de VS Code*): se instala sola y
quita la versión antigua.

**A mano**, desde el archivo `.vsix` que viene con Lich (carpeta `editors`) o en
`dist/` si compilas Lich tú mismo:

```powershell
code --install-extension lich-0.2.0.vsix
```

O en VS Code: Extensiones → `···` → *Instalar desde VSIX…*.

> **Atención:** si tenías la extensión de Lich 0.1 (`lich-lang.lich-lang`), desinstálala:
> `code --uninstall-extension lich-lang.lich-lang`. La nueva se llama `lich-lang.lich`.

## Si VS Code no detecta Lich

1. Mira la barra de estado: si pone *Lich: no encontrado*, haz clic para ver la ayuda.
2. Ejecuta en una terminal `lich which`: te dice la ruta exacta de `lich`.
3. Copia esa ruta en el ajuste **Lich: Path** (Ctrl+, → busca "lich").
4. Comando *Lich: Volver a detectar Lich* (Ctrl+Shift+P).

## Crear el paquete .vsix

```powershell
lich run tools/build_vsix.lich           # → dist/lich-<versión>.vsix (sin Node ni vsce)
```

## Publicarla para que cualquiera la instale

Hay dos tiendas. VS Code usa la de Microsoft; VSCodium, Cursor y otros editores
usan Open VSX. Lo ideal es publicar en ambas.

### Visual Studio Marketplace (Microsoft)

1. Crea una organización gratis en <https://dev.azure.com> con tu cuenta Microsoft.
2. En Azure DevOps: *User settings → Personal access tokens → New token*. Ámbito
   (*Scopes*): **Marketplace → Manage**; organización: **All accessible organizations**.
   Guarda el token en un lugar seguro.
3. Crea tu **publisher** en <https://marketplace.visualstudio.com/manage> con el
   identificador `lich-lang` (debe coincidir con `"publisher"` en `package.json`;
   si eliges otro, cámbialo allí).
4. Instala la herramienta oficial y publica (necesita Node.js):

```powershell
npm install -g @vscode/vsce
cd editors/vscode
vsce login lich-lang          # pega el token cuando lo pida
vsce publish                   # o: vsce publish -p <token>
```

   También puedes subir el `.vsix` a mano en la página de tu publisher (*New extension
   → Visual Studio Code*).
5. A los pocos minutos aparece en la tienda: cualquiera puede buscar **Lich** e
   instalarla.

### Open VSX (VSCodium, Cursor, Gitpod…)

1. Entra en <https://open-vsx.org> con tu cuenta de GitHub y firma el acuerdo de publicador.
2. En tu perfil → *Access Tokens* → genera un token.
3. Publica:

```powershell
npx ovsx create-namespace lich-lang -p <token>     # sólo la primera vez
npx ovsx publish dist/lich-0.2.0.vsix -p <token>
```

### Publicar versiones nuevas

`lich run tools/release.lich -- ...` actualiza `"version"` en `package.json`; después
repite `vsce publish` y `ovsx publish`. Puedes automatizarlo en GitHub Actions
guardando los tokens como *secrets* (`VSCE_PAT`, `OVSX_PAT`).

> **Consejo:** nunca subas los tokens al repositorio. Si uno se filtra, revócalo
> en la misma página donde lo creaste.
