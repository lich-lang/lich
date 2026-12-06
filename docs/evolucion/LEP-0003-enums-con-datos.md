# LEP-0003: Enums con datos, `Option` y `Result`

* **Estado:** Aceptada
* **Versión objetivo:** 0.2

## Resumen

Variantes de enum que llevan datos, con `match` que los extrae. Base para
`Option[T]` (valor o nada) y `Result[T, E]` (valor o error) en la librería
estándar, sustituyendo los "valores mágicos" (`-1`, `""`).

```lich
enum Forma
    Circulo(radio: f32)
    Rect(ancho: f32, alto: f32)
    Punto

fn area(f: Forma) -> f32
    match f
        .Circulo(r) => return 3.14159 * r * r
        .Rect(w, h) => return w * h
        .Punto => return 0

fn leer(ruta: str) -> Result[str, str]
    if not fs.exists(ruta) => return .Err("no existe {ruta}")
    return .Ok(fs.read(ruta))
```

## Implementación

Struct C con una etiqueta (`int32_t tag`) y una `union` con los datos de
cada variante. `match` comprueba la etiqueta y declara las variables.
Requiere LEP-0001 para `Option[T]` y `Result[T, E]`.
