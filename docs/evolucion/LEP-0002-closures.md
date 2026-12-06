# LEP-0002: Lambdas que capturan variables

* **Estado:** En discusión
* **Versión objetivo:** 0.3

## Resumen

Que las lambdas puedan usar variables locales del lugar donde se crean.

```lich
let factor = 3
let escalar = fn(x: i32) => x * factor      # hoy: error, 'factor' no está definido
```

## Propuesta

Una lambda que captura se convierte en un par (función, entorno). El
entorno se copia por valor al crearla (sin recolector de basura). Los tipos
`fn(...)` pasarían a ocupar 16 bytes.

## Puntos abiertos

* ¿Capturar por valor siempre, o permitir `&variable`?
* Compatibilidad con C: las lambdas sin capturas siguen siendo punteros de
  función simples cuando se pasan a `extern fn`.
