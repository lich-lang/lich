# Bases de datos (`sql`)

El módulo `sql` habla con **SQLite**, **PostgreSQL** y **MySQL/MariaDB** con la misma
API. Las bibliotecas cliente se cargan al ejecutar: no hace falta configurar nada al
compilar.

```lich
use sql

fn main()
    let db = sql.open("sqlite::memory:")       // o "tienda.db" para un archivo
    db.exec("CREATE TABLE productos (id INTEGER PRIMARY KEY, nombre TEXT, precio REAL)")
    db.exec("INSERT INTO productos (nombre, precio) VALUES (?, ?)", list("Teclado", "25.5"))
    db.exec("INSERT INTO productos (nombre, precio) VALUES (?, ?)", list("Ratón", "12"))
    let filas = db.query("SELECT nombre, precio FROM productos WHERE precio > ? ORDER BY precio", list("10"))
    for i in 0..filas.count()
        print(filas.get(i, "nombre"), filas.float(i, "precio"))
    print("total:", db.value("SELECT SUM(precio) FROM productos"))
    db.close()
```

## Conectarse

| Dirección | Base de datos | Qué necesita |
|---|---|---|
| `"datos.db"` · `"sqlite:datos.db"` | SQLite en un archivo | nada (Windows trae `winsqlite3.dll`; o `sqlite3.dll`) |
| `"sqlite::memory:"` | SQLite en memoria | nada |
| `"postgres://usuario:clave@servidor:5432/bd"` | PostgreSQL | la biblioteca cliente `libpq` |
| `"mysql://usuario:clave@servidor:3306/bd"` | MySQL / MariaDB | `libmysql` o `libmariadb` |

`sql.open` detiene el programa con un mensaje claro si no puede conectar;
`sql.try_open` devuelve `nil` y deja el motivo en `sql.open_error()`:

```lich
use sql

fn main()
    let db = sql.try_open("postgres://ana:clave@localhost/tienda")
    if db == nil
        print("No se pudo conectar:", sql.open_error())
        return
    print(db.kind(), db.tables())
```

Si la biblioteca cliente está en otra carpeta, indícala con las variables
`LICH_SQLITE_DLL`, `LICH_LIBPQ` o `LICH_MYSQL_DLL`.

> **Nota:** la batería de pruebas de Lich comprueba SQLite en cada versión.
> PostgreSQL y MySQL usan sus bibliotecas cliente oficiales con la misma API; si
> encuentras alguna diferencia, abre un aviso de error con la consulta.

## Consultas con parámetros (seguridad)

> **Importante:** nunca pegues datos del usuario dentro del texto SQL. Usa `?` y pasa
> los valores en una lista: la base de datos los trata siempre como datos, así que
> la **inyección SQL** es imposible.

```lich
use sql

fn main()
    let db = sql.open("sqlite::memory:")
    db.exec("CREATE TABLE usuarios (nombre TEXT)")
    let entrada = "Ana'); DROP TABLE usuarios; --"      // un intento de ataque
    db.exec("INSERT INTO usuarios VALUES (?)", list(entrada))
    print(db.value("SELECT COUNT(*) FROM usuarios"))   // 1: el texto se guardó tal cual
```

Los parámetros se pasan como texto y los resultados vuelven como texto; conviértelos
con `filas.int(...)`, `filas.float(...)` o `filas.bool(...)`. `NULL` llega como `""`.

## Resultados

| Método | Devuelve |
|---|---|
| `filas.count()` · `filas.is_empty()` | número de filas / si no hay ninguna |
| `filas.get(i, "columna")` | el valor como texto |
| `filas.int(i, "c")` · `filas.float(i, "c")` · `filas.bool(i, "c")` | el valor convertido |
| `filas.first()` | la primera columna de la primera fila |
| `filas.show()` | imprime una tabla bonita en la terminal |
| `filas.to_table()` | una `data.Table` para filtrar, agrupar o exportar a CSV |

## Transacciones

```lich
use sql

fn main()
    let db = sql.open("sqlite::memory:")
    db.exec("CREATE TABLE cuentas (nombre TEXT, saldo INTEGER)")
    db.exec("INSERT INTO cuentas VALUES ('ana', 100), ('luis', 0)")
    db.begin()
    db.exec("UPDATE cuentas SET saldo = saldo - 30 WHERE nombre = 'ana'")
    db.exec("UPDATE cuentas SET saldo = saldo + 30 WHERE nombre = 'luis'")
    db.commit()                 // o db.rollback() para deshacerlo todo
    db.query("SELECT * FROM cuentas").show()
```

## Otras utilidades

* `db.tables()` — lista de tablas.
* `db.last_id()` — id de la última fila insertada.
* `db.kind()` — `"sqlite"`, `"postgres"` o `"mysql"`.
* `db.error()` — último error (si usas consultas que pueden fallar).
* `sql.quote(texto)` — escapa un texto para SQL (prefiere siempre los `?`).

En VS Code y en Scrakk Studio, el SQL que escribes dentro de `db.query("...")` se
resalta como SQL gracias a la gramática de Lich.
