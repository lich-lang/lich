/* ==========================================================================
 *  lich_rt.h  —  Runtime del lenguaje Lich
 *  Todo programa Lich compilado incluye este archivo. Contiene los tipos
 *  base (str, listas, mapas), el arena temporal y las funciones de soporte.
 * ========================================================================== */
#ifndef LICH_RT_H
#define LICH_RT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

#define LICH_RT_VERSION "0.2.0 Alpha.0"

/* ---- str: texto UTF-8 inmutable --------------------------------------
 * own = 0 -> estático (literal)  | 1 -> temporal/prestado | 2 -> propio (heap) */
typedef struct { const char* ptr; int64_t len; int64_t own; } lich_str;
#define LICH_S(s) ((lich_str){ (s), (int64_t)(sizeof(s) - 1), 0 })
#define LICH_LOC __FILE__, __LINE__
#define LICH_STR_(x) #x
#define LICH_XSTR(x) LICH_STR_(x)
#ifdef __USER_LABEL_PREFIX__
  #define LICH_SYM(n) LICH_XSTR(__USER_LABEL_PREFIX__) n
#else
  #define LICH_SYM(n) n
#endif

/* ---- listas dinámicas [T] -------------------------------------------- */
typedef struct { void* data; int64_t len, cap, esize; } lich_list;

/* ---- mapas {K: V} (kind 1 = clave str, 2 = clave entera) -------------- */
typedef struct { uint8_t* state; void* keys; void* vals; int64_t cap, len, vsize, kind; } lich_map;

/* ---- pila de llamadas (trazas en modo debug) --------------------------- */
typedef struct lich_frame { const char* fn; const char* file; volatile int line; struct lich_frame* prev; } lich_frame;
#if defined(__GNUC__) || defined(__clang__)
  #define LICH_TLS __thread
#else
  #define LICH_TLS
#endif
extern LICH_TLS lich_frame* volatile lich_top;
#if defined(LICH_TRACE) && (defined(__GNUC__) || defined(__clang__))
static inline void lich_frame_pop(lich_frame* f) { lich_top = f->prev; __asm__ volatile("" ::: "memory"); }
#define LICH_FRAME(n) lich_frame lich_fr __attribute__((cleanup(lich_frame_pop))) = { n, __FILE__, __LINE__, lich_top }; lich_top = &lich_fr; __asm__ volatile("" ::: "memory")
#define LICH_LN(n) (lich_fr.line = (n))
#else
#define LICH_FRAME(n) ((void)0)
#define LICH_LN(n) ((void)0)
#endif
void lich_print_trace(void);

/* ---- núcleo ------------------------------------------------------------ */
void lich_rt_init(int argc, char** argv);
void lich_rt_exit(void);
_Noreturn void lich_panic(const char* file, int line, const char* fmt, ...);
void lich_assert(bool ok, const char* expr, const char* file, int line);
void* lich_alloc(int64_t size);                 /* memoria a cero */
void* lich_dup(const void* src, int64_t size);
void  lich_free(void* p);
int64_t lich_allocations(void);          /* reservas del montón desde el inicio */

/* ---- arena temporal (textos intermedios) ------------------------------- */
void*   lich_temp_alloc(int64_t n);
extern LICH_TLS int lich_t_cur; extern LICH_TLS int64_t lich_t_off;
static inline int64_t lich_temp_mark(void) { return ((int64_t)lich_t_cur << 40) | lich_t_off; }
static inline void lich_temp_restore(int64_t m) { lich_t_cur = (int)(m >> 40); lich_t_off = m & (((int64_t)1 << 40) - 1); }
int64_t lich_temp_used(void);

