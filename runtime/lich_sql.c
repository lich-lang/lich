/* ==========================================================================
 *  lich_sql.c — bases de datos SQL para Lich (módulo std/sql.lich)
 *
 *  Un solo API para SQLite, PostgreSQL y MySQL/MariaDB. Cada cliente se carga
 *  al ejecutar (no hace falta nada para compilar):
 *    SQLite      winsqlite3.dll (incluida en Windows 10+) / sqlite3.dll / libsqlite3-0.dll
 *                libsqlite3.so.0 (Linux) · libsqlite3.dylib (macOS)
 *    PostgreSQL  libpq.dll · libpq.so.5 · libpq.5.dylib
 *    MySQL       libmysql.dll / libmariadb.dll · libmysqlclient.so · libmariadb.so.3
 *  Se puede forzar una ruta con LICH_SQLITE_DLL, LICH_LIBPQ, LICH_MYSQL_DLL.
 *
 *  Los parámetros (?) se envían siempre como texto y la base de datos los
 *  convierte según la columna; los resultados vuelven como texto (NULL -> "").
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #define LOADLIB(n) ((void*)LoadLibraryA(n))
  #define SYM(l, n) ((void*)GetProcAddress((HMODULE)(l), n))
#elif !defined(__wasi__)
  #include <dlfcn.h>
  #define LOADLIB(n) dlopen(n, RTLD_NOW | RTLD_GLOBAL)
  #define SYM(l, n) dlsym(l, n)
#else
  #define LOADLIB(n) ((void*)0)
  #define SYM(l, n) ((void*)0)
#endif

enum { DB_SQLITE = 1, DB_PG = 2, DB_MYSQL = 3 };
typedef struct {
    int kind; void* h; char err[1024];
    lich_list cols;          /* [str] columnas de la última consulta */
    int64_t last_id;
} lich_db;
static lich_db* g_dbs[64];

static void* load_first(const char* env, const char* const* names) {
    const char* e = getenv(env);
    if (e && *e) { void* l = LOADLIB(e); if (l) return l; }
    for (int i = 0; names[i]; i++) { void* l = LOADLIB(names[i]); if (l) return l; }
    return NULL;
}

/* ------------------------------------------------------------------ SQLite */
static void* sq_lib;
static int (*sq_open)(const char*, void**, int, const char*);
static int (*sq_close)(void*);
static const char* (*sq_errmsg)(void*);
static int (*sq_prepare)(void*, const char*, int, void**, const char**);
static int (*sq_bind_text)(void*, int, const char*, int, void (*)(void*));
static int (*sq_step)(void*);
static int (*sq_finalize)(void*);
static int (*sq_column_count)(void*);
static const char* (*sq_column_name)(void*, int);
static const unsigned char* (*sq_column_text)(void*, int);
static int (*sq_column_bytes)(void*, int);
static int (*sq_changes)(void*);
static int64_t (*sq_last_rowid)(void*);
static int (*sq_bind_count)(void*);

static int sqlite_load(char* err) {
    if (sq_lib) return 1;
    static const char* const names[] = {
#ifdef _WIN32
        "winsqlite3.dll", "sqlite3.dll", "libsqlite3-0.dll",   /* primero la del sistema: las del PATH pueden ser de otro programa */
#elif defined(__APPLE__)
        "libsqlite3.dylib", "libsqlite3.0.dylib",
#else
        "libsqlite3.so.0", "libsqlite3.so",
#endif
        NULL };
    sq_lib = load_first("LICH_SQLITE_DLL", names);
    if (!sq_lib) { snprintf(err, 1024, "no se encontró SQLite en el equipo (sqlite3.dll / libsqlite3). En Windows 10+ viene incluida como winsqlite3.dll"); return 0; }
    sq_open = SYM(sq_lib, "sqlite3_open_v2"); sq_close = SYM(sq_lib, "sqlite3_close");
    sq_errmsg = SYM(sq_lib, "sqlite3_errmsg"); sq_prepare = SYM(sq_lib, "sqlite3_prepare_v2");
    sq_bind_text = SYM(sq_lib, "sqlite3_bind_text"); sq_step = SYM(sq_lib, "sqlite3_step");
    sq_finalize = SYM(sq_lib, "sqlite3_finalize"); sq_column_count = SYM(sq_lib, "sqlite3_column_count");
    sq_column_name = SYM(sq_lib, "sqlite3_column_name"); sq_column_text = SYM(sq_lib, "sqlite3_column_text");
    sq_column_bytes = SYM(sq_lib, "sqlite3_column_bytes"); sq_changes = SYM(sq_lib, "sqlite3_changes");
    sq_last_rowid = SYM(sq_lib, "sqlite3_last_insert_rowid"); sq_bind_count = SYM(sq_lib, "sqlite3_bind_parameter_count");
    if (!sq_open || !sq_prepare || !sq_step) { sq_lib = NULL; snprintf(err, 1024, "la biblioteca de SQLite encontrada no es compatible"); return 0; }
    return 1;
}

