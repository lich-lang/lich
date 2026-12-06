# Identidad visual de Lich

<p align="center"><img src="lich-logo-dark-bg.png" width="560" alt="Lich"></p>

## El emblema

* **El arco ojival** (plata): la ventana de una catedral gótica, con su filete
  interior y un **pináculo** en rombo en la punta.
* **La «L» gótica** (violeta, en relieve): la inicial del lenguaje, con los cortes
  diagonales de la letra textura.
* **La gema** (violeta claro): la *filacteria* donde el liche guarda su alma; el
  punto de luz del emblema.

Arte original: `original/lich-logo.png` y `original/lich-banner.png` (creador
original: **ThLicht**). Todo lo demás se genera desde ahí con una herramienta escrita
en Lich:

```powershell
lich run tools/make_logo.lich
```

## Archivos

| Archivo | Uso |
|---|---|
| `lich-icon-*.png` · `lich.ico` | icono de aplicación (el arte original en placa redondeada) |
| `lich-mark-*.png` (16–1024) | el emblema con fondo transparente, para fondos oscuros |
| `lich-mono-256.png` | emblema del instalador |
| `lich-mark-light-bg-512.png` | para fondos claros (arco en grafito) |
| `lich-mark-mono-dark-512.png` / `-light-` | una sola tinta: sellos, grabados, impresión |
| `lich-logo-dark-bg.png` | logotipo completo: emblema, nombre y lema |
| `lich-banner.png` | cabecera del README |
| `lich-social-preview.png` | vista previa al compartir el repositorio (1280×640) |

## Paleta

| Nombre | Color | Uso |
|---|---|---|
| Obsidiana | `#0C0912` → `#121216` | fondos |
| Plata | `#ECEBF5` → `#B9B6C8` | arco, nombre, textos sobre oscuro |
| Grafito | `#262430` | arco sobre fondos claros |
| Violeta Lich | `#A070FF` → `#5A2BE0` (plano: `#7C5CFF`) | la L, acentos, enlaces |
| Gema | `#B48CFF` | brillos, puntos de luz |

Tipografía del nombre: serif de alto contraste (como en el banner). Interfaz y código:
**Bahnschrift** / **Cascadia Mono**.

## Reglas

* Deja alrededor del emblema un margen libre de al menos ¼ de su ancho.
* No cambies los colores de las piezas, no lo rotes ni lo deformes.
* Sobre fotos o fondos cargados usa la versión de una sola tinta.