/* ---- str --------------------------------------------------------------- */
lich_str lich_str_own(lich_str s);
void    lich_str_drop(lich_str* s);
void    lich_str_assign(lich_str* dst, lich_str v);
lich_str lich_str_ret(lich_str s);
lich_str lich_str_take(lich_str s);
lich_str lich_str_cat(lich_str a, lich_str b);
bool    lich_str_eq(lich_str a, lich_str b);
int     lich_str_cmp(lich_str a, lich_str b);
const char* lich_str_cstr(lich_str s);
lich_str lich_str_from_cstr(const char* s);
uint8_t lich_str_at(lich_str s, int64_t i, const char* f, int ln);
lich_str lich_str_slice(lich_str s, int64_t a, int64_t b, const char* f, int ln);
lich_str lich_str_upper(lich_str s);
lich_str lich_str_lower(lich_str s);
lich_str lich_str_trim(lich_str s);
bool    lich_str_contains(lich_str s, lich_str sub);
bool    lich_str_starts_with(lich_str s, lich_str p);
bool    lich_str_ends_with(lich_str s, lich_str p);
int64_t lich_str_find(lich_str s, lich_str sub);
lich_str lich_str_replace(lich_str s, lich_str from, lich_str to);
lich_str lich_str_repeat(lich_str s, int64_t n);
lich_list lich_str_split(lich_str s, lich_str sep);
lich_list lich_str_lines(lich_str s);
int64_t lich_str_to_int(lich_str s);
double  lich_str_to_float(lich_str s);
bool    lich_str_is_number(lich_str s);
lich_str lich_str_from_byte(uint8_t c);
lich_str lich_str_from_cp(int64_t cp);
uint64_t lich_str_hash(lich_str s);
int64_t lich_str_count(lich_str s, lich_str sub);
lich_str lich_str_reverse(lich_str s);
int64_t lich_str_rfind(lich_str s, lich_str sub);
lich_str lich_str_trim_start(lich_str s);
lich_str lich_str_trim_end(lich_str s);
int64_t lich_str_char_count(lich_str s);
lich_str lich_str_capitalize(lich_str s);
bool    lich_str_is_alpha(lich_str s);
bool    lich_str_is_digit(lich_str s);
bool    lich_str_is_space(lich_str s);
bool    lich_str_is_upper(lich_str s);
bool    lich_str_is_lower(lich_str s);
lich_str lich_str_remove_prefix(lich_str s, lich_str p);
lich_str lich_str_remove_suffix(lich_str s, lich_str p);
lich_list lich_str_words(lich_str s);
lich_list lich_str_chars(lich_str s);
lich_str lich_str_pad(lich_str s, int64_t width, lich_str fill, int mode);
bool    lich_str_matches(lich_str s, lich_str pattern);   /* lich_extra.c */

/* ---- constructor de textos (interpolación) ------------------------------ */
void    lich_sb_begin(void);
lich_str lich_sb_end(void);
void    lich_sb_print(int newline, int to_stderr);
void    lich_sb_lit(const char* s, int64_t n);
void    lich_sb_str(lich_str s);
void    lich_sb_quoted(lich_str s);
void    lich_sb_cstr(const char* s);
void    lich_sb_i64(int64_t v);
void    lich_sb_u64(uint64_t v);
void    lich_sb_f64(double v);
void    lich_sb_f32(float v);
void    lich_sb_fixed(double v, int prec);
void    lich_sb_hex(uint64_t v, int upper);
void    lich_sb_bin(uint64_t v);
void    lich_sb_bool(bool v);
void    lich_sb_ptr(const void* p);
void    lich_sb_byte(uint8_t c);
void    lich_sb_mark(void);
void    lich_sb_pad(int64_t width, int align, char fill);

/* ---- listas ------------------------------------------------------------ */
void    lich_list_grow(lich_list* l, int64_t es);
static inline void* lich_list_push(lich_list* l, const void* v, int64_t es) {
    if (__builtin_expect(l->len == l->cap, 0)) lich_list_grow(l, es);
    void* slot = (char*)l->data + l->len * es; memcpy(slot, v, (size_t)es); l->len++;
    return slot;
}
void*   lich_list_pop(lich_list* l, const char* f, int ln);
void    lich_list_insert(lich_list* l, int64_t i, const void* v, int64_t es, const char* f, int ln);
void*   lich_list_remove(lich_list* l, int64_t i, const char* f, int ln);
void    lich_list_clear(lich_list* l);
void    lich_list_free(lich_list* l);
void    lich_list_free_strs(lich_list* l);
void    lich_list_reserve(lich_list* l, int64_t n, int64_t es);
lich_list lich_list_lit(const void* items, int64_t n, int64_t es);
lich_list lich_list_clone(const lich_list* l, int64_t es);
lich_list lich_list_slice(const lich_list* l, int64_t a, int64_t b, int64_t es, const char* f, int ln);
int64_t lich_list_find_mem(const lich_list* l, const void* v, int64_t es);
int64_t lich_list_find_str(const lich_list* l, lich_str v);
void    lich_list_reverse(lich_list* l, int64_t es);
void    lich_list_sort(lich_list* l, int kind);   /* 1 i64,2 u64,3 f64,4 str,5 i32,6 f32,7 u8,8 i8,9 i16,10 u16,11 u32 */
lich_str lich_list_join(const lich_list* l, lich_str sep);
static inline void* lich_list_at(const lich_list* l, int64_t i, int64_t es, const char* f, int ln) {
#ifndef LICH_NO_BOUNDS
    if (__builtin_expect((uint64_t)i >= (uint64_t)l->len, 0))
        lich_panic(f, ln, "índice %lld fuera de rango (la lista tiene %lld elementos)", (long long)i, (long long)l->len);
#endif
    return (char*)l->data + i * es;
}
static inline int64_t lich_chk(int64_t i, int64_t n, const char* f, int ln) {
#ifndef LICH_NO_BOUNDS
    if (__builtin_expect((uint64_t)i >= (uint64_t)n, 0))
        lich_panic(f, ln, "índice %lld fuera de rango (tamaño %lld)", (long long)i, (long long)n);
#endif
    return i;
}

