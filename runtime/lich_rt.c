/* ==========================================================================
 *  lich_rt.c  —  Implementación del runtime de Lich
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>
#include <stdarg.h>
#include <setjmp.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <direct.h>
  #include <process.h>
  #define _exit _exit
#else
  #include <unistd.h>
  #include <sys/stat.h>
#endif
#include <dirent.h>

static int g_argc; static char** g_argv;
LICH_TLS lich_frame* volatile lich_top = NULL;
#ifndef __wasi__
#include <signal.h>
#endif
static int g_in_test = 0; static jmp_buf g_test_jmp; static int g_color = 1;

/* ------------------------------------------------------------------------ */
#define RT_C(code, text) (g_color ? "\x1b[" code "m" text "\x1b[0m" : text)
static const char* rt_base(const char* p) { const char* b = p; for (const char* s = p; *s; s++) if (*s == '/' || *s == '\\') b = s + 1; return b; }
void lich_print_trace(void) {
    if (!lich_top) return;
    fprintf(stderr, "    %s %s\n", RT_C("1", "="), RT_C("1", "traza (la llamada más reciente primero):"));
    int n = 0;
    for (lich_frame* f = lich_top; f && n < 24; f = f->prev, n++) {
        if (g_color) fprintf(stderr, "        \x1b[2m%2d\x1b[0m  %-26s \x1b[34m%s:%d\x1b[0m\n", n, f->fn, rt_base(f->file), f->line);
        else fprintf(stderr, "        %2d  %-26s %s:%d\n", n, f->fn, rt_base(f->file), f->line);
    }
    if (n == 24) fprintf(stderr, "        ...\n");
}
/* Error en tiempo de ejecución: mismo formato que los errores del compilador.
 *   error en tiempo de ejecución: índice 5 fuera de rango
 *      ┌─ juego.lich:12
 *      │
 *      = traza (la llamada más reciente primero):
 *            0  main.actualizar     juego.lich:12
 *      = ayuda: ...                                                       */
static void rt_panic_box(const char* file, int line, const char* msg) {
    char text[1100]; snprintf(text, sizeof text, "%s", msg);
    char* hint = strstr(text, "\n  pista: ");
    if (hint) { *hint = 0; hint += 10; }
    fprintf(stderr, "\n%s%s %s\n", RT_C("1;31", "error en tiempo de ejecución"), RT_C("1", ":"), text);
    if (file && line > 0) fprintf(stderr, "    %s%s:%d\n", RT_C("34", "┌─ "), rt_base(file), line);
    fprintf(stderr, "    %s\n", RT_C("34", "│"));
    if (!g_in_test && lich_top) lich_print_trace();
    if (hint) fprintf(stderr, "    %s %s %s\n", RT_C("1", "="), RT_C("1;36", "ayuda:"), hint);
    if (!lich_top && !g_in_test)
        fprintf(stderr, "    %s %s\n", RT_C("1", "="), RT_C("2", "nota: compila en modo desarrollo (lich run, sin --release) para ver la línea exacta y la traza"));
}
#ifndef __wasi__
static void fatal_signal(int sig) {
    const char* what = sig == SIGSEGV ? "acceso a memoria inválido\n  pista: ¿usaste un objeto o puntero nil, o ya liberado con free()?"
                     : sig == SIGFPE ? "operación aritmética inválida\n  pista: ¿una división entera entre cero?"
                     : sig == SIGILL ? "instrucción ilegal" : "señal fatal";
    fflush(stdout);
    const char* file = lich_top ? lich_top->file : NULL; int line = lich_top ? lich_top->line : 0;
    rt_panic_box(file, line, what);
    fflush(stderr);
    _exit(102);
}
#endif
#ifdef _WIN32
static LONG WINAPI win_fault(EXCEPTION_POINTERS* ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW) {
        rt_panic_box(lich_top ? lich_top->file : NULL, lich_top ? lich_top->line : 0,
                     "desbordamiento de pila (demasiadas llamadas anidadas)\n  pista: revisa que cada función recursiva tenga un caso base que detenga la recursión");
        fflush(stderr); TerminateProcess(GetCurrentProcess(), 103);
    }
    if (code == EXCEPTION_ACCESS_VIOLATION) fatal_signal(SIGSEGV);
    if (code == EXCEPTION_INT_DIVIDE_BY_ZERO) fatal_signal(SIGFPE);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

void lich_rt_init(int argc, char** argv) {
    g_argc = argc; g_argv = argv;
#ifdef _WIN32
    SetUnhandledExceptionFilter(win_fault);
    { ULONG guar = 32 * 1024; SetThreadStackGuarantee(&guar); }
#elif !defined(__wasi__)
    signal(SIGSEGV, fatal_signal);
#endif
#ifndef __wasi__
    signal(SIGFPE, fatal_signal);
    signal(SIGILL, fatal_signal);
#endif
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE); DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | 0x0004);
    else g_color = 0;
    h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | 0x0004);
#endif
    if (getenv("NO_COLOR")) g_color = 0;
    lich_rand_seed((uint64_t)time(NULL) ^ (uint64_t)(uintptr_t)&argc);
}
void lich_rt_exit(void) { fflush(stdout); }

_Noreturn void lich_panic(const char* file, int line, const char* fmt, ...) {
    fflush(stdout);
    char msg[1024]; va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
    rt_panic_box(file, line, msg);
    fputc('\n', stderr);
    if (g_in_test) longjmp(g_test_jmp, 1);
    exit(101);
}
void lich_assert(bool ok, const char* expr, const char* file, int line) {
    if (!ok) lich_panic(file, line, "falló la aserción: %s", expr);
}
/* Reservas de memoria del montón (no de la arena) desde que empezó el programa: los
 * juegos las miran por fotograma con game.allocations(). */
int64_t lich_alloc_count = 0;
#define COUNT_ALLOC() __atomic_fetch_add(&lich_alloc_count, 1, __ATOMIC_RELAXED)
int64_t lich_allocations(void) { return __atomic_load_n(&lich_alloc_count, __ATOMIC_RELAXED); }
void* lich_alloc(int64_t size) {
    COUNT_ALLOC();
    void* p = calloc(1, (size_t)(size > 0 ? size : 1));
    if (!p) lich_panic("runtime", 0, "sin memoria (%lld bytes)", (long long)size);
    return p;
}
void* lich_dup(const void* src, int64_t size) { void* p = lich_alloc(size); memcpy(p, src, (size_t)size); return p; }
void  lich_free(void* p) { free(p); }
static void* xrealloc(void* p, int64_t n) {
    COUNT_ALLOC();
    void* r = realloc(p, (size_t)n);
    if (!r) lich_panic("runtime", 0, "sin memoria (%lld bytes)", (long long)n);
    return r;
}

/* ---- arena temporal ------------------------------------------------------ */
typedef struct { char* mem; int64_t cap; } t_chunk;
static LICH_TLS t_chunk t_chunks[48]; static LICH_TLS int t_n = 0; LICH_TLS int lich_t_cur = 0; LICH_TLS int64_t lich_t_off = 0;
#define t_cur lich_t_cur
#define t_off lich_t_off

void* lich_temp_alloc(int64_t n) {
    n = (n + 15) & ~(int64_t)15;
    for (;;) {
        if (t_cur < t_n) {
            if (t_off + n <= t_chunks[t_cur].cap) { void* p = t_chunks[t_cur].mem + t_off; t_off += n; return p; }
            if (t_cur + 1 < t_n) { t_cur++; t_off = 0; continue; }
        }
        if (t_n == 48) lich_panic("runtime", 0, "arena temporal agotada");
        int64_t cap = ((int64_t)1 << 20) << (t_n < 8 ? t_n : 8);
        if (cap < n) cap = n;
        t_chunks[t_n].mem = (char*)xrealloc(NULL, cap); t_chunks[t_n].cap = cap;
        t_cur = t_n++; t_off = 0;
    }
}

int64_t lich_temp_used(void) {
    int64_t u = 0; for (int i = 0; i < t_cur && i < t_n; i++) u += t_chunks[i].cap; return u + t_off;
}