/* ------------------------------------------------------------------ PostgreSQL (libpq) */
static void* pg_lib;
static void* (*pq_connectdb)(const char*);
static int (*pq_status)(const void*);
static char* (*pq_errormsg)(const void*);
static void* (*pq_execparams)(void*, const char*, int, const void*, const char* const*, const int*, const int*, int);
static int (*pq_resultstatus)(const void*);
static char* (*pq_resulterror)(const void*);
static int (*pq_ntuples)(const void*);
static int (*pq_nfields)(const void*);
static char* (*pq_fname)(const void*, int);
static char* (*pq_getvalue)(const void*, int, int);
static int (*pq_getlength)(const void*, int, int);
static char* (*pq_cmdtuples)(void*);
static void (*pq_clear)(void*);
static void (*pq_finish)(void*);

static int pg_load(char* err) {
    if (pg_lib) return 1;
    static const char* const names[] = {
#ifdef _WIN32
        "libpq.dll",
#elif defined(__APPLE__)
        "libpq.5.dylib", "libpq.dylib",
#else
        "libpq.so.5", "libpq.so",
#endif
        NULL };
    pg_lib = load_first("LICH_LIBPQ", names);
    if (!pg_lib) { snprintf(err, 1024, "no se encontró el cliente de PostgreSQL (libpq). Instálalo con PostgreSQL o indica su ruta en LICH_LIBPQ"); return 0; }
    pq_connectdb = SYM(pg_lib, "PQconnectdb"); pq_status = SYM(pg_lib, "PQstatus"); pq_errormsg = SYM(pg_lib, "PQerrorMessage");
    pq_execparams = SYM(pg_lib, "PQexecParams"); pq_resultstatus = SYM(pg_lib, "PQresultStatus");
    pq_resulterror = SYM(pg_lib, "PQresultErrorMessage"); pq_ntuples = SYM(pg_lib, "PQntuples"); pq_nfields = SYM(pg_lib, "PQnfields");
    pq_fname = SYM(pg_lib, "PQfname"); pq_getvalue = SYM(pg_lib, "PQgetvalue"); pq_getlength = SYM(pg_lib, "PQgetlength");
    pq_cmdtuples = SYM(pg_lib, "PQcmdTuples"); pq_clear = SYM(pg_lib, "PQclear"); pq_finish = SYM(pg_lib, "PQfinish");
    if (!pq_connectdb || !pq_execparams) { pg_lib = NULL; snprintf(err, 1024, "la biblioteca libpq encontrada no es compatible"); return 0; }
    return 1;
}

/* ------------------------------------------------------------------ MySQL / MariaDB */
static void* my_lib;
static void* (*my_init)(void*);
static void* (*my_connect)(void*, const char*, const char*, const char*, const char*, unsigned, const char*, unsigned long);
static const char* (*my_error)(void*);
static int (*my_query)(void*, const char*, unsigned long);
static void* (*my_store)(void*);
static unsigned (*my_num_fields)(void*);
static void* (*my_field_direct)(void*, unsigned);
static char** (*my_fetch_row)(void*);
static unsigned long* (*my_lengths)(void*);
static void (*my_free_result)(void*);
static uint64_t (*my_affected)(void*);
static uint64_t (*my_insert_id)(void*);
static unsigned long (*my_escape)(void*, char*, const char*, unsigned long);
static void (*my_close)(void*);