/* división entera comprobada (sólo en modo debug) */
static inline int64_t lich_nz(int64_t b, const char* f, int ln) {
    if (__builtin_expect(b == 0, 0)) lich_panic(f, ln, "división entre cero");
    return b;
}
#ifdef LICH_TRACE
  #define LICH_NZ(b) ((__typeof__(b))lich_nz((int64_t)(b), __FILE__, __LINE__))
#else
  #define LICH_NZ(b) (b)
#endif

/* ---- mapas --------------------------------------------------------------- */
void*   lich_map_slot_s(lich_map* m, lich_str k, int64_t vs);
void*   lich_map_slot_i(lich_map* m, int64_t k, int64_t vs);
void*   lich_map_set_s(lich_map* m, lich_str k, const void* v, int64_t vs);
void*   lich_map_set_i(lich_map* m, int64_t k, const void* v, int64_t vs);
void*   lich_map_get_s(const lich_map* m, lich_str k, const char* f, int ln);
void*   lich_map_get_i(const lich_map* m, int64_t k, const char* f, int ln);
void*   lich_map_find_s(const lich_map* m, lich_str k);
void*   lich_map_find_i(const lich_map* m, int64_t k);
bool    lich_map_remove_s(lich_map* m, lich_str k);
bool    lich_map_remove_i(lich_map* m, int64_t k);
void    lich_map_clear(lich_map* m);
void    lich_map_free(lich_map* m);
void    lich_map_clear_sv(lich_map* m);
void    lich_map_free_sv(lich_map* m);
int64_t lich_map_next(const lich_map* m, int64_t i);
lich_str* lich_map_key_s(const lich_map* m, int64_t i);
int64_t* lich_map_key_i(const lich_map* m, int64_t i);
void*   lich_map_val(const lich_map* m, int64_t i);
lich_map lich_map_lit_s(const lich_str* keys, const void* vals, int64_t n, int64_t vs);
lich_map lich_map_lit_i(const int64_t* keys, const void* vals, int64_t n, int64_t vs);
lich_list lich_map_keys(const lich_map* m);
lich_list lich_map_values(const lich_map* m);
lich_list lich_map_values_strs(const lich_map* m);
lich_list lich_map_keys_as(const lich_map* m, int64_t ksize);
lich_list lich_list_clone_strs(const lich_list* l);

/* ---- utilidades numéricas -------------------------------------------- */
int64_t lich_ipow(int64_t b, int64_t e);
static inline int64_t lich_min_i(int64_t a, int64_t b) { return a < b ? a : b; }
static inline int64_t lich_max_i(int64_t a, int64_t b) { return a > b ? a : b; }
static inline uint64_t lich_min_u(uint64_t a, uint64_t b) { return a < b ? a : b; }
static inline uint64_t lich_max_u(uint64_t a, uint64_t b) { return a > b ? a : b; }
static inline double lich_min_f(double a, double b) { return a < b ? a : b; }
static inline double lich_max_f(double a, double b) { return a > b ? a : b; }
static inline int64_t lich_abs_i(int64_t a) { return a < 0 ? -a : a; }
static inline int64_t lich_clamp_i(int64_t v, int64_t a, int64_t b) { return v < a ? a : (v > b ? b : v); }
static inline double lich_clamp_f(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }

/* ---- sistema: tiempo, azar, archivos, SO, consola ------------------------- */
double  lich_time_now(void);
int64_t lich_time_unix(void);
/* Reloj de every/after: el real, o el del juego si hay una ventana de game abierta
 * (que se para en pausa y va más despacio en cámara lenta). */
extern double (*lich_clock_hook)(void);
static inline double lich_clock(void) { return lich_clock_hook ? lich_clock_hook() : lich_time_now(); }
void    lich_time_sleep(int64_t ms);
void    lich_rand_seed(uint64_t s);
uint64_t lich_rand_u64(void);
double  lich_rand_f64(void);
int64_t lich_rand_range(int64_t a, int64_t b);
lich_str lich_fs_read(lich_str path);
bool    lich_fs_write(lich_str path, lich_str data);
bool    lich_fs_append(lich_str path, lich_str data);
bool    lich_fs_exists(lich_str path);
bool    lich_fs_remove(lich_str path);
bool    lich_fs_mkdir(lich_str path);
lich_list lich_fs_list(lich_str path);
lich_list lich_os_args(void);
lich_str lich_os_env(lich_str name);
_Noreturn void lich_os_exit(int64_t code);
int64_t lich_os_run(lich_str cmd);
lich_str lich_os_platform(void);
void lich_cli_parse(int argc, char** argv, int n, const char** names, const char** kinds, const char** defs, const char* doc);
lich_str lich_cli_str(int64_t i);
int64_t lich_cli_int(int64_t i);
double lich_cli_float(int64_t i);
bool lich_cli_bool(int64_t i);
lich_list lich_cli_rest(void);
lich_str lich_os_exe_path(void);
bool    lich_os_set_env(lich_str name, lich_str value);
int64_t lich_os_memory_used(void);
bool    lich_fs_write_sync(lich_str path, lich_str data);
lich_str lich_os_ui_lang(void);
int64_t lich_os_memory_peak(void);
int64_t lich_proc_spawn(lich_str exe, lich_list args);
int64_t lich_proc_start(lich_str exe, lich_list args);
int64_t lich_proc_start2(lich_str exe, lich_list args, bool capture);
lich_str lich_proc_read(int64_t id);
lich_str lich_proc_captured(int64_t id);
bool    lich_proc_running(int64_t id);
int64_t lich_proc_wait(int64_t id);
bool    lich_proc_kill(int64_t id);
int64_t lich_proc_os_pid(int64_t id);
int64_t lich_prof_id(lich_str name);
void    lich_prof_add(int64_t id, double secs);
void    lich_prof_frame(void);
void    lich_prof_reset(void);
int64_t lich_prof_count(void);
int64_t lich_prof_frames(void);
lich_str lich_prof_name(int64_t i);
double  lich_prof_avg(int64_t i);
double  lich_prof_p99(int64_t i);
double  lich_prof_last(int64_t i);
double  lich_prof_calls(int64_t i);
double  lich_prof_total(int64_t i);
int64_t lich_prof_total_calls(int64_t i);
double  lich_prof_frame_avg(void);
double  lich_prof_frame_p99(void);
lich_str lich_io_read_line(void);
lich_str lich_io_read_all(void);
void    lich_io_flush(void);

/* ---- lich_extra.c ------------------------------------------------------ */
bool    lich_fs_is_dir(lich_str p);
int64_t lich_fs_size(lich_str p);
int64_t lich_fs_mtime(lich_str p);
bool    lich_fs_rename(lich_str a, lich_str b);
bool    lich_fs_copy(lich_str a, lich_str b);
lich_str lich_path_cwd(void);
bool    lich_path_chdir(lich_str p);
lich_str lich_path_abs(lich_str p);
int64_t lich_time_unix_ms(void);
void    lich_buf_add(lich_list* b, lich_str s);
lich_str lich_buf_str(lich_list* b);

/* ---- funciones únicas de Lich ------------------------------------------ */
static inline bool lich_in_range_i(int64_t x, int64_t a, int64_t b, int inc) { return x >= a && (inc ? x <= b : x < b); }
static inline bool lich_in_range_f(double x, double a, double b, int inc) { return x >= a && (inc ? x <= b : x < b); }
bool    lich_str_has_byte(lich_str s, int64_t c);
double  lich_tweak(int id, const char* file, int line, double def);
typedef void (*lich_bench_fn)(void);
void    lich_bench_run(const char* name, lich_bench_fn fn);
void    lich_sb_dbg_tag(void);
#ifdef _WIN32
  #define LICH_EXPORT __declspec(dllexport)