/* ---- str ----------------------------------------------------------------- */
static lich_str mk_temp(const char* p, int64_t n) {
    char* d = (char*)lich_temp_alloc(n + 1); if (n) memcpy(d, p, (size_t)n); d[n] = 0;
    return (lich_str){ d, n, 1 };
}
lich_str lich_str_own(lich_str s) {
    if (s.own == 0) return s;
    char* p = (char*)xrealloc(NULL, s.len + 1); if (s.len) memcpy(p, s.ptr, (size_t)s.len); p[s.len] = 0;
    return (lich_str){ p, s.len, 2 };
}
void lich_str_drop(lich_str* s) {
    if (s->own == 2) free((void*)s->ptr);
    s->ptr = ""; s->len = 0; s->own = 0;
}
void lich_str_assign(lich_str* d, lich_str v) { lich_str n = lich_str_own(v); lich_str_drop(d); *d = n; }
lich_str lich_str_ret(lich_str s) { return s.own == 2 ? mk_temp(s.ptr, s.len) : s; }
lich_str lich_str_take(lich_str s) { lich_str r = lich_str_ret(s); if (s.own == 2) free((void*)s.ptr); return r; }
lich_str lich_str_cat(lich_str a, lich_str b) {
    char* d = (char*)lich_temp_alloc(a.len + b.len + 1);
    if (a.len) memcpy(d, a.ptr, (size_t)a.len);
    if (b.len) memcpy(d + a.len, b.ptr, (size_t)b.len);
    d[a.len + b.len] = 0; return (lich_str){ d, a.len + b.len, 1 };
}
bool lich_str_eq(lich_str a, lich_str b) { return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0); }
int lich_str_cmp(lich_str a, lich_str b) {
    int64_t n = a.len < b.len ? a.len : b.len; int c = n ? memcmp(a.ptr, b.ptr, (size_t)n) : 0;
    if (c) return c; return a.len < b.len ? -1 : (a.len > b.len ? 1 : 0);
}
const char* lich_str_cstr(lich_str s) {
    if (!s.ptr) return "";
    if (s.ptr[s.len] == 0) return s.ptr;
    return mk_temp(s.ptr, s.len).ptr;
}
lich_str lich_str_from_cstr(const char* s) { if (!s) return LICH_S(""); return (lich_str){ s, (int64_t)strlen(s), 1 }; }
uint8_t lich_str_at(lich_str s, int64_t i, const char* f, int ln) { return (uint8_t)s.ptr[lich_chk(i, s.len, f, ln)]; }
lich_str lich_str_slice(lich_str s, int64_t a, int64_t b, const char* f, int ln) {
    if (a < 0) a += s.len; if (b < 0) b += s.len;
    if (a < 0 || b > s.len || a > b) lich_panic(f, ln, "rango %lld..%lld inválido para texto de longitud %lld", (long long)a, (long long)b, (long long)s.len);
    return (lich_str){ s.ptr + a, b - a, 1 };
}
/* mayúsculas/minúsculas: ASCII + letras latinas acentuadas (UTF-8 C3 xx) */
lich_str lich_str_upper(lich_str s) {
    lich_str r = mk_temp(s.ptr, s.len); unsigned char* p = (unsigned char*)r.ptr;
    for (int64_t i = 0; i < s.len; i++) {
        if (p[i] == 0xC3 && i + 1 < s.len && p[i+1] >= 0xA0 && p[i+1] <= 0xBE && p[i+1] != 0xB7) { p[i+1] -= 0x20; i++; }
        else if (p[i] < 0x80) p[i] = (unsigned char)toupper(p[i]);
    }
    return r;
}
lich_str lich_str_lower(lich_str s) {
    lich_str r = mk_temp(s.ptr, s.len); unsigned char* p = (unsigned char*)r.ptr;
    for (int64_t i = 0; i < s.len; i++) {
        if (p[i] == 0xC3 && i + 1 < s.len && p[i+1] >= 0x80 && p[i+1] <= 0x9E && p[i+1] != 0x97) { p[i+1] += 0x20; i++; }
        else if (p[i] < 0x80) p[i] = (unsigned char)tolower(p[i]);
    }
    return r;
}
lich_str lich_str_trim(lich_str s) {
    int64_t a = 0, b = s.len;
    while (a < b && isspace((unsigned char)s.ptr[a])) a++;
    while (b > a && isspace((unsigned char)s.ptr[b - 1])) b--;
    return (lich_str){ s.ptr + a, b - a, 1 };
}
int64_t lich_str_find(lich_str s, lich_str sub) {
    if (sub.len == 0) return 0;
    for (int64_t i = 0; i + sub.len <= s.len; i++) if (memcmp(s.ptr + i, sub.ptr, (size_t)sub.len) == 0) return i;
    return -1;
}
bool lich_str_contains(lich_str s, lich_str sub) { return lich_str_find(s, sub) >= 0; }
bool lich_str_starts_with(lich_str s, lich_str p) { return p.len <= s.len && memcmp(s.ptr, p.ptr, (size_t)p.len) == 0; }
bool lich_str_ends_with(lich_str s, lich_str p) { return p.len <= s.len && memcmp(s.ptr + s.len - p.len, p.ptr, (size_t)p.len) == 0; }
lich_str lich_str_replace(lich_str s, lich_str from, lich_str to) {
    if (from.len == 0) return s;
    lich_sb_begin();
    int64_t i = 0;
    while (i < s.len) {
        if (i + from.len <= s.len && memcmp(s.ptr + i, from.ptr, (size_t)from.len) == 0) { lich_sb_str(to); i += from.len; }
        else { lich_sb_lit(s.ptr + i, 1); i++; }
    }
    return lich_sb_end();
}
lich_str lich_str_repeat(lich_str s, int64_t n) {
    if (n <= 0) return LICH_S("");
    char* d = (char*)lich_temp_alloc(s.len * n + 1);
    for (int64_t i = 0; i < n; i++) memcpy(d + i * s.len, s.ptr, (size_t)s.len);
    d[s.len * n] = 0; return (lich_str){ d, s.len * n, 1 };
}
lich_list lich_str_split(lich_str s, lich_str sep) {
    lich_list out = {0}; int64_t start = 0;
    if (sep.len == 0) { for (int64_t i = 0; i < s.len; i++) { lich_str p = lich_str_own((lich_str){ s.ptr + i, 1, 1 }); lich_list_push(&out, &p, sizeof p); } return out; }
    for (int64_t i = 0; i + sep.len <= s.len; ) {
        if (memcmp(s.ptr + i, sep.ptr, (size_t)sep.len) == 0) {
            lich_str p = lich_str_own((lich_str){ s.ptr + start, i - start, 1 }); lich_list_push(&out, &p, sizeof p);
            i += sep.len; start = i;
        } else i++;
    }
    lich_str p = lich_str_own((lich_str){ s.ptr + start, s.len - start, 1 }); lich_list_push(&out, &p, sizeof p);
    return out;
}
lich_list lich_str_lines(lich_str s) {
    lich_list out = {0}; int64_t start = 0;
    for (int64_t i = 0; i <= s.len; i++) {
        if (i == s.len || s.ptr[i] == '\n') {
            int64_t e = i; if (e > start && s.ptr[e - 1] == '\r') e--;
            if (i == s.len && start == s.len) break;
            lich_str p = lich_str_own((lich_str){ s.ptr + start, e - start, 1 }); lich_list_push(&out, &p, sizeof p);
            start = i + 1;
        }
    }
    return out;
}
int64_t lich_str_to_int(lich_str s) { return strtoll(lich_str_cstr(lich_str_trim(s)), NULL, 0); }
double lich_str_to_float(lich_str s) { return strtod(lich_str_cstr(lich_str_trim(s)), NULL); }
bool lich_str_is_number(lich_str s) {
    s = lich_str_trim(s); if (s.len == 0) return false;
    const char* c = lich_str_cstr(s); char* end; strtod(c, &end); return *end == 0;
}
lich_str lich_str_from_byte(uint8_t c) { char b = (char)c; return mk_temp(&b, 1); }
lich_str lich_str_from_cp(int64_t cp) {
    char b[4]; int n;
    if (cp < 0x80) { b[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) { b[0] = (char)(0xE0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[2] = (char)(0x80 | (cp & 0x3F)); n = 3; }
    else { b[0] = (char)(0xF0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); b[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (char)(0x80 | (cp & 0x3F)); n = 4; }
    return mk_temp(b, n);
}
uint64_t lich_str_hash(lich_str s) {
    uint64_t h = 1469598103934665603ull;
    for (int64_t i = 0; i < s.len; i++) { h ^= (uint8_t)s.ptr[i]; h *= 1099511628211ull; }
    return h;
}

int64_t lich_str_count(lich_str s, lich_str sub) {
    if (sub.len == 0) return 0; int64_t n = 0;
    for (int64_t i = 0; i + sub.len <= s.len;) { if (memcmp(s.ptr + i, sub.ptr, (size_t)sub.len) == 0) { n++; i += sub.len; } else i++; }
    return n;
}
static int64_t u8len(unsigned char c) { return c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; }
lich_str lich_str_reverse(lich_str s) {
    char* d = (char*)lich_temp_alloc(s.len + 1); int64_t o = s.len;
    for (int64_t i = 0; i < s.len;) { int64_t n = u8len((unsigned char)s.ptr[i]); if (i + n > s.len) n = s.len - i;
        o -= n; memcpy(d + o, s.ptr + i, (size_t)n); i += n; }
    d[s.len] = 0; return (lich_str){ d, s.len, 1 };
}
int64_t lich_str_rfind(lich_str s, lich_str sub) {
    for (int64_t i = s.len - sub.len; i >= 0; i--) if (memcmp(s.ptr + i, sub.ptr, (size_t)sub.len) == 0) return i;
    return -1;
}
lich_str lich_str_trim_start(lich_str s) { int64_t a = 0; while (a < s.len && isspace((unsigned char)s.ptr[a])) a++; return (lich_str){ s.ptr + a, s.len - a, 1 }; }
lich_str lich_str_trim_end(lich_str s) { int64_t b = s.len; while (b > 0 && isspace((unsigned char)s.ptr[b - 1])) b--; return (lich_str){ s.ptr, b, 1 }; }
int64_t lich_str_char_count(lich_str s) { int64_t n = 0; for (int64_t i = 0; i < s.len; i++) if (((unsigned char)s.ptr[i] & 0xC0) != 0x80) n++; return n; }
lich_str lich_str_capitalize(lich_str s) { lich_str r = mk_temp(s.ptr, s.len); if (r.len) ((char*)r.ptr)[0] = (char)toupper((unsigned char)r.ptr[0]); return r; }
#define STR_ALL(name, test) bool name(lich_str s) { if (!s.len) return false; for (int64_t i = 0; i < s.len; i++) if (!test((unsigned char)s.ptr[i])) return false; return true; }
STR_ALL(lich_str_is_alpha, isalpha) STR_ALL(lich_str_is_digit, isdigit) STR_ALL(lich_str_is_space, isspace)
static int up_or_nonalpha(int c) { return !isalpha(c) || isupper(c); }
static int low_or_nonalpha(int c) { return !isalpha(c) || islower(c); }
STR_ALL(lich_str_is_upper, up_or_nonalpha) STR_ALL(lich_str_is_lower, low_or_nonalpha)
lich_str lich_str_remove_prefix(lich_str s, lich_str p) { return lich_str_starts_with(s, p) ? (lich_str){ s.ptr + p.len, s.len - p.len, 1 } : s; }
lich_str lich_str_remove_suffix(lich_str s, lich_str p) { return lich_str_ends_with(s, p) ? (lich_str){ s.ptr, s.len - p.len, 1 } : s; }
lich_list lich_str_words(lich_str s) {
    lich_list out = {0}; int64_t i = 0;
    while (i < s.len) {
        while (i < s.len && isspace((unsigned char)s.ptr[i])) i++;
        int64_t a = i; while (i < s.len && !isspace((unsigned char)s.ptr[i])) i++;
        if (i > a) { lich_str w = lich_str_own((lich_str){ s.ptr + a, i - a, 1 }); lich_list_push(&out, &w, sizeof w); }
    }
    return out;
}
lich_list lich_str_chars(lich_str s) {
    lich_list out = {0};
    for (int64_t i = 0; i < s.len;) { int64_t n = u8len((unsigned char)s.ptr[i]); if (i + n > s.len) n = s.len - i;
        lich_str ch = lich_str_own((lich_str){ s.ptr + i, n, 1 }); lich_list_push(&out, &ch, sizeof ch); i += n; }
    return out;
}
lich_str lich_str_pad(lich_str s, int64_t width, lich_str fill, int mode) {
    int64_t n = lich_str_char_count(s); if (n >= width || fill.len == 0) return s;
    int64_t pad = width - n, left = mode == 0 ? pad : (mode == 1 ? 0 : pad / 2), right = pad - left;
    lich_sb_begin();
    for (int64_t i = 0; i < left; i++) lich_sb_str(fill);
    lich_sb_str(s);
    for (int64_t i = 0; i < right; i++) lich_sb_str(fill);
    return lich_sb_end();
}

/* ---- constructor de textos ---------------------------------------------- */
typedef struct { char* buf; int64_t len, cap; int64_t marks[16]; int nmarks; } sbuf;
static LICH_TLS sbuf sb_stack[64]; static LICH_TLS int sb_top = -1;
void lich_sb_begin(void) {
    if (++sb_top >= 64) lich_panic("runtime", 0, "interpolación demasiado anidada");
    sb_stack[sb_top].len = 0; sb_stack[sb_top].nmarks = 0;
}
static void sb_put(const char* s, int64_t n) {
    sbuf* b = &sb_stack[sb_top];
    if (b->len + n + 1 > b->cap) { int64_t c = b->cap ? b->cap : 64; while (c < b->len + n + 1) c *= 2; b->buf = (char*)xrealloc(b->buf, c); b->cap = c; }
    if (n) memcpy(b->buf + b->len, s, (size_t)n); b->len += n;
}
lich_str lich_sb_end(void) { sbuf* b = &sb_stack[sb_top--]; return mk_temp(b->buf, b->len); }
void lich_sb_print(int nl, int err) {
    if (nl) sb_put("\n", 1);
    sbuf* b = &sb_stack[sb_top--];
    FILE* o = err ? stderr : stdout; fwrite(b->buf, 1, (size_t)b->len, o);
    if (err) fflush(o);
}
void lich_sb_lit(const char* s, int64_t n) { sb_put(s, n); }
void lich_sb_str(lich_str s) { sb_put(s.ptr, s.len); }
void lich_sb_quoted(lich_str s) {
    sb_put("\"", 1);
    int64_t start = 0;
    for (int64_t i = 0; i < s.len; i++) {
        char ch = s.ptr[i];
        if (ch == '"' || ch == '\\' || ch == '\n') {
            sb_put(s.ptr + start, i - start);
            sb_put(ch == '\n' ? "\\n" : ch == '"' ? "\\\"" : "\\\\", 2);
            start = i + 1;
        }
    }
    sb_put(s.ptr + start, s.len - start);
    sb_put("\"", 1);
}
void lich_sb_cstr(const char* s) { if (s) sb_put(s, (int64_t)strlen(s)); }
void lich_sb_i64(int64_t v) { char t[32]; int n = snprintf(t, sizeof t, "%lld", (long long)v); sb_put(t, n); }
void lich_sb_u64(uint64_t v) { char t[32]; int n = snprintf(t, sizeof t, "%llu", (unsigned long long)v); sb_put(t, n); }
static void put_float_fix(char* t, int n) {
    for (int i = 0; i < n; i++) if (t[i] == '.' || t[i] == 'e' || t[i] == 'n' || t[i] == 'i') { sb_put(t, n); return; }
    sb_put(t, n); sb_put(".0", 2);
}
void lich_sb_f64(double v) {
    char t[40]; int n = 0;
    for (int p = 15; p <= 17; p++) { n = snprintf(t, sizeof t, "%.*g", p, v); if (strtod(t, NULL) == v) break; }
    put_float_fix(t, n);
}
void lich_sb_f32(float v) {
    char t[40]; int n = 0;
    for (int p = 6; p <= 9; p++) { n = snprintf(t, sizeof t, "%.*g", p, (double)v); if (strtof(t, NULL) == v) break; }
    put_float_fix(t, n);
}
/* Decimales con precisión fija ("{x:.2}"). Un número enorme (1e300 con decimales) no cabe
 * en el búfer pequeño: entonces se reserva el tamaño justo (antes se leía de más). */
void lich_sb_fixed(double v, int prec) {
    char t[64]; int n = snprintf(t, sizeof t, "%.*f", prec, v);
    if (n < 0) return;
    if (n < (int)sizeof t) { sb_put(t, n); return; }
    char* big = (char*)malloc((size_t)n + 1);
    if (!big) return;
    snprintf(big, (size_t)n + 1, "%.*f", prec, v); sb_put(big, n); free(big);
}
void lich_sb_hex(uint64_t v, int up) { char t[32]; int n = snprintf(t, sizeof t, up ? "%llX" : "%llx", (unsigned long long)v); sb_put(t, n); }
void lich_sb_bin(uint64_t v) {
    char t[65]; int n = 0; if (!v) { sb_put("0", 1); return; }
    for (int i = 63; i >= 0; i--) { if (n || (v >> i) & 1) t[n++] = (char)('0' + ((v >> i) & 1)); }
    sb_put(t, n);
}
void lich_sb_bool(bool v) { if (v) sb_put("true", 4); else sb_put("false", 5); }
void lich_sb_ptr(const void* p) { if (!p) { sb_put("nil", 3); return; } char t[32]; int n = snprintf(t, sizeof t, "0x%llx", (unsigned long long)(uintptr_t)p); sb_put(t, n); }
void lich_sb_byte(uint8_t c) { char ch = (char)c; sb_put(&ch, 1); }

/* ---- JSON automático: to_json(x) / from_json(Tipo, texto) ------------------- */
void lich_sb_json_str(lich_str s) {
    sb_put("\"", 1);
    for (int64_t i = 0; i < s.len; i++) {
        unsigned char ch = (unsigned char)s.ptr[i];
        switch (ch) {
        case '"': sb_put("\\\"", 2); break;
        case '\\': sb_put("\\\\", 2); break;
        case '\n': sb_put("\\n", 2); break;
        case '\r': sb_put("\\r", 2); break;
        case '\t': sb_put("\\t", 2); break;
        default:
            if (ch < 0x20) { char t[8]; int n = snprintf(t, sizeof t, "\\u%04x", ch); sb_put(t, n); }
            else sb_put((const char*)&s.ptr[i], 1);
        }
    }
    sb_put("\"", 1);
}
void lich_sb_json_num(double v) {
    if (v != v || v > 1.7e308 || v < -1.7e308) { sb_put("null", 4); return; }
    char t[40]; int n;
    if (v == (double)(int64_t)v && v < 9e15 && v > -9e15) n = snprintf(t, sizeof t, "%lld", (long long)v);
    else n = snprintf(t, sizeof t, "%.17g", v);
    sb_put(t, n);
}

typedef struct { const char* s; int64_t i, n; const char* f; int ln; } jparse;
static void jfail(jparse* p, const char* what) {
    int64_t line = 1, col = 1;
    for (int64_t k = 0; k < p->i && k < p->n; k++) { if (p->s[k] == '\n') { line++; col = 1; } else col++; }
    lich_panic(p->f, p->ln, "JSON inválido (línea %lld, columna %lld): %s", (long long)line, (long long)col, what);
}
static void jws(jparse* p) { while (p->i < p->n && (p->s[p->i] == ' ' || p->s[p->i] == '\n' || p->s[p->i] == '\r' || p->s[p->i] == '\t')) p->i++; }
static lich_jv* jnew(int kind) { lich_jv* v = (lich_jv*)lich_alloc(sizeof(lich_jv)); v->kind = kind; return v; }
static lich_str jstring(jparse* p) {
    p->i++;   /* " */
    char* out = (char*)malloc((size_t)(p->n - p->i + 1)); int64_t o = 0;
    while (p->i < p->n && p->s[p->i] != '"') {
        char ch = p->s[p->i++];
        if (ch == '\\' && p->i < p->n) {
            char e = p->s[p->i++];
            switch (e) {
            case 'n': out[o++] = '\n'; break; case 't': out[o++] = '\t'; break; case 'r': out[o++] = '\r'; break;
            case 'b': out[o++] = '\b'; break; case 'f': out[o++] = '\f'; break;
            case 'u': {
                unsigned cp = 0;
                for (int k = 0; k < 4 && p->i < p->n; k++) { char h = p->s[p->i++]; cp = cp * 16 + (unsigned)(h >= 'a' ? h - 'a' + 10 : h >= 'A' ? h - 'A' + 10 : h - '0'); }
                if (cp < 0x80) out[o++] = (char)cp;
                else if (cp < 0x800) { out[o++] = (char)(0xC0 | (cp >> 6)); out[o++] = (char)(0x80 | (cp & 63)); }
                else { out[o++] = (char)(0xE0 | (cp >> 12)); out[o++] = (char)(0x80 | ((cp >> 6) & 63)); out[o++] = (char)(0x80 | (cp & 63)); }
                break; }
            default: out[o++] = e;
            }
        } else out[o++] = ch;
    }
    if (p->i >= p->n) jfail(p, "texto sin cerrar");
    p->i++;
    out[o] = 0;
    lich_str r = { out, o, 2 };
    return r;
}
static lich_jv* jvalue(jparse* p, int depth) {
    if (depth > 512) jfail(p, "anidamiento demasiado profundo");
    jws(p);
    if (p->i >= p->n) jfail(p, "se esperaba un valor");
    char ch = p->s[p->i];
    if (ch == '{' || ch == '[') {
        int obj = ch == '{';
        lich_jv* v = jnew(obj ? 5 : 4);
        int64_t cap = 0;
        p->i++; jws(p);
        if (p->i < p->n && p->s[p->i] == (obj ? '}' : ']')) { p->i++; return v; }
        for (;;) {
            jws(p);
            if (v->n == cap) {
                cap = cap ? cap * 2 : 8;
                v->items = (lich_jv**)realloc(v->items, (size_t)cap * sizeof(lich_jv*));
                if (obj) v->keys = (lich_str*)realloc(v->keys, (size_t)cap * sizeof(lich_str));
            }
            if (obj) {
                if (p->i >= p->n || p->s[p->i] != '"') jfail(p, "se esperaba el nombre de un campo entre comillas");
                v->keys[v->n] = jstring(p);
                jws(p);
                if (p->i >= p->n || p->s[p->i] != ':') jfail(p, "se esperaba ':' después del nombre del campo");
                p->i++;
            }
            v->items[v->n++] = jvalue(p, depth + 1);
            jws(p);
            if (p->i < p->n && p->s[p->i] == ',') { p->i++; continue; }
            if (p->i < p->n && p->s[p->i] == (obj ? '}' : ']')) { p->i++; return v; }
            jfail(p, obj ? "se esperaba ',' o '}'" : "se esperaba ',' o ']'");
        }
    }
    if (ch == '"') { lich_jv* v = jnew(3); v->s = jstring(p); return v; }
    if (!strncmp(p->s + p->i, "true", 4)) { p->i += 4; lich_jv* v = jnew(1); v->num = 1; return v; }
    if (!strncmp(p->s + p->i, "false", 5)) { p->i += 5; return jnew(1); }
    if (!strncmp(p->s + p->i, "null", 4)) { p->i += 4; return jnew(0); }
    if (ch == '-' || (ch >= '0' && ch <= '9')) {
        char* end; char tmp[64]; int64_t k = 0;
        while (p->i + k < p->n && k < 63 && strchr("+-0123456789.eE", p->s[p->i + k])) { tmp[k] = p->s[p->i + k]; k++; }
        tmp[k] = 0;
        lich_jv* v = jnew(2); v->num = strtod(tmp, &end);
        p->i += k;
        return v;
    }
    jfail(p, "carácter inesperado");
    return NULL;
}
lich_jv* lich_json_parse(lich_str text, const char* f, int ln) {
    jparse p = { text.ptr, 0, text.len, f, ln };
    lich_jv* v = jvalue(&p, 0);
    jws(&p);
    if (p.i < p.n) jfail(&p, "hay texto de más después del valor");
    return v;
}
lich_jv* lich_jv_get(const lich_jv* o, const char* key) {
    if (!o || o->kind != 5) return NULL;
    int64_t kl = (int64_t)strlen(key);
    for (int64_t i = 0; i < o->n; i++) if (o->keys[i].len == kl && !memcmp(o->keys[i].ptr, key, (size_t)kl)) return o->items[i];
    return NULL;
}
double lich_jv_num(const lich_jv* v) {
    if (!v) return 0;
    if (v->kind == 2 || v->kind == 1) return v->num;
    if (v->kind == 3) return strtod(v->s.ptr, NULL);
    return 0;
}
bool lich_jv_bool(const lich_jv* v) { return v && ((v->kind == 1 && v->num != 0) || (v->kind == 3 && v->s.len == 4 && !memcmp(v->s.ptr, "true", 4))); }
lich_str lich_jv_str(const lich_jv* v) {
    if (!v || v->kind == 0) { lich_str e = { "", 0, 0 }; return e; }
    if (v->kind == 3) return lich_str_own(v->s);
    lich_sb_begin();
    if (v->kind == 2) lich_sb_json_num(v->num); else if (v->kind == 1) lich_sb_bool(v->num != 0); else sb_put("[...]", 5);
    return lich_str_own(lich_sb_end());
}
void lich_jv_free(lich_jv* v) {
    if (!v) return;
    for (int64_t i = 0; i < v->n; i++) { lich_jv_free(v->items[i]); if (v->keys) free((void*)v->keys[i].ptr); }
    free(v->items); free(v->keys);
    if (v->kind == 3) free((void*)v->s.ptr);
    free(v);
}

/* ---- objetos (clases) ------------------------------------------------------ */
static LICH_TLS int g_obj_depth = 0;
void* lich_obj_new(int64_t size, const lich_vt* vt) { lich_obj* o = (lich_obj*)lich_alloc(size); o->lich_vt_ = vt; return o; }
void* lich_obj_dup(const void* src, int64_t size) { return lich_dup(src, size); }
void lich_obj_free(void* o) {
    if (!o) return;
    const lich_vt* vt = LICH_VT(o);
    for (const lich_vt* v = vt; v; v = v->parent) if (v->drop) { v->drop(o); break; }
    free(o);
}
void* lich_obj_cast(void* o, const lich_vt* t, const char* f, int ln) {
    if (!o) return NULL;
    if (!lich_is(o, t))
        lich_panic(f, ln, "no se puede convertir un objeto %s en %s (no es de esa clase)", LICH_VT(o)->name, t->name);
    return o;
}
lich_iface lich_iface_cast(void* o, int32_t id, const char* iname, const char* f, int ln) {
    lich_iface r = { o, NULL };
    if (!o) return r;
    r.m = lich_itab_find(o, id);
    if (!r.m) lich_panic(f, ln, "un objeto %s no implementa la interfaz %s", LICH_VT(o)->name, iname);
    return r;
}
void lich_sb_obj(const void* o) {
    if (!o) { sb_put("nil", 3); return; }
    const lich_vt* vt = LICH_VT(o);
    if (g_obj_depth > 3 || !vt->fmt) { sb_put(vt->name, (int64_t)strlen(vt->name)); sb_put("(...)", 5); return; }
    g_obj_depth++;
    vt->fmt(o);
    g_obj_depth--;
}
_Noreturn void lich_nil_call(const char* what, const char* f, int ln) {
    lich_panic(f, ln, "se usó '%s' sobre un objeto nil (vacío)\n  pista: crea el objeto antes de usarlo, o comprueba 'if obj != nil'", what);
}
void lich_sb_mark(void) { sbuf* b = &sb_stack[sb_top]; if (b->nmarks < 16) b->marks[b->nmarks++] = b->len; }
void lich_sb_pad(int64_t width, int align, char fill) {
    sbuf* b = &sb_stack[sb_top]; if (!b->nmarks) return;
    int64_t start = b->marks[--b->nmarks];
    /* ancho en caracteres UTF-8 */
    int64_t chars = 0; for (int64_t i = start; i < b->len; i++) if (((unsigned char)b->buf[i] & 0xC0) != 0x80) chars++;
    int64_t pad = width - chars; if (pad <= 0) return;
    if (align == '<') { for (int64_t i = 0; i < pad; i++) sb_put(&fill, 1); return; }
    int64_t seglen = b->len - start;
    for (int64_t i = 0; i < pad; i++) sb_put(&fill, 1);
    b = &sb_stack[sb_top];
    memmove(b->buf + start + pad, b->buf + start, (size_t)seglen);
    memset(b->buf + start, fill, (size_t)pad);
}

/* ---- listas ---------------------------------------------------------- */
void lich_list_grow(lich_list* l, int64_t es) {
    int64_t nc = l->cap ? l->cap * 2 : 8; l->data = xrealloc(l->data, nc * es); l->cap = nc; l->esize = es;
}
void* lich_list_pop(lich_list* l, const char* f, int ln) {
    if (l->len <= 0) lich_panic(f, ln, "pop() sobre una lista vacía");
    l->len--; return (char*)l->data + l->len * l->esize;
}
void lich_list_insert(lich_list* l, int64_t i, const void* v, int64_t es, const char* f, int ln) {
    if (i < 0 || i > l->len) lich_panic(f, ln, "insert(): índice %lld fuera de rango", (long long)i);
    char tmp[512]; void* t = es <= 512 ? (void*)tmp : lich_alloc(es); memcpy(t, v, (size_t)es);
    lich_list_push(l, t, es);
    memmove((char*)l->data + (i + 1) * es, (char*)l->data + i * es, (size_t)((l->len - 1 - i) * es));
    memcpy((char*)l->data + i * es, t, (size_t)es);
    if (t != tmp) free(t);
}
static LICH_TLS char* rm_scratch; static LICH_TLS int64_t rm_cap;
void* lich_list_remove(lich_list* l, int64_t i, const char* f, int ln) {
    lich_chk(i, l->len, f, ln);
    int64_t es = l->esize;
    if (rm_cap < es) { rm_scratch = (char*)xrealloc(rm_scratch, es); rm_cap = es; }
    memcpy(rm_scratch, (char*)l->data + i * es, (size_t)es);
    memmove((char*)l->data + i * es, (char*)l->data + (i + 1) * es, (size_t)((l->len - i - 1) * es));
    l->len--; return rm_scratch;
}
void lich_list_clear(lich_list* l) { l->len = 0; }
void lich_list_free(lich_list* l) { free(l->data); l->data = NULL; l->len = l->cap = 0; }
void lich_list_free_strs(lich_list* l) {
    for (int64_t i = 0; i < l->len; i++) lich_str_drop(&((lich_str*)l->data)[i]);
    lich_list_free(l);
}
void lich_list_reserve(lich_list* l, int64_t n, int64_t es) {
    if (l->cap >= n) return; l->data = xrealloc(l->data, n * es); l->cap = n; l->esize = es;
}
lich_list lich_list_lit(const void* items, int64_t n, int64_t es) {
    lich_list l = {0}; l.esize = es; if (!n) return l;
    l.data = xrealloc(NULL, n * es); memcpy(l.data, items, (size_t)(n * es)); l.len = l.cap = n; return l;
}
lich_list lich_list_clone(const lich_list* l, int64_t es) { return lich_list_lit(l->data, l->len, es); }
lich_list lich_list_slice(const lich_list* l, int64_t a, int64_t b, int64_t es, const char* f, int ln) {
    if (a < 0) a += l->len; if (b < 0) b += l->len;
    if (a < 0 || b > l->len || a > b) lich_panic(f, ln, "rango %lld..%lld inválido (len %lld)", (long long)a, (long long)b, (long long)l->len);
    return lich_list_lit((char*)l->data + a * es, b - a, es);
}
int64_t lich_list_find_mem(const lich_list* l, const void* v, int64_t es) {
    for (int64_t i = 0; i < l->len; i++) if (memcmp((char*)l->data + i * es, v, (size_t)es) == 0) return i;
    return -1;
}
int64_t lich_list_find_str(const lich_list* l, lich_str v) {
    for (int64_t i = 0; i < l->len; i++) if (lich_str_eq(((lich_str*)l->data)[i], v)) return i;
    return -1;
}
void lich_list_reverse(lich_list* l, int64_t es) {
    char tmp[512]; void* t = es <= 512 ? (void*)tmp : lich_alloc(es);
    for (int64_t i = 0, j = l->len - 1; i < j; i++, j--) {
        char* a = (char*)l->data + i * es; char* b = (char*)l->data + j * es;
        memcpy(t, a, (size_t)es); memcpy(a, b, (size_t)es); memcpy(b, t, (size_t)es);
    }
    if (t != tmp) free(t);
}
#define CMPFN(name, T) static int name(const void* a, const void* b) { T x = *(const T*)a, y = *(const T*)b; return (x > y) - (x < y); }
CMPFN(c_i64, int64_t) CMPFN(c_u64, uint64_t) CMPFN(c_f64, double) CMPFN(c_i32, int32_t) CMPFN(c_f32, float)
CMPFN(c_u8, uint8_t) CMPFN(c_i8, int8_t) CMPFN(c_i16, int16_t) CMPFN(c_u16, uint16_t) CMPFN(c_u32, uint32_t)
static int c_str(const void* a, const void* b) { return lich_str_cmp(*(const lich_str*)a, *(const lich_str*)b); }
void lich_list_sort(lich_list* l, int kind) {
    if (l->len < 2) return;
    int (*fn)(const void*, const void*) = 0;
    switch (kind) { case 1: fn = c_i64; break; case 2: fn = c_u64; break; case 3: fn = c_f64; break; case 4: fn = c_str; break;
        case 5: fn = c_i32; break; case 6: fn = c_f32; break; case 7: fn = c_u8; break; case 8: fn = c_i8; break;
        case 9: fn = c_i16; break; case 10: fn = c_u16; break; case 11: fn = c_u32; break; }
    if (fn) qsort(l->data, (size_t)l->len, (size_t)l->esize, fn);
}
lich_str lich_list_join(const lich_list* l, lich_str sep) {
    lich_sb_begin();
    for (int64_t i = 0; i < l->len; i++) { if (i) lich_sb_str(sep); lich_sb_str(((lich_str*)l->data)[i]); }
    return lich_sb_end();
}

/* ---- mapas (direccionamiento abierto) ------------------------------------ */
static uint64_t hash_i(int64_t k) { uint64_t x = (uint64_t)k + 0x9e3779b97f4a7c15ull; x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull; x = (x ^ (x >> 27)) * 0x94d049bb133111ebull; return x ^ (x >> 31); }
static int64_t ksize(int64_t kind) { return kind == 1 ? (int64_t)sizeof(lich_str) : (int64_t)sizeof(int64_t); }
static int key_eq(const lich_map* m, int64_t i, lich_str ks, int64_t ki) {
    if (m->kind == 1) return lich_str_eq(((lich_str*)m->keys)[i], ks);
    return ((int64_t*)m->keys)[i] == ki;
}
static int64_t map_lookup(const lich_map* m, lich_str ks, int64_t ki) {
    if (!m->cap) return -1;
    uint64_t h = m->kind == 1 ? lich_str_hash(ks) : hash_i(ki);
    int64_t mask = m->cap - 1, i = (int64_t)(h & (uint64_t)mask);
    for (int64_t n = 0; n < m->cap; n++, i = (i + 1) & mask) {
        if (m->state[i] == 0) return -1;
        if (m->state[i] == 1 && key_eq(m, i, ks, ki)) return i;
    }
    return -1;
}
static void map_grow(lich_map* m);
static int64_t map_insert(lich_map* m, int kind, lich_str ks, int64_t ki, int64_t vs, int* existed) {
    if (!m->kind) m->kind = kind;
    m->vsize = vs;
    int64_t f = map_lookup(m, ks, ki);
    if (f >= 0) { *existed = 1; return f; }
    *existed = 0;
    if ((m->len + 1) * 4 >= m->cap * 3) map_grow(m);
    uint64_t h = m->kind == 1 ? lich_str_hash(ks) : hash_i(ki);
    int64_t mask = m->cap - 1, i = (int64_t)(h & (uint64_t)mask);
    while (m->state[i] == 1) i = (i + 1) & mask;
    m->state[i] = 1;
    if (m->kind == 1) ((lich_str*)m->keys)[i] = lich_str_own(ks); else ((int64_t*)m->keys)[i] = ki;
    memset((char*)m->vals + i * vs, 0, (size_t)vs);
    m->len++; return i;
}
static void map_grow(lich_map* m) {
    lich_map old = *m; int64_t nc = m->cap ? m->cap * 2 : 16;
    int64_t ks = ksize(m->kind);
    m->state = (uint8_t*)lich_alloc(nc); m->keys = lich_alloc(nc * ks); m->vals = lich_alloc(nc * (m->vsize ? m->vsize : 1));
    m->cap = nc; m->len = 0;
    for (int64_t i = 0; i < old.cap; i++) if (old.state[i] == 1) {
        uint64_t h = m->kind == 1 ? lich_str_hash(((lich_str*)old.keys)[i]) : hash_i(((int64_t*)old.keys)[i]);
        int64_t j = (int64_t)(h & (uint64_t)(nc - 1));
        while (m->state[j] == 1) j = (j + 1) & (nc - 1);
        m->state[j] = 1;
        memcpy((char*)m->keys + j * ks, (char*)old.keys + i * ks, (size_t)ks);
        memcpy((char*)m->vals + j * m->vsize, (char*)old.vals + i * m->vsize, (size_t)m->vsize);
        m->len++;
    }
    free(old.state); free(old.keys); free(old.vals);
}
void* lich_map_slot_s(lich_map* m, lich_str k, int64_t vs) { int e; int64_t i = map_insert(m, 1, k, 0, vs, &e); return (char*)m->vals + i * vs; }
void* lich_map_slot_i(lich_map* m, int64_t k, int64_t vs) { int e; int64_t i = map_insert(m, 2, LICH_S(""), k, vs, &e); return (char*)m->vals + i * vs; }
void* lich_map_set_s(lich_map* m, lich_str k, const void* v, int64_t vs) { void* p = lich_map_slot_s(m, k, vs); memcpy(p, v, (size_t)vs); return p; }
void* lich_map_set_i(lich_map* m, int64_t k, const void* v, int64_t vs) { void* p = lich_map_slot_i(m, k, vs); memcpy(p, v, (size_t)vs); return p; }
void* lich_map_find_s(const lich_map* m, lich_str k) { int64_t i = map_lookup(m, k, 0); return i < 0 ? NULL : (char*)m->vals + i * m->vsize; }
void* lich_map_find_i(const lich_map* m, int64_t k) { int64_t i = map_lookup(m, LICH_S(""), k); return i < 0 ? NULL : (char*)m->vals + i * m->vsize; }
void* lich_map_get_s(const lich_map* m, lich_str k, const char* f, int ln) {
    void* p = lich_map_find_s(m, k); if (!p) lich_panic(f, ln, "clave no encontrada en el mapa: \"%.*s\"", (int)k.len, k.ptr); return p;
}
void* lich_map_get_i(const lich_map* m, int64_t k, const char* f, int ln) {
    void* p = lich_map_find_i(m, k); if (!p) lich_panic(f, ln, "clave no encontrada en el mapa: %lld", (long long)k); return p;
}
static bool map_remove(lich_map* m, lich_str ks, int64_t ki) {
    int64_t i = map_lookup(m, ks, ki); if (i < 0) return false;
    m->state[i] = 2; if (m->kind == 1) lich_str_drop(&((lich_str*)m->keys)[i]);
    m->len--; return true;
}
bool lich_map_remove_s(lich_map* m, lich_str k) { return map_remove(m, k, 0); }
bool lich_map_remove_i(lich_map* m, int64_t k) { return map_remove(m, LICH_S(""), k); }
void lich_map_clear(lich_map* m) {
    for (int64_t i = 0; i < m->cap; i++) { if (m->state[i] == 1 && m->kind == 1) lich_str_drop(&((lich_str*)m->keys)[i]); m->state[i] = 0; }
    m->len = 0;
}
void lich_map_clear_sv(lich_map* m) {
    for (int64_t i = 0; i < m->cap; i++) if (m->state[i] == 1) lich_str_drop((lich_str*)((char*)m->vals + i * m->vsize));
    lich_map_clear(m);
}
void lich_map_free_sv(lich_map* m) { lich_map_clear_sv(m); lich_map_free(m); }
void lich_map_free(lich_map* m) { lich_map_clear(m); free(m->state); free(m->keys); free(m->vals); memset(m, 0, sizeof *m); }
int64_t lich_map_next(const lich_map* m, int64_t i) { for (; i < m->cap; i++) if (m->state[i] == 1) return i; return -1; }
lich_str* lich_map_key_s(const lich_map* m, int64_t i) { return &((lich_str*)m->keys)[i]; }
int64_t* lich_map_key_i(const lich_map* m, int64_t i) { return &((int64_t*)m->keys)[i]; }
void* lich_map_val(const lich_map* m, int64_t i) { return (char*)m->vals + i * m->vsize; }
lich_map lich_map_lit_s(const lich_str* keys, const void* vals, int64_t n, int64_t vs) {
    lich_map m = {0}; for (int64_t i = 0; i < n; i++) lich_map_set_s(&m, keys[i], (const char*)vals + i * vs, vs); return m;
}
lich_map lich_map_lit_i(const int64_t* keys, const void* vals, int64_t n, int64_t vs) {
    lich_map m = {0}; for (int64_t i = 0; i < n; i++) lich_map_set_i(&m, keys[i], (const char*)vals + i * vs, vs); return m;
}
lich_list lich_map_keys(const lich_map* m) {
    lich_list out = {0};
    for (int64_t i = 0; i < m->cap; i++) if (m->state[i] == 1) {
        if (m->kind == 1) { lich_str k = lich_str_own(((lich_str*)m->keys)[i]); if (k.own == 0) k = lich_str_own((lich_str){k.ptr, k.len, 1}); lich_list_push(&out, &k, sizeof k); }
        else lich_list_push(&out, &((int64_t*)m->keys)[i], sizeof(int64_t));
    }
    return out;
}
lich_list lich_map_values(const lich_map* m) {
    lich_list out = {0};
    for (int64_t i = 0; i < m->cap; i++) if (m->state[i] == 1) lich_list_push(&out, (char*)m->vals + i * m->vsize, m->vsize);
    return out;
}

/* ---- numérico ------------------------------------------------------------- */
int64_t lich_ipow(int64_t b, int64_t e) { int64_t r = 1; if (e < 0) return 0; while (e) { if (e & 1) r *= b; b *= b; e >>= 1; } return r; }

/* ---- tiempo / azar ------------------------------------------------------- */
double lich_time_now(void) {
#ifdef _WIN32
    static LARGE_INTEGER f; LARGE_INTEGER c; if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c); return (double)c.QuadPart / (double)f.QuadPart;
#else
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9;
#endif
}
double (*lich_clock_hook)(void) = NULL;
int64_t lich_time_unix(void) { return (int64_t)time(NULL); }
void lich_time_sleep(int64_t ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    usleep((useconds_t)ms * 1000);
#endif
}
static LICH_TLS uint64_t rs[4]; static LICH_TLS int rs_init;
static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
void lich_rand_seed(uint64_t s) { rs_init = 1; for (int i = 0; i < 4; i++) { s += 0x9e3779b97f4a7c15ull; uint64_t z = s; z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; z = (z ^ (z >> 27)) * 0x94d049bb133111ebull; rs[i] = z ^ (z >> 31); } }
uint64_t lich_rand_u64(void) {
    if (!rs_init) lich_rand_seed((uint64_t)time(NULL) ^ ((uint64_t)(uintptr_t)&rs_init * 2654435761u));
    uint64_t r = rotl(rs[1] * 5, 7) * 9, t = rs[1] << 17;
    rs[2] ^= rs[0]; rs[3] ^= rs[1]; rs[1] ^= rs[2]; rs[0] ^= rs[3]; rs[2] ^= t; rs[3] = rotl(rs[3], 45);
    return r;
}
double lich_rand_f64(void) { return (double)(lich_rand_u64() >> 11) * (1.0 / 9007199254740992.0); }
int64_t lich_rand_range(int64_t a, int64_t b) { if (b <= a) return a; return a + (int64_t)(lich_rand_u64() % (uint64_t)(b - a)); }

/* ---- archivos ----------------------------------------------------------- */
lich_str lich_fs_read(lich_str path) {
    FILE* f = fopen(lich_str_cstr(path), "rb"); if (!f) return LICH_S("");
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char* d = (char*)lich_temp_alloc(n + 1); size_t r = fread(d, 1, (size_t)n, f); d[r] = 0; fclose(f);
    return (lich_str){ d, (int64_t)r, 1 };
}
static bool write_mode(lich_str path, lich_str data, const char* mode) {
    FILE* f = fopen(lich_str_cstr(path), mode); if (!f) return false;
    size_t w = fwrite(data.ptr, 1, (size_t)data.len, f); fclose(f); return (int64_t)w == data.len;
}
bool lich_fs_write(lich_str p, lich_str d) { return write_mode(p, d, "wb"); }
bool lich_fs_append(lich_str p, lich_str d) { return write_mode(p, d, "ab"); }
bool lich_fs_exists(lich_str p) { FILE* f = fopen(lich_str_cstr(p), "rb"); if (f) { fclose(f); return true; } DIR* d = opendir(lich_str_cstr(p)); if (d) { closedir(d); return true; } return false; }
bool lich_fs_remove(lich_str p) { return remove(lich_str_cstr(p)) == 0; }
bool lich_fs_mkdir(lich_str p) {
#ifdef _WIN32
    return _mkdir(lich_str_cstr(p)) == 0 || errno == EEXIST;
#else
    return mkdir(lich_str_cstr(p), 0755) == 0 || errno == EEXIST;
#endif
}
lich_list lich_fs_list(lich_str path) {
    lich_list out = {0}; DIR* d = opendir(lich_str_cstr(path)); if (!d) return out;
    struct dirent* e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        lich_str s = lich_str_own(lich_str_from_cstr(e->d_name)); lich_list_push(&out, &s, sizeof s);
    }
    closedir(d); return out;
}

/* ---- sistema operativo / consola --------------------------------------- */
lich_list lich_os_args(void) {
    lich_list out = {0};
    for (int i = 0; i < g_argc; i++) { lich_str s = lich_str_own(lich_str_from_cstr(g_argv[i])); lich_list_push(&out, &s, sizeof s); }
    return out;
}
lich_str lich_os_env(lich_str name) { return lich_str_from_cstr(getenv(lich_str_cstr(name))); }
_Noreturn void lich_os_exit(int64_t code) { fflush(stdout); exit((int)code); }
int64_t lich_os_run(lich_str cmd) {
    fflush(stdout);
#ifdef _WIN32
    lich_sb_begin(); lich_sb_lit("\"", 1); lich_sb_str(cmd); lich_sb_lit("\"", 1);   /* ver lich_proc_output */
    return system(lich_str_cstr(lich_sb_end()));
#else
    return system(lich_str_cstr(cmd));
#endif
}
lich_str lich_os_platform(void) {
#if defined(_WIN32)
    return LICH_S("windows");
#elif defined(__APPLE__)
    return LICH_S("macos");
#elif defined(__ANDROID__)
    return LICH_S("android");
#elif defined(__linux__)
    return LICH_S("linux");
#elif defined(__EMSCRIPTEN__)
    return LICH_S("web");
#else
    return LICH_S("desconocida");
#endif
}
lich_str lich_io_read_line(void) {
    fflush(stdout);
    lich_sb_begin(); int c; int any = 0;
    while ((c = fgetc(stdin)) != EOF) { any = 1; if (c == '\n') break; char ch = (char)c; lich_sb_lit(&ch, 1); }
    lich_str s = lich_sb_end(); (void)any;
    if (s.len && s.ptr[s.len - 1] == '\r') s.len--;
    return s;
}
void lich_io_flush(void) { fflush(stdout); }
lich_str lich_io_read_all(void) {
    lich_sb_begin(); char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, stdin)) > 0) lich_sb_lit(buf, (int64_t)n);
    return lich_sb_end();
}