static int mysql_load(char* err) {
    if (my_lib) return 1;
    static const char* const names[] = {
#ifdef _WIN32
        "libmysql.dll", "libmariadb.dll",
#elif defined(__APPLE__)
        "libmysqlclient.dylib", "libmariadb.3.dylib",
#else
        "libmysqlclient.so.21", "libmysqlclient.so", "libmariadb.so.3", "libmariadb.so",
#endif
        NULL };
    my_lib = load_first("LICH_MYSQL_DLL", names);
    if (!my_lib) { snprintf(err, 1024, "no se encontró el cliente de MySQL/MariaDB (libmysql / libmariadb). Indica su ruta en LICH_MYSQL_DLL"); return 0; }
    my_init = SYM(my_lib, "mysql_init"); my_connect = SYM(my_lib, "mysql_real_connect"); my_error = SYM(my_lib, "mysql_error");
    my_query = SYM(my_lib, "mysql_real_query"); my_store = SYM(my_lib, "mysql_store_result"); my_num_fields = SYM(my_lib, "mysql_num_fields");
    my_field_direct = SYM(my_lib, "mysql_fetch_field_direct"); my_fetch_row = SYM(my_lib, "mysql_fetch_row");
    my_lengths = SYM(my_lib, "mysql_fetch_lengths"); my_free_result = SYM(my_lib, "mysql_free_result");
    my_affected = SYM(my_lib, "mysql_affected_rows"); my_insert_id = SYM(my_lib, "mysql_insert_id");
    my_escape = SYM(my_lib, "mysql_real_escape_string"); my_close = SYM(my_lib, "mysql_close");
    if (!my_init || !my_connect || !my_query) { my_lib = NULL; snprintf(err, 1024, "la biblioteca de MySQL encontrada no es compatible"); return 0; }
    return 1;
}

/* ------------------------------------------------------------------ utilidades */
static char g_open_err[1024];
static lich_db* db_of(int64_t h) { return (h > 0 && h < 64) ? g_dbs[h] : NULL; }
static char* cdup(lich_str s) { char* p = (char*)malloc((size_t)s.len + 1); memcpy(p, s.ptr, (size_t)s.len); p[s.len] = 0; return p; }
static int startswith(const char* s, const char* p) { return strncmp(s, p, strlen(p)) == 0; }
static void push_str(lich_list* l, const char* s, int64_t n) { lich_str v = { s, n, 1 }; v = lich_str_own(v); lich_list_push(l, &v, sizeof v); }
static void set_cols_clear(lich_db* d) { lich_list_free_strs(&d->cols); memset(&d->cols, 0, sizeof d->cols); }

/* "?" -> "$1", "$2"... fuera de comillas (PostgreSQL) */
static char* pg_placeholders(const char* sql) {
    size_t n = strlen(sql); char* out = (char*)malloc(n * 4 + 16); size_t o = 0; int k = 0; char q = 0;
    for (size_t i = 0; i < n; i++) {
        char c = sql[i];
        if (q) { if (c == q) q = 0; out[o++] = c; continue; }
        if (c == '\'' || c == '"') { q = c; out[o++] = c; continue; }
        if (c == '?') { o += (size_t)sprintf(out + o, "$%d", ++k); continue; }
        out[o++] = c;
    }
    out[o] = 0; return out;
}

/* "?" -> 'valor escapado' (MySQL; texto que el servidor convierte según la columna) */
static char* my_interpolate(lich_db* d, const char* sql, const lich_list* params) {
    size_t cap = strlen(sql) + 64; for (int64_t i = 0; i < params->len; i++) cap += (size_t)((lich_str*)params->data)[i].len * 2 + 3;
    char* out = (char*)malloc(cap); size_t o = 0; int64_t k = 0; char q = 0;
    for (const char* p = sql; *p; p++) {
        char c = *p;
        if (q) { if (c == q) q = 0; out[o++] = c; continue; }
        if (c == '\'' || c == '"') { q = c; out[o++] = c; continue; }
        if (c == '?' && k < params->len) {
            lich_str v = ((lich_str*)params->data)[k++];
            out[o++] = '\'';
            o += my_escape(d->h, out + o, v.ptr, (unsigned long)v.len);
            out[o++] = '\'';
            continue;
        }
        out[o++] = c;
    }
    out[o] = 0; return out;
}

