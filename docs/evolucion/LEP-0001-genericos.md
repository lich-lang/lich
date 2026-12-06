# LEP-0001: Funciones y structs genéricos

* **Estado:** Aceptada
* **Versión objetivo:** 0.2

## Resumen

Permitir parámetros de tipo en funciones y structs, resueltos en tiempo de
compilación (monomorfización: una copia especializada por tipo, coste cero).

## Motivación

Hoy `min`, `max`, listas y mapas son genéricos porque el compilador los
conoce, pero el usuario no puede escribir los suyos:

```lich
fn mayor_i32(xs: [i32]) -> i32 ...
fn mayor_f32(xs: [f32]) -> f32 ...   # código duplicado
```

## Propuesta

```lich
fn mayor[T](xs: [T]) -> T
    var m = xs[0]
    for x in xs
        if x > m => m = x
    return m

struct Pila[T]
    datos: [T]
    fn push(self, x: T) => self.datos.push(x)
    fn pop(self) -> T => self.datos.pop()

let p = Pila[str]()
print(mayor([3, 9, 2]))         # T inferido = i64
```

## Implementación

* Parser: `[T, U]` tras el nombre en `fn` y `struct`; tipos `Nombre[Arg]`.
* Codegen: al usar `mayor` con `T = i64`, generar `main__mayor__i64`
  sustituyendo `T` (caché por combinación de tipos).
* Errores: si una operación no existe para el tipo concreto, mostrar la
  línea de uso y la de la definición.