/* ---- pruebas -------------------------------------------------------------- */
static int g_test_skipped = 0;
int lich_test_run(const char* name, lich_test_fn fn) {
    const char* filter = getenv("LICH_TEST_FILTER");      /* lich test --filter texto */
    if (filter && *filter && !strstr(name, filter)) { g_test_skipped++; return 0; }
    g_in_test = 1; volatile int ok = 1;
    int64_t mark = lich_temp_mark(); int top = sb_top; lich_frame* ftop = lich_top;
    if (setjmp(g_test_jmp) == 0) fn(); else { ok = 0; sb_top = top; lich_top = ftop; }
    lich_temp_restore(mark); g_in_test = 0;
    if (g_color) printf(ok ? "  \x1b[32m✓\x1b[0m %s\n" : "  \x1b[31m✗\x1b[0m %s\n", name);
    else printf(ok ? "  [ok]    %s\n" : "  [FALLO] %s\n", name);
    fflush(stdout);
    return ok;
}
int lich_test_summary(int passed, int total) {
    total -= g_test_skipped;
    if (total == 0 && g_test_skipped > 0) { printf("\n  ninguna prueba coincide con el filtro\n"); return 1; }
    if (g_color) printf("\n  %s%d/%d pruebas pasaron\x1b[0m\n", passed == total ? "\x1b[1;32m" : "\x1b[1;31m", passed, total);
    else printf("\n  %d/%d pruebas pasaron\n", passed, total);
    return passed == total ? 0 : 1;
}