#else
  #define LICH_EXPORT __attribute__((visibility("default")))
#endif

/* ---- JSON automático (to_json / from_json) ------------------------------- */
typedef struct lich_jv { int kind; double num; lich_str s; int64_t n; struct lich_jv** items; lich_str* keys; } lich_jv;
/* kind: 0 null · 1 bool · 2 número · 3 texto · 4 lista · 5 objeto */
void    lich_sb_json_str(lich_str s);
void    lich_sb_json_num(double v);
lich_jv* lich_json_parse(lich_str text, const char* f, int ln);
lich_jv* lich_jv_get(const lich_jv* o, const char* key);
double  lich_jv_num(const lich_jv* v);
bool    lich_jv_bool(const lich_jv* v);
lich_str lich_jv_str(const lich_jv* v);
void    lich_jv_free(lich_jv* v);

/* ---- contratos (requires / ensures): activos en modo desarrollo -------- */
#ifdef LICH_TRACE
  #define LICH_CONTRACT(cond, what, msg) do { if (__builtin_expect(!(cond), 0)) { \
      if (msg) lich_panic(__FILE__, __LINE__, "%s\n  pista: %s", what, (const char*)(msg)); \
      else lich_panic(__FILE__, __LINE__, "%s", what); } } while (0)
#else
  #define LICH_CONTRACT(cond, what, msg) ((void)0)
#endif

/* ---- clases e interfaces (POO) -----------------------------------------
 * Cada objeto empieza con un puntero a la tabla de su clase (vtable). La tabla
 * enlaza con la de la clase padre, guarda los métodos (para el despacho
 * dinámico) y las tablas de las interfaces que implementa. */
typedef void (*lich_vfn)(void);
typedef struct lich_itab { int32_t id; const lich_vfn* m; } lich_itab;
typedef struct lich_vt {
    const struct lich_vt* parent;
    const char* name;
    const lich_vfn* m;
    const lich_itab* it;
    int32_t nit;
    void (*fmt)(const void*);
    void (*drop)(void*);
} lich_vt;
typedef struct lich_obj { const lich_vt* lich_vt_; } lich_obj;
typedef struct { void* o; const lich_vfn* m; } lich_iface;
#define LICH_VT(o) (((const lich_obj*)(o))->lich_vt_)
void*   lich_obj_new(int64_t size, const lich_vt* vt);
void*   lich_obj_dup(const void* src, int64_t size);
void    lich_obj_free(void* o);
void*   lich_obj_cast(void* o, const lich_vt* t, const char* f, int ln);
void    lich_sb_obj(const void* o);
_Noreturn void lich_nil_call(const char* what, const char* f, int ln);
static inline void* lich_nn(const void* p, const char* what, const char* f, int ln) {
    if (__builtin_expect(!p, 0)) lich_nil_call(what, f, ln);
    return (void*)(uintptr_t)p;
}
#ifdef LICH_TRACE
  #define LICH_NN(p, what) ((__typeof__(p))lich_nn((p), what, __FILE__, __LINE__))
#else
  #define LICH_NN(p, what) (p)
#endif
static inline bool lich_is(const void* o, const lich_vt* t) {
    if (!o) return false;
    for (const lich_vt* v = LICH_VT(o); v; v = v->parent) if (v == t) return true;
    return false;
}
static inline const lich_vfn* lich_itab_find(const void* o, int32_t id) {
    if (!o) return NULL;
    const lich_vt* v = LICH_VT(o);
    for (int32_t i = 0; i < v->nit; i++) if (v->it[i].id == id) return v->it[i].m;
    return NULL;
}
static inline lich_iface lich_as_iface(void* o, int32_t id) { lich_iface r = { o, lich_itab_find(o, id) }; return r; }
lich_iface lich_iface_cast(void* o, int32_t id, const char* iname, const char* f, int ln);
static inline const char* lich_class_name(const void* o) { return o ? LICH_VT(o)->name : "nil"; }

/* ---- pruebas (lich test) ----------------------------------------------- */
typedef void (*lich_test_fn)(void);
int lich_test_run(const char* name, lich_test_fn fn);
int lich_test_summary(int passed, int total);

#endif /* LICH_RT_H */