/* ------------------------------------------------------------------ API */
int64_t lich_sql_open(lich_str url_s) {
    g_open_err[0] = 0;
    int slot = 0;
    for (int i = 1; i < 64; i++) if (!g_dbs[i]) { slot = i; break; }
    if (!slot) { snprintf(g_open_err, sizeof g_open_err, "demasiadas conexiones abiertas (máximo 63)"); return 0; }
    char* url = cdup(url_s);
    lich_db* d = (lich_db*)calloc(1, sizeof(lich_db));
    int ok = 0;
    if (startswith(url, "postgres://") || startswith(url, "postgresql://") || startswith(url, "pg:")) {
        d->kind = DB_PG;
        if (pg_load(g_open_err)) {
            const char* conn = startswith(url, "pg:") ? url + 3 : url;
            d->h = pq_connectdb(conn);
            if (d->h && pq_status(d->h) == 0) ok = 1;
            else { snprintf(g_open_err, sizeof g_open_err, "PostgreSQL: %s", d->h ? pq_errormsg(d->h) : "sin memoria"); if (d->h) pq_finish(d->h); }
        }
    } else if (startswith(url, "mysql://") || startswith(url, "mariadb://")) {
        d->kind = DB_MYSQL;
        if (mysql_load(g_open_err)) {
            /* mysql://usuario:clave@servidor:puerto/basedatos */
            char user[256] = "", pass[256] = "", host[256] = "localhost", db[256] = ""; unsigned port = 3306;
            const char* p = strstr(url, "://") + 3;
            const char* at = strchr(p, '@');
            if (at) {
                const char* colon = memchr(p, ':', (size_t)(at - p));
                if (colon) { snprintf(user, sizeof user, "%.*s", (int)(colon - p), p); snprintf(pass, sizeof pass, "%.*s", (int)(at - colon - 1), colon + 1); }
                else snprintf(user, sizeof user, "%.*s", (int)(at - p), p);
                p = at + 1;
            }
            const char* slash = strchr(p, '/');
            const char* end = slash ? slash : p + strlen(p);
            const char* colon = memchr(p, ':', (size_t)(end - p));
            if (colon) { snprintf(host, sizeof host, "%.*s", (int)(colon - p), p); port = (unsigned)atoi(colon + 1); }
            else if (end > p) snprintf(host, sizeof host, "%.*s", (int)(end - p), p);
            if (slash) snprintf(db, sizeof db, "%s", slash + 1);
            d->h = my_init(NULL);
            if (d->h && my_connect(d->h, host, user, pass, db[0] ? db : NULL, port, NULL, 0)) ok = 1;
            else { snprintf(g_open_err, sizeof g_open_err, "MySQL: %s", d->h ? my_error(d->h) : "sin memoria"); if (d->h) my_close(d->h); }
        }
    } else {
        d->kind = DB_SQLITE;
        if (sqlite_load(g_open_err)) {
            const char* path = startswith(url, "sqlite://") ? url + 9 : startswith(url, "sqlite:") ? url + 7 : url;
            /* SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_URI */
            if (sq_open(path, &d->h, 0x02 | 0x04 | 0x40, NULL) == 0) ok = 1;
            else { snprintf(g_open_err, sizeof g_open_err, "SQLite: %s", d->h ? sq_errmsg(d->h) : "no se pudo abrir"); if (d->h) sq_close(d->h); }
        }
    }
    free(url);
    if (!ok) { free(d); return 0; }
    g_dbs[slot] = d;
    return slot;
}

lich_str lich_sql_open_error(void) { return lich_str_from_cstr(g_open_err); }
lich_str lich_sql_error(int64_t h) { lich_db* d = db_of(h); return lich_str_from_cstr(d ? d->err : "conexión cerrada"); }
int64_t lich_sql_kind_id(int64_t h) { lich_db* d = db_of(h); return d ? d->kind : 0; }
int64_t lich_sql_last_id(int64_t h) { lich_db* d = db_of(h); return d ? d->last_id : 0; }
lich_list lich_sql_columns(int64_t h) { lich_db* d = db_of(h); return d ? lich_list_clone_strs(&d->cols) : (lich_list){0}; }

