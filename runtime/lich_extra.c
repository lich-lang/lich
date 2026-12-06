/* ==========================================================================
 *  lich_extra.c — soporte nativo para módulos de la librería estándar:
 *  hash, encoding, datetime, process, term, thread, path y fs extendido.
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>
#include <time.h>
#include <ctype.h>
#include <sys/stat.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <conio.h>
  #include <direct.h>
  #include <io.h>
  #define popen _popen
  #define pclose _pclose
#elif defined(__wasi__)
  #include <unistd.h>
  #include <limits.h>
  #define LICH_NO_PROCESS 1
  #define LICH_NO_THREADS 1
  #define LICH_NO_TERM 1
#else
  #include <unistd.h>
  #include <pthread.h>
  #include <termios.h>
  #include <sys/ioctl.h>
  #include <sys/select.h>
  #include <sys/wait.h>
  #include <limits.h>
#endif

static lich_str tmp_str(const char* p, int64_t n) {
    char* d = (char*)lich_temp_alloc(n + 1); if (n) memcpy(d, p, (size_t)n); d[n] = 0; return (lich_str){ d, n, 1 };
}

/* ---------------------------------------------------------------- hash */
uint32_t lich_hash_crc32(lich_str s) {
    static uint32_t table[256]; static int init = 0;
    if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; } init = 1; }
    uint32_t c = 0xFFFFFFFFu;
    for (int64_t i = 0; i < s.len; i++) c = table[(c ^ (uint8_t)s.ptr[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
uint64_t lich_hash_fnv(lich_str s) { return lich_str_hash(s); }

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
    0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
    0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
    0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(uint32_t h[8], const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i*4] << 24 | (uint32_t)p[i*4+1] << 16 | (uint32_t)p[i*4+2] << 8 | p[i*4+3];
    for (int i = 16; i < 64; i++) { uint32_t s0 = ROR(w[i-15],7) ^ ROR(w[i-15],18) ^ (w[i-15] >> 3), s1 = ROR(w[i-2],17) ^ ROR(w[i-2],19) ^ (w[i-2] >> 10); w[i] = w[i-16] + s0 + w[i-7] + s1; }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROR(e,6) ^ ROR(e,11) ^ ROR(e,25), ch = (e & f) ^ (~e & g), t1 = hh + S1 + ch + K256[i] + w[i];
        uint32_t S0 = ROR(a,2) ^ ROR(a,13) ^ ROR(a,22), mj = (a & b) ^ (a & c) ^ (b & c), t2 = S0 + mj;
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
}
lich_str lich_hash_sha256(lich_str s) {
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    int64_t i = 0; uint8_t blk[64];
    for (; i + 64 <= s.len; i += 64) sha_block(h, (const uint8_t*)s.ptr + i);
    int64_t rem = s.len - i; memset(blk, 0, 64); memcpy(blk, s.ptr + i, (size_t)rem); blk[rem] = 0x80;
    if (rem >= 56) { sha_block(h, blk); memset(blk, 0, 64); }
    uint64_t bits = (uint64_t)s.len * 8; for (int k = 0; k < 8; k++) blk[63 - k] = (uint8_t)(bits >> (8 * k));
    sha_block(h, blk);
    char out[65]; for (int k = 0; k < 8; k++) snprintf(out + k * 8, 9, "%08x", h[k]);
    return tmp_str(out, 64);
}

/* ---------------------------------------------------------------- encoding */
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
lich_str lich_enc_base64(lich_str s) {
    int64_t n = (s.len + 2) / 3 * 4; char* d = (char*)lich_temp_alloc(n + 1); int64_t o = 0;
    for (int64_t i = 0; i < s.len; i += 3) {
        uint32_t v = (uint8_t)s.ptr[i] << 16 | (i + 1 < s.len ? (uint8_t)s.ptr[i+1] << 8 : 0) | (i + 2 < s.len ? (uint8_t)s.ptr[i+2] : 0);
        d[o++] = B64[v >> 18 & 63]; d[o++] = B64[v >> 12 & 63];
        d[o++] = i + 1 < s.len ? B64[v >> 6 & 63] : '='; d[o++] = i + 2 < s.len ? B64[v & 63] : '=';
    }
    d[o] = 0; return (lich_str){ d, o, 1 };
}
lich_str lich_enc_unbase64(lich_str s) {
    char* d = (char*)lich_temp_alloc(s.len + 1); int64_t o = 0; uint32_t acc = 0; int bits = 0;
    for (int64_t i = 0; i < s.len; i++) {
        char c = s.ptr[i]; const char* p = strchr(B64, c);
        if (c == '=' || !p || !c) { if (c == '=') break; continue; }
        acc = acc << 6 | (uint32_t)(p - B64); bits += 6;
        if (bits >= 8) { bits -= 8; d[o++] = (char)(acc >> bits & 255); }
    }
    d[o] = 0; return (lich_str){ d, o, 1 };
}
lich_str lich_enc_hex(lich_str s) {
    static const char H[] = "0123456789abcdef"; char* d = (char*)lich_temp_alloc(s.len * 2 + 1);
    for (int64_t i = 0; i < s.len; i++) { d[i*2] = H[(uint8_t)s.ptr[i] >> 4]; d[i*2+1] = H[(uint8_t)s.ptr[i] & 15]; }
    d[s.len * 2] = 0; return (lich_str){ d, s.len * 2, 1 };
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0; }
lich_str lich_enc_unhex(lich_str s) {
    char* d = (char*)lich_temp_alloc(s.len / 2 + 1); int64_t o = 0;
    for (int64_t i = 0; i + 1 < s.len; i += 2) d[o++] = (char)(hexv(s.ptr[i]) << 4 | hexv(s.ptr[i+1]));
    d[o] = 0; return (lich_str){ d, o, 1 };
}
lich_str lich_enc_url(lich_str s) {
    char* d = (char*)lich_temp_alloc(s.len * 3 + 1); int64_t o = 0; static const char H[] = "0123456789ABCDEF";
    for (int64_t i = 0; i < s.len; i++) {
        unsigned char c = (unsigned char)s.ptr[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') d[o++] = (char)c;
        else { d[o++] = '%'; d[o++] = H[c >> 4]; d[o++] = H[c & 15]; }
    }
    d[o] = 0; return (lich_str){ d, o, 1 };
}

/* ---------------------------------------------------------------- datetime */
static struct tm get_tm(int64_t ts, bool utc) {
    time_t t = (time_t)ts; struct tm r;
#ifdef _WIN32
    if (utc) gmtime_s(&r, &t); else localtime_s(&r, &t);
#else
    if (utc) gmtime_r(&t, &r); else localtime_r(&t, &r);
#endif
    return r;
}
int64_t lich_dt_part(int64_t ts, int64_t which, bool utc) {
    struct tm t = get_tm(ts, utc);
    switch (which) {
        case 0: return t.tm_year + 1900; case 1: return t.tm_mon + 1; case 2: return t.tm_mday;
        case 3: return t.tm_hour; case 4: return t.tm_min; case 5: return t.tm_sec;
        case 6: return t.tm_wday == 0 ? 7 : t.tm_wday; case 7: return t.tm_yday + 1;
    }
    return 0;
}
lich_str lich_dt_format(int64_t ts, lich_str fmt, bool utc) {
    struct tm t = get_tm(ts, utc); char buf[256];
    size_t n = strftime(buf, sizeof buf, lich_str_cstr(fmt), &t);
    return tmp_str(buf, (int64_t)n);
}
int64_t lich_dt_make(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s) {
    struct tm t; memset(&t, 0, sizeof t);
    t.tm_year = (int)y - 1900; t.tm_mon = (int)mo - 1; t.tm_mday = (int)d; t.tm_hour = (int)h; t.tm_min = (int)mi; t.tm_sec = (int)s; t.tm_isdst = -1;
    return (int64_t)mktime(&t);
}
int64_t lich_time_unix_ms(void) {
#ifdef _WIN32
    FILETIME ft; GetSystemTimeAsFileTime(&ft); uint64_t v = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return (int64_t)(v / 10000 - 11644473600000ULL);
#else
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

/* ---------------------------------------------------------------- process */
lich_str lich_proc_output(lich_str cmd, int64_t* code) {
#ifdef LICH_NO_PROCESS
    (void)cmd; if (code) *code = -1; return LICH_S("");
#else
    fflush(stdout);
#ifdef _WIN32
    /* cmd /c quita la primera y la última comilla si la orden empieza por comillas:
       envolverla entera en comillas hace que "C:\ruta con espacios\x.exe" "arg" funcione */
    lich_sb_begin(); lich_sb_lit("\"", 1); lich_sb_str(cmd); lich_sb_lit("\"", 1);
    FILE* p = popen(lich_str_cstr(lich_sb_end()), "r");
#else
    FILE* p = popen(lich_str_cstr(cmd), "r");
#endif
    if (!p) { if (code) *code = -1; return LICH_S(""); }
    lich_sb_begin(); char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) lich_sb_lit(buf, (int64_t)n);
    int rc = pclose(p);
#ifndef _WIN32
    if (rc != -1) rc = WEXITSTATUS(rc);
#endif
    if (code) *code = rc;
    return lich_sb_end();
#endif
}
/* Lanza un programa con argumentos (sin pasar por la shell), heredando la consola,
 * y espera a que termine. Devuelve su código de salida (-1 si no se pudo lanzar). */
int64_t lich_proc_spawn(lich_str exe, lich_list args) {
#if defined(LICH_NO_PROCESS) || defined(__wasi__)
    (void)exe; (void)args; return -1;
#elif defined(_WIN32)
    /* línea de comandos con las reglas de comillas de Windows (CommandLineToArgvW) */
    size_t cap = (size_t)exe.len + 8; for (int64_t i = 0; i < args.len; i++) cap += (size_t)((lich_str*)args.data)[i].len * 2 + 4;
    char* cmd = (char*)malloc(cap); size_t o = 0;
    for (int64_t i = -1; i < args.len; i++) {
        lich_str a = i < 0 ? exe : ((lich_str*)args.data)[i];
        if (i >= 0) cmd[o++] = ' ';
        int need = a.len == 0; for (int64_t k = 0; k < a.len; k++) if (a.ptr[k] == ' ' || a.ptr[k] == '\t' || a.ptr[k] == '"') need = 1;
        if (!need) { memcpy(cmd + o, a.ptr, (size_t)a.len); o += (size_t)a.len; continue; }
        cmd[o++] = '"'; int bs = 0;
        for (int64_t k = 0; k < a.len; k++) {
            char ch = a.ptr[k];
            if (ch == '\\') { bs++; continue; }
            if (ch == '"') { for (int z = 0; z < bs * 2 + 1; z++) cmd[o++] = '\\'; cmd[o++] = '"'; bs = 0; continue; }
            for (int z = 0; z < bs; z++) cmd[o++] = '\\'; bs = 0; cmd[o++] = ch;
        }
        for (int z = 0; z < bs * 2; z++) cmd[o++] = '\\';
        cmd[o++] = '"';
    }
    cmd[o] = 0;
    int wn = MultiByteToWideChar(CP_UTF8, 0, cmd, -1, NULL, 0);
    wchar_t* wcmd = (wchar_t*)malloc((size_t)wn * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, cmd, -1, wcmd, wn);
    free(cmd);
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    fflush(stdout);
    if (!CreateProcessW(NULL, wcmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) { free(wcmd); return -1; }
    free(wcmd);
    SetConsoleCtrlHandler(NULL, TRUE);               /* Ctrl+C lo gestiona el proceso hijo */
    WaitForSingleObject(pi.hProcess, INFINITE);
    SetConsoleCtrlHandler(NULL, FALSE);
    DWORD rc = 0; GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return (int64_t)(int32_t)rc;
#else
    char** argv = (char**)calloc((size_t)args.len + 2, sizeof(char*));
    argv[0] = strdup(lich_str_cstr(exe));
    for (int64_t i = 0; i < args.len; i++) argv[i + 1] = strdup(lich_str_cstr(((lich_str*)args.data)[i]));
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) { execvp(argv[0], argv); _exit(127); }
    int st = 0;
    if (pid < 0 || waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
#endif
}

/* Ruta completa del ejecutable en marcha. */
lich_str lich_os_exe_path(void) {
#if defined(_WIN32)
    wchar_t w[2048]; DWORD n = GetModuleFileNameW(NULL, w, 2048);
    char buf[4096]; int m = WideCharToMultiByte(CP_UTF8, 0, w, (int)n, buf, sizeof buf - 1, NULL, NULL); buf[m] = 0;
    return lich_str_own(lich_str_from_cstr(buf));
#elif defined(__linux__)
    char buf[4096]; ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1); if (n < 0) n = 0; buf[n] = 0;
    return lich_str_own(lich_str_from_cstr(buf));
#else
    return LICH_S("");
#endif
}

/* Cambia una variable de entorno (la heredan los programas que lances). */
bool lich_os_set_env(lich_str name, lich_str value) {
#if defined(_WIN32)
    return _putenv_s(lich_str_cstr(name), lich_str_cstr(value)) == 0;
#elif defined(__wasi__)
    (void)name; (void)value; return false;
#else
    return setenv(lich_str_cstr(name), lich_str_cstr(value), 1) == 0;
#endif
}

int64_t lich_proc_pid(void) {
#ifdef _WIN32
    return (int64_t)GetCurrentProcessId();
#else
    return (int64_t)getpid();
#endif
}

/* ---------------------------------------------------------------- term */
void lich_term_size(int64_t* w, int64_t* h) {
    *w = 80; *h = 24;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO i;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &i)) { *w = i.srWindow.Right - i.srWindow.Left + 1; *h = i.srWindow.Bottom - i.srWindow.Top + 1; }
#elif !defined(LICH_NO_TERM)
    struct winsize ws; if (ioctl(1, TIOCGWINSZ, &ws) == 0) { *w = ws.ws_col; *h = ws.ws_row; }
#endif
}
bool lich_term_is_tty(void) {
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#elif !defined(LICH_NO_TERM)
    return isatty(1) != 0;
#else
    return false;
#endif
}
/* Lee una tecla sin esperar Enter. Devuelve el código; flechas: 1000+ (arriba 1001, abajo 1002, derecha 1003, izquierda 1004). */
int64_t lich_term_getkey(void) {
    fflush(stdout);
#ifdef _WIN32
    int c = _getwch();
    if (c == 0 || c == 0xE0) { int d = _getwch(); switch (d) { case 72: return 1001; case 80: return 1002; case 77: return 1003; case 75: return 1004; } return 1000 + d; }
    return c;
#elif defined(LICH_NO_TERM)
    return getchar();
#else
    struct termios old, raw; tcgetattr(0, &old); raw = old; raw.c_lflag &= ~(ICANON | ECHO); tcsetattr(0, TCSANOW, &raw);
    int c = getchar();
    if (c == 27) { int a = getchar(); if (a == '[') { int b = getchar(); tcsetattr(0, TCSANOW, &old);
        switch (b) { case 'A': return 1001; case 'B': return 1002; case 'C': return 1003; case 'D': return 1004; } return 1000 + b; } }
    tcsetattr(0, TCSANOW, &old); return c == '\n' ? 13 : c;
#endif
}
bool lich_term_key_ready(void) {
#ifdef _WIN32
    return _kbhit() != 0;
#elif defined(LICH_NO_TERM)
    return false;
#else
    struct timeval tv = {0, 0}; fd_set f; FD_ZERO(&f); FD_SET(0, &f); return select(1, &f, NULL, NULL, &tv) > 0;
#endif
}

/* ---------------------------------------------------------------- thread */
typedef void (*lich_thread_fn)(int64_t);
typedef struct { lich_thread_fn fn; int64_t arg; } th_start;
#ifdef _WIN32
static DWORD WINAPI th_main(LPVOID p) { th_start s = *(th_start*)p; free(p); s.fn(s.arg); return 0; }
int64_t lich_thread_spawn(lich_thread_fn fn, int64_t arg) {
    th_start* s = (th_start*)malloc(sizeof *s); s->fn = fn; s->arg = arg;
    HANDLE h = CreateThread(NULL, 8 * 1024 * 1024, th_main, s, 0, NULL);
    return (int64_t)(intptr_t)h;
}
void lich_thread_join(int64_t h) { WaitForSingleObject((HANDLE)(intptr_t)h, INFINITE); CloseHandle((HANDLE)(intptr_t)h); }
int64_t lich_mutex_new(void) { CRITICAL_SECTION* m = (CRITICAL_SECTION*)malloc(sizeof *m); InitializeCriticalSection(m); return (int64_t)(intptr_t)m; }
void lich_mutex_lock(int64_t m) { EnterCriticalSection((CRITICAL_SECTION*)(intptr_t)m); }
void lich_mutex_unlock(int64_t m) { LeaveCriticalSection((CRITICAL_SECTION*)(intptr_t)m); }
void lich_mutex_free(int64_t m) { DeleteCriticalSection((CRITICAL_SECTION*)(intptr_t)m); free((void*)(intptr_t)m); }
int64_t lich_cpu_count(void) { SYSTEM_INFO si; GetSystemInfo(&si); return si.dwNumberOfProcessors; }
int64_t lich_thread_id(void) { return (int64_t)GetCurrentThreadId(); }
#elif defined(LICH_NO_THREADS)
int64_t lich_thread_spawn(lich_thread_fn fn, int64_t arg) { fn(arg); return 0; }
void lich_thread_join(int64_t h) { (void)h; }
int64_t lich_mutex_new(void) { return 1; }
void lich_mutex_lock(int64_t m) { (void)m; }
void lich_mutex_unlock(int64_t m) { (void)m; }
void lich_mutex_free(int64_t m) { (void)m; }
int64_t lich_cpu_count(void) { return 1; }
int64_t lich_thread_id(void) { return 1; }
#else
static void* th_main(void* p) { th_start s = *(th_start*)p; free(p); s.fn(s.arg); return NULL; }
int64_t lich_thread_spawn(lich_thread_fn fn, int64_t arg) {
    th_start* s = (th_start*)malloc(sizeof *s); s->fn = fn; s->arg = arg; pthread_t t; pthread_create(&t, NULL, th_main, s);
    return (int64_t)t;
}
void lich_thread_join(int64_t h) { pthread_join((pthread_t)h, NULL); }
int64_t lich_mutex_new(void) { pthread_mutex_t* m = (pthread_mutex_t*)malloc(sizeof *m); pthread_mutex_init(m, NULL); return (int64_t)(intptr_t)m; }
void lich_mutex_lock(int64_t m) { pthread_mutex_lock((pthread_mutex_t*)(intptr_t)m); }
void lich_mutex_unlock(int64_t m) { pthread_mutex_unlock((pthread_mutex_t*)(intptr_t)m); }
void lich_mutex_free(int64_t m) { pthread_mutex_destroy((pthread_mutex_t*)(intptr_t)m); free((void*)(intptr_t)m); }
int64_t lich_cpu_count(void) { return (int64_t)sysconf(_SC_NPROCESSORS_ONLN); }
int64_t lich_thread_id(void) { return (int64_t)pthread_self(); }
#endif
int64_t lich_atomic_add(int64_t* p, int64_t v) { return __atomic_add_fetch(p, v, __ATOMIC_SEQ_CST); }
int64_t lich_atomic_load(int64_t* p) { return __atomic_load_n(p, __ATOMIC_SEQ_CST); }
void lich_atomic_store(int64_t* p, int64_t v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }

/* ---------------------------------------------------------------- path / fs */
lich_str lich_path_cwd(void) {
    char buf[4096];
#ifdef _WIN32
    if (!_getcwd(buf, sizeof buf)) return LICH_S("");
#else
    if (!getcwd(buf, sizeof buf)) return LICH_S("");
#endif
    return tmp_str(buf, (int64_t)strlen(buf));
}
bool lich_path_chdir(lich_str p) {
#ifdef _WIN32
    return _chdir(lich_str_cstr(p)) == 0;
#else
    return chdir(lich_str_cstr(p)) == 0;
#endif
}
lich_str lich_path_abs(lich_str p) {
    char buf[4096];
#ifdef _WIN32
    if (!_fullpath(buf, lich_str_cstr(p), sizeof buf)) return p;
#else
    if (!realpath(lich_str_cstr(p), buf)) return p;
#endif
    return tmp_str(buf, (int64_t)strlen(buf));
}
bool lich_fs_is_dir(lich_str p) { struct stat st; return stat(lich_str_cstr(p), &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR; }
int64_t lich_fs_size(lich_str p) { struct stat st; return stat(lich_str_cstr(p), &st) == 0 ? (int64_t)st.st_size : -1; }
int64_t lich_fs_mtime(lich_str p) { struct stat st; return stat(lich_str_cstr(p), &st) == 0 ? (int64_t)st.st_mtime : 0; }
bool lich_fs_rename(lich_str a, lich_str b) { return rename(lich_str_cstr(a), lich_str_cstr(b)) == 0; }
bool lich_fs_copy(lich_str a, lich_str b) { lich_str d = lich_fs_read(a); if (!d.len && !lich_fs_exists(a)) return false; return lich_fs_write(b, d); }

/* ---------------------------------------------------------------- comodines */
static bool wmatch(const char* s, const char* se, const char* p, const char* pe) {
    while (p < pe) {
        if (*p == '*') { p++; if (p == pe) return true; for (const char* k = s; k <= se; k++) if (wmatch(k, se, p, pe)) return true; return false; }
        if (s == se) return false;
        if (*p != '?' && *p != *s) return false;
        p++; s++;
    }
    return s == se;
}
bool lich_str_matches(lich_str s, lich_str pat) { return wmatch(s.ptr, s.ptr + s.len, pat.ptr, pat.ptr + pat.len); }

/* ---------------------------------------------------------------- text.Builder */
void lich_buf_add(lich_list* b, lich_str s) {
    if (b->len + s.len + 1 > b->cap) {
        int64_t nc = b->cap ? b->cap * 2 : 64; while (nc < b->len + s.len + 1) nc *= 2;
        b->data = realloc(b->data, (size_t)nc); b->cap = nc; b->esize = 1;
    }
    if (s.len) memcpy((char*)b->data + b->len, s.ptr, (size_t)s.len);
    b->len += s.len;
}
lich_str lich_buf_str(lich_list* b) { return tmp_str((const char*)b->data, b->len); }
/* ---- main con argumentos con tipo:  fn main(archivo: str, veces: int = 1, verbose: bool = false)
 * El compilador describe los parámetros y este código analiza la línea de órdenes:
 * posicionales en orden, --nombre valor, --nombre=valor, --bandera / --no-bandera,
 * --help, valores por defecto y mensajes de error claros (código de salida 2). */
static int g_cli_n;
static const char** g_cli_names; static const char** g_cli_kinds; static const char** g_cli_defs;
static const char* g_cli_vals[64];
static lich_list g_cli_rest;

static void cli_usage(const char* prog, const char* doc, FILE* out) {
    const char* base = prog; for (const char* p = prog; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    fprintf(out, "Uso: %s", base);
    for (int i = 0; i < g_cli_n; i++) {
        const char* k = g_cli_kinds[i];
        if (!strcmp(k, "bool")) fprintf(out, " [--%s]", g_cli_names[i]);
        else if (!strcmp(k, "list")) fprintf(out, " [%s...]", g_cli_names[i]);
        else if (g_cli_defs[i]) fprintf(out, " [--%s %s]", g_cli_names[i], !strcmp(k, "str") ? "TEXTO" : !strcmp(k, "int") ? "N" : "X");
        else fprintf(out, " <%s>", g_cli_names[i]);
    }
    fprintf(out, "\n");
    if (doc && *doc) fprintf(out, "\n%s\n", doc);
    fprintf(out, "\nArgumentos:\n");
    for (int i = 0; i < g_cli_n; i++) {
        const char* k = g_cli_kinds[i];
        const char* tipo = !strcmp(k, "int") ? "entero" : !strcmp(k, "float") ? "decimal" : !strcmp(k, "bool") ? "sí/no" : !strcmp(k, "list") ? "lista de textos" : "texto";
        int vis = 0; for (const char* q = tipo; *q; q++) if (((unsigned char)*q & 0xC0) != 0x80) vis++;   /* ancho visible (UTF-8) */
        fprintf(out, "  %-18s %s%*s", g_cli_names[i], tipo, 16 - vis, "");
        if (g_cli_defs[i]) fprintf(out, " (por defecto: %s)", !strcmp(k, "bool") ? (!strcmp(g_cli_defs[i], "1") ? "sí" : "no") : g_cli_defs[i]);
        else if (strcmp(k, "list") && strcmp(k, "bool")) fprintf(out, " (obligatorio)");
        fprintf(out, "\n");
    }
    fprintf(out, "  %-18s %-16s muestra esta ayuda\n", "--help", "");
}

static void cli_fail(const char* prog, const char* doc, const char* msg, const char* a) {
    fprintf(stderr, "error: "); fprintf(stderr, msg, a); fprintf(stderr, "\n\n");
    cli_usage(prog, doc, stderr);
    exit(2);
}

static int cli_find(const char* name, size_t n) {
    for (int i = 0; i < g_cli_n; i++) if (strlen(g_cli_names[i]) == n && !strncmp(g_cli_names[i], name, n)) return i;
    return -1;
}

void lich_cli_parse(int argc, char** argv, int n, const char** names, const char** kinds, const char** defs, const char* doc) {
    g_cli_n = n; g_cli_names = names; g_cli_kinds = kinds; g_cli_defs = defs;
    memset(&g_cli_rest, 0, sizeof g_cli_rest);
    for (int i = 0; i < n && i < 64; i++) g_cli_vals[i] = defs[i];
    int next_pos = 0;
    const char* prog = argc > 0 ? argv[0] : "programa";
    for (int a = 1; a < argc; a++) {
        const char* s = argv[a];
        if (!strcmp(s, "--help") || !strcmp(s, "-h") || !strcmp(s, "/?")) { cli_usage(prog, doc, stdout); exit(0); }
        if (s[0] == '-' && s[1] == '-' && s[2]) {
            const char* name = s + 2; const char* eq = strchr(name, '=');
            size_t len = eq ? (size_t)(eq - name) : strlen(name);
            int neg = 0, i = cli_find(name, len);
            if (i < 0 && len > 3 && !strncmp(name, "no-", 3)) { i = cli_find(name + 3, len - 3); neg = 1; }
            if (i < 0) { char tmp[128]; snprintf(tmp, sizeof tmp, "%.*s", (int)len, name); cli_fail(prog, doc, "opción desconocida --%s", tmp); }
            if (!strcmp(kinds[i], "bool")) { g_cli_vals[i] = eq ? eq + 1 : (neg ? "0" : "1"); continue; }
            if (eq) g_cli_vals[i] = eq + 1;
            else if (a + 1 < argc) g_cli_vals[i] = argv[++a];
            else cli_fail(prog, doc, "falta el valor de --%s", names[i]);
            continue;
        }
        while (next_pos < n && (!strcmp(kinds[next_pos], "bool") || (g_cli_vals[next_pos] && g_cli_vals[next_pos] != defs[next_pos]))) next_pos++;
        if (next_pos < n && !strcmp(kinds[next_pos], "list")) { lich_str v = lich_str_from_cstr(s); lich_list_push(&g_cli_rest, &v, sizeof v); continue; }
        if (next_pos >= n) cli_fail(prog, doc, "sobra el argumento '%s'", s);
        g_cli_vals[next_pos++] = s;
    }
    for (int i = 0; i < n; i++) {
        const char* k = kinds[i]; const char* v = g_cli_vals[i];
        if (!strcmp(k, "list")) continue;
        if (!v) cli_fail(prog, doc, "falta el argumento <%s>", names[i]);
        char* end = NULL;
        if (!strcmp(k, "int")) { strtoll(v, &end, 10); if (!*v || *end) { char m[200]; snprintf(m, sizeof m, "'%s' debe ser un número entero (se recibió '%%s')", names[i]); cli_fail(prog, doc, m, v); } }
        if (!strcmp(k, "float")) { strtod(v, &end); if (!*v || *end) { char m[200]; snprintf(m, sizeof m, "'%s' debe ser un número (se recibió '%%s')", names[i]); cli_fail(prog, doc, m, v); } }
        if (!strcmp(k, "bool") && strcmp(v, "1") && strcmp(v, "0") && strcmp(v, "true") && strcmp(v, "false") && strcmp(v, "si") && strcmp(v, "no")) {
            char m[200]; snprintf(m, sizeof m, "'%s' debe ser sí o no (true/false) (se recibió '%%s')", names[i]); cli_fail(prog, doc, m, v);
        }
    }
}
lich_str lich_cli_str(int64_t i) { return lich_str_from_cstr(g_cli_vals[i] ? g_cli_vals[i] : ""); }
int64_t lich_cli_int(int64_t i) { return g_cli_vals[i] ? strtoll(g_cli_vals[i], NULL, 10) : 0; }
double lich_cli_float(int64_t i) { return g_cli_vals[i] ? strtod(g_cli_vals[i], NULL) : 0; }
bool lich_cli_bool(int64_t i) { const char* v = g_cli_vals[i]; return v && (!strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "si")); }
lich_list lich_cli_rest(void) { return g_cli_rest; }