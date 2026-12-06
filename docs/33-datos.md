# Datos: tablas, estadística y bases de datos

Lich trae todo lo necesario para analizar datos y guardar información sin
instalar nada más.

| Módulo | Para qué |
|---|---|
| `data` | tablas tipo hoja de cálculo / DataFrame: CSV, filtrar, ordenar, agrupar |
| `stats` | media, mediana, desviación, percentiles, correlación, regresión |
| `store` | base de datos clave-valor en un archivo (partidas, ajustes, usuarios) |
| `csv`, `json` | leer y escribir esos formatos |
| `python` | usar pandas, numpy, matplotlib… desde Lich ([interoperabilidad](36-interoperabilidad.md)) |

## Tablas (data)

Imagina este archivo `ventas.csv`:

```text
producto,ciudad,unidades,precio
Teclado,Lima,3,25
Ratón,Quito,10,12
Monitor,Lima,1,180
Teclado,Quito,5,25
```

```lich
use data

fn main()
    let t = data.load_csv("ventas.csv")
    t.show()                                  // tabla alineada en la terminal
    print(t.count(), "filas")

    let caras = t.where("precio", ">", "20")  // filtrar
    caras.show()

    print("unidades totales:", t.sum("unidades"))
    print("precio medio:", t.mean("precio"))

    t.group_sum("ciudad", "unidades").sort_by("unidades", true).show()
    t.describe().show()                       // resumen estadístico
```

```text
 producto │ ciudad │ unidades │ precio │
──────────┼────────┼──────────┼────────┼
 Teclado  │ Lima   │        3 │     25 │
 Ratón    │ Quito  │       10 │     12 │
 Monitor  │ Lima   │        1 │    180 │
 Teclado  │ Quito  │        5 │     25 │
```

### Operaciones

| Método | Devuelve |
|---|---|
| `count()` | número de filas |
| `get(fila, "col")` / `num(fila, "col")` | una celda como texto / número |
| `set(fila, "col", valor)` / `add(list(...))` | cambiar una celda / añadir una fila |
| `texts("col")` / `numbers("col")` | la columna como `List<str>` / `List<float>` |
| `sum` `mean` `median` `min` `max` `stdev` | estadística de una columna |
| `unique("col")` | valores distintos |
| `select(list("a", "b"))` | tabla con esas columnas |
| `where("col", op, valor)` | filas que cumplen: `=` `!=` `>` `<` `>=` `<=` `contiene` `empieza` |
| `filter(fn(fila) => ...)` | filas para las que tu función devuelve `true` |
| `sort_by("col", descendente)` | ordenada (numérica si la columna es de números) |
| `head(n)` | primeras n filas |
| `group_sum` `group_mean` `group_count` | agrupar por una columna |
| `with_column("nueva", fn(fila) => ...)` | columna calculada |
| `describe()` | n, media, mín, mediana, máx y desviación de cada columna numérica |
| `show(n)` / `to_text()` | imprimir bonito |
| `save_csv(ruta)` / `to_csv()` / `to_json()` | exportar |

Todas las operaciones devuelven **tablas nuevas**: la original no cambia, así que
puedes encadenarlas sin miedo.

## Estadística (stats)

```lich
use stats

fn main()
    let notas = list(7.5, 9.0, 6.0, 8.5, 9.5)
    print(stats.mean(notas), stats.median(notas), stats.stdev(notas))
    print(stats.percentile(notas, 90))

    let horas = list(1.0, 2.0, 3.0, 4.0)
    let nota = list(5.0, 6.5, 8.0, 9.5)
    let recta = stats.linear_fit(horas, nota)
    print("con 5 horas: {recta.at(5.0):.1}")                // predicción
    print("correlación: {stats.correlation(horas, nota):.2}")
```

Funciones: `sum` `mean` `median` `mode` `min` `max` `variance` `stdev` `percentile`
`sorted` `normalize` `correlation` `linear_fit`.

## Base de datos clave-valor (store)

`store` guarda pares *clave = valor* en un archivo. Cada cambio se escribe al
momento y de forma **atómica** (si el programa se cierra a medias, el archivo no se
corrompe).

```lich
use store

fn main()
    var db = store.open("partida.db")
    db.set("jugador", "Ana")
    db.set_int("record", 1200)
    let visitas = db.incr("visitas")             // contador
    print(db.get("jugador"), db.get_int("record"), visitas)

    db.set("nivel.1", "completado")
    db.set("nivel.2", "bloqueado")
    for k in db.keys("nivel.")                   // claves con un prefijo
        print(k, "=", db.get(k))
```

| Método | Qué hace |
|---|---|
| `get` `get_int` `get_float` `get_bool` | leer (con valor por defecto opcional) |
| `set` `set_int` `set_float` `set_bool` | escribir |
| `incr(clave, n)` | sumar a un contador |
| `has` `delete` `keys(prefijo)` `count` `clear` | consultar y borrar |

> **Consejo:** organiza las claves con puntos (`usuario.ana.email`,
> `usuario.ana.edad`) y usa `keys("usuario.ana.")` para leer un grupo entero.

## Gráficas y librerías de Python

Para gráficas, Excel o aprendizaje automático puedes llamar a Python desde Lich:

```lich
use python

fn main()
    if not python.available() => return
    python.run("import statistics")
    print(python.eval("statistics.fmean([1, 2, 3, 4])"))
```

Más en [Interoperabilidad](36-interoperabilidad.md).