/* Ejecuta sql con parámetros. rows != NULL -> guarda las filas ([[str]]). Devuelve filas afectadas o -1. */
static int64_t run(int64_t h, lich_str sql_s, lich_list params, lich_list* rows) {
    lich_db* d = db_of(h);
    if (!d) return -1;
    d->err[0] = 0;
    set_cols_clear(d);
    char* sql = cdup(sql_s);
    int64_t affected = -1;
    if (d->kind == DB_SQLITE) {
        const char* tail = sql;
        affected = 0;
        while (tail && *tail) {
            void* st = NULL;
            const char* next = NULL;
            if (sq_prepare(d->h, tail, -1, &st, &next) != 0) { snprintf(d->err, sizeof d->err, "%s", sq_errmsg(d->h)); affected = -1; break; }
            if (!st) { tail = next; continue; }   /* sólo espacios o comentarios */
            int nb = sq_bind_count ? sq_bind_count(st) : 0;
            for (int i = 0; i < nb && i < params.len; i++) {
                lich_str v = ((lich_str*)params.data)[i];
                sq_bind_text(st, i + 1, v.ptr, (int)v.len, (void (*)(void*))(intptr_t)-1);   /* SQLITE_TRANSIENT */
            }
            int nc = sq_column_count(st);
            if (rows && nc > 0 && d->cols.len == 0) for (int c = 0; c < nc; c++) { const char* n = sq_column_name(st, c); push_str(&d->cols, n, (int64_t)strlen(n)); }
            int rc;
            while ((rc = sq_step(st)) == 100) {      /* SQLITE_ROW */
                if (rows) {
                    lich_list row = { 0 };
                    for (int c = 0; c < nc; c++) {
                        const unsigned char* t = sq_column_text(st, c);
                        push_str(&row, t ? (const char*)t : "", t ? sq_column_bytes(st, c) : 0);
                    }
                    lich_list_push(rows, &row, sizeof row);
                }
            }
            if (rc != 101) { snprintf(d->err, sizeof d->err, "%s", sq_errmsg(d->h)); sq_finalize(st); affected = -1; break; }  /* SQLITE_DONE */
            sq_finalize(st);
            affected = sq_changes(d->h);
            d->last_id = sq_last_rowid(d->h);
            tail = next;
        }
    } else if (d->kind == DB_PG) {
        char* q = pg_placeholders(sql);
        const char** vals = (const char**)calloc((size_t)params.len + 1, sizeof(char*));
        for (int64_t i = 0; i < params.len; i++) vals[i] = cdup(((lich_str*)params.data)[i]);
        void* res = pq_execparams(d->h, q, (int)params.len, NULL, vals, NULL, NULL, 0);
        int stt = res ? pq_resultstatus(res) : 7;
        if (stt == 1 || stt == 2) {          /* PGRES_COMMAND_OK, PGRES_TUPLES_OK */
            int nr = pq_ntuples(res), nc = pq_nfields(res);
            if (rows) {
                for (int c = 0; c < nc; c++) { const char* n = pq_fname(res, c); push_str(&d->cols, n, (int64_t)strlen(n)); }
                for (int r = 0; r < nr; r++) {
                    lich_list row = { 0 };
                    for (int c = 0; c < nc; c++) push_str(&row, pq_getvalue(res, r, c), pq_getlength(res, r, c));
                    lich_list_push(rows, &row, sizeof row);
                }
            }
            const char* ct = pq_cmdtuples(res);
            affected = (ct && *ct) ? atoll(ct) : nr;
        } else snprintf(d->err, sizeof d->err, "%s", res ? pq_resulterror(res) : pq_errormsg(d->h));
        if (res) pq_clear(res);
        for (int64_t i = 0; i < params.len; i++) free((void*)vals[i]);
        free(vals); free(q);
    } else if (d->kind == DB_MYSQL) {
        char* q = my_interpolate(d, sql, &params);
        if (my_query(d->h, q, (unsigned long)strlen(q)) != 0) snprintf(d->err, sizeof d->err, "%s", my_error(d->h));
        else {
            void* res = my_store(d->h);
            if (res) {
                unsigned nc = my_num_fields(res);
                if (rows) for (unsigned c = 0; c < nc; c++) { const char* n = *(const char**)my_field_direct(res, c); push_str(&d->cols, n, (int64_t)strlen(n)); }
                char** r;
                int64_t nr = 0;
                while ((r = my_fetch_row(res)) != NULL) {
                    unsigned long* lens = my_lengths(res);
                    nr++;
                    if (rows) {
                        lich_list row = { 0 };
                        for (unsigned c = 0; c < nc; c++) push_str(&row, r[c] ? r[c] : "", r[c] ? (int64_t)lens[c] : 0);
                        lich_list_push(rows, &row, sizeof row);
                    }
                }
                my_free_result(res);
                affected = nr;
            } else affected = (int64_t)my_affected(d->h);
            d->last_id = (int64_t)my_insert_id(d->h);
        }
        free(q);
    }
    free(sql);
    return affected;
}

int64_t lich_sql_exec(int64_t h, lich_str sql, lich_list params) { return run(h, sql, params, NULL); }

lich_list lich_sql_query(int64_t h, lich_str sql, lich_list params, bool* ok) {
    lich_list rows = { 0 };
    int64_t r = run(h, sql, params, &rows);
    *ok = r >= 0;
    return rows;
}

void lich_sql_close(int64_t h) {
    lich_db* d = db_of(h);
    if (!d) return;
    if (d->kind == DB_SQLITE && sq_close) sq_close(d->h);
    else if (d->kind == DB_PG && pq_finish) pq_finish(d->h);
    else if (d->kind == DB_MYSQL && my_close) my_close(d->h);
    set_cols_clear(d);
    free(d);
    g_dbs[h] = NULL;
}