/* ---- funciones únicas -------------------------------------------------- */
bool lich_str_has_byte(lich_str s, int64_t c) { return s.len > 0 && memchr(s.ptr, (int)c, (size_t)s.len) != NULL; }

/* tweak: constantes que se pueden cambiar EDITANDO EL CÓDIGO mientras el programa corre (modo debug) */
#include <sys/stat.h>
typedef struct { double value; double last_check; long long mtime; int ready; } tweak_slot;
static tweak_slot tweaks[256];
double lich_tweak(int id, const char* file, int line, double def) {
#ifndef LICH_TRACE
    (void)id; (void)file; (void)line; return def;
#else
    if (id < 0 || id >= 256) return def;
    tweak_slot* t = &tweaks[id];
    if (!t->ready) { t->value = def; t->ready = 1; }
    double now = lich_time_now();
    if (now - t->last_check < 0.25) return t->value;
    t->last_check = now;
    struct stat st; if (stat(file, &st) != 0) return t->value;
    if ((long long)st.st_mtime == t->mtime) return t->value;
    t->mtime = (long long)st.st_mtime;
    FILE* f = fopen(file, "rb"); if (!f) return t->value;
    char buf[1024]; int ln = 0; double v = t->value; int found = 0;
    while (fgets(buf, sizeof buf, f)) {
        if (++ln != line) continue;
        char* eq = strchr(buf, '='); if (!eq) break;
        char num[128]; int k = 0;
        for (char* q = eq + 1; *q && k < 127; q++) { if (*q == '_') continue; if (*q == '#' || *q == '\n') break; num[k++] = *q; }
        num[k] = 0; char* end; double parsed = strtod(num, &end);
        if (end != num) { v = parsed; found = 1; }
        break;
    }
    fclose(f);
    if (found && v != t->value) {
        if (t->last_check > 0.3 && t->ready == 2) fprintf(stderr, g_color ? "\x1b[35m[tweak]\x1b[0m línea %d = %g\n" : "[tweak] línea %d = %g\n", line, v);
        t->value = v;
    }
    t->ready = 2;
    return t->value;
#endif
}

