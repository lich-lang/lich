# LEP-0004: Destructores automáticos

* **Estado:** En discusión
* **Versión objetivo:** 0.3

## Resumen

Liberar automáticamente listas, mapas y textos de structs cuando una
variable local sale de su bloque, igual que hoy ocurre con los `str`
locales. Eliminaría la mayoría de `defer x.free()` y la fuga conocida al
reasignar campos `str`.

## Propuesta

* Tipos "propietarios": `[T]`, `{K: V}`, `str` y los structs que los contienen.
* Al salir del bloque, se libera lo que la variable posee.
* Asignar `let b = a` *mueve* la propiedad (usar `a` después es un error);
  `a.clone()` hace una copia.
* `fn drop(self)` opcional en structs para liberar recursos propios (texturas,
  sockets...).

## Compatibilidad

Rompe programas que comparten listas entre variables: versión mayor o
activación con `lich.toml` (`[features] ownership = true`) durante una
transición.