/* bench: mide una función por lotes (precisión de nanosegundos) durante ~0.5 s */
void lich_bench_run(const char* name, lich_bench_fn fn) {
    int64_t mark = lich_temp_mark();
    for (int i = 0; i < 3; i++) { fn(); lich_temp_restore(mark); }
    long long batch = 1;
    for (;;) {   /* calibrar: un lote debe durar al menos 2 ms */
        double a = lich_time_now();
        for (long long i = 0; i < batch; i++) { fn(); lich_temp_restore(mark); }
        if (lich_time_now() - a >= 0.002 || batch >= (1LL << 40)) break;
        batch *= 2;
    }
    long long iters = 0; double t0 = lich_time_now(), t = t0, best = 1e30;
    while (t - t0 < 0.5) {
        double a = lich_time_now();
        for (long long i = 0; i < batch; i++) { fn(); lich_temp_restore(mark); }
        t = lich_time_now();
        double per = (t - a) / (double)batch; if (per < best) best = per;
        iters += batch;
    }
    double avg = (t - t0) / (double)iters;
    const char* unit = "s"; double k = 1;
    if (avg < 1e-6) { unit = "ns"; k = 1e9; } else if (avg < 1e-3) { unit = "µs"; k = 1e6; } else if (avg < 1) { unit = "ms"; k = 1e3; }
    if (g_color) printf("  \x1b[1m%-32s\x1b[0m \x1b[36m%10.3f %s\x1b[0m/iter   \x1b[2mmejor %.3f %s · %lld iteraciones\x1b[0m\n", name, avg * k, unit, best * k, unit, iters);
    else printf("  %-32s %10.3f %s/iter   mejor %.3f %s · %lld iteraciones\n", name, avg * k, unit, best * k, unit, iters);
    fflush(stdout);
}

void lich_sb_dbg_tag(void) { if (g_color) lich_sb_lit("\x1b[36m[dbg]\x1b[0m ", 15); else lich_sb_lit("[dbg] ", 6); }
lich_list lich_map_values_strs(const lich_map* m) {
    lich_list out = {0};
    for (int64_t i = 0; i < m->cap; i++) if (m->state[i] == 1) {
        lich_str s = *(lich_str*)((char*)m->vals + i * m->vsize);
        lich_str c = lich_str_own((lich_str){ s.ptr, s.len, 1 }); lich_list_push(&out, &c, sizeof c);
    }
    return out;
}
lich_list lich_map_keys_as(const lich_map* m, int64_t ks) {
    lich_list out = {0};
    for (int64_t i = 0; i < m->cap; i++) if (m->state[i] == 1) {
        int64_t k = ((int64_t*)m->keys)[i]; char buf[8]; memcpy(buf, &k, 8);   /* little endian: los bytes bajos van primero */
        lich_list_push(&out, buf, ks);
    }
    return out;
}
lich_list lich_list_clone_strs(const lich_list* l) {
    lich_list out = {0}; lich_list_reserve(&out, l->len, sizeof(lich_str));
    for (int64_t i = 0; i < l->len; i++) {
        lich_str s = ((lich_str*)l->data)[i]; lich_str c = lich_str_own((lich_str){ s.ptr, s.len, 1 });
        lich_list_push(&out, &c, sizeof c);
    }
    return out;
}