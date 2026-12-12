/* ==========================================================================
 *  lich_extra.c — soporte nativo para módulos de la librería estándar:
 *  hash, encoding, datetime, process, term, thread, path y fs extendido.
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>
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
  #include <signal.h>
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
#if defined(_WIN32) && !defined(LICH_NO_PROCESS)
/* Línea de comandos con las reglas de comillas de Windows (CommandLineToArgvW), en UTF-16.
 * Devuelve memoria de malloc: la libera quien llama. */
static wchar_t* proc_cmdline(lich_str exe, lich_list args) {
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
    return wcmd;
}
#elif !defined(LICH_NO_PROCESS) && !defined(__wasi__)
#include <fcntl.h>
/* out_fd >= 0: la salida y los errores del hijo van a ese descriptor (una tubería). */
static pid_t proc_fork_exec2(lich_str exe, lich_list args, int out_fd, int close_fd) {
    char** argv = (char**)calloc((size_t)args.len + 2, sizeof(char*));
    argv[0] = strdup(lich_str_cstr(exe));
    for (int64_t i = 0; i < args.len; i++) argv[i + 1] = strdup(lich_str_cstr(((lich_str*)args.data)[i]));
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        if (out_fd >= 0) { dup2(out_fd, 1); dup2(out_fd, 2); close(out_fd); if (close_fd >= 0) close(close_fd); }
        execvp(argv[0], argv); _exit(127);
    }
    for (int64_t i = 0; i <= args.len; i++) free(argv[i]);
    free(argv);
    return pid;
}
static pid_t proc_fork_exec(lich_str exe, lich_list args) { return proc_fork_exec2(exe, args, -1, -1); }
#endif

/* Lanza un programa con argumentos (sin pasar por la shell), heredando la consola,
 * y espera a que termine. Devuelve su código de salida (-1 si no se pudo lanzar). */
int64_t lich_proc_spawn(lich_str exe, lich_list args) {
#if defined(LICH_NO_PROCESS) || defined(__wasi__)
    (void)exe; (void)args; return -1;
#elif defined(_WIN32)
    wchar_t* wcmd = proc_cmdline(exe, args);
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
    pid_t pid = proc_fork_exec(exe, args);
    int st = 0;
    if (pid < 0 || waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
#endif
}

/* ---- procesos en segundo plano (process.start) ------------------------------------
 * Cada proceso lanzado ocupa una casilla de una tabla que crece sola; el número de
 * casilla (desde 1) es lo que guarda el struct Proc de Lich. */
typedef struct {
#if defined(_WIN32)
    HANDLE h, rd;                    /* rd: tubería con lo que escribe (si se captura) */
#else
    long pid; int rd;
#endif
    int64_t os_pid; int done; int64_t code;
    int capture, eof; char* buf; int64_t blen, bcap, bpos;   /* salida recogida; bpos: lo ya devuelto por read() */
} lich_proc_t;
static lich_proc_t* g_procs; static int64_t g_nprocs, g_cprocs;

static lich_proc_t* proc_get(int64_t id) { return (id >= 1 && id <= g_nprocs) ? &g_procs[id - 1] : NULL; }

int64_t lich_proc_start2(lich_str exe, lich_list args, bool capture) {
#if defined(LICH_NO_PROCESS) || defined(__wasi__)
    (void)exe; (void)args; (void)capture; return 0;
#else
    lich_proc_t pr; memset(&pr, 0, sizeof pr); pr.capture = capture;
#if defined(_WIN32)
    wchar_t* wcmd = proc_cmdline(exe, args);
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    HANDLE wr = NULL;
    if (capture) {
        SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
        if (!CreatePipe(&pr.rd, &wr, &sa, 0)) { free(wcmd); return 0; }
        SetHandleInformation(pr.rd, HANDLE_FLAG_INHERIT, 0);   /* el hijo sólo hereda el lado de escribir */
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }
    fflush(stdout);
    BOOL ok = CreateProcessW(NULL, wcmd, NULL, NULL, TRUE, capture ? CREATE_NO_WINDOW : 0, NULL, NULL, &si, &pi);
    free(wcmd);
    if (wr) CloseHandle(wr);
    if (!ok) { if (pr.rd) CloseHandle(pr.rd); return 0; }
    CloseHandle(pi.hThread);
    pr.h = pi.hProcess; pr.os_pid = (int64_t)pi.dwProcessId;
#else
    int fds[2] = { -1, -1 };
    if (capture && pipe(fds) != 0) return 0;
    pid_t pid = proc_fork_exec2(exe, args, capture ? fds[1] : -1, capture ? fds[0] : -1);
    if (capture) { close(fds[1]); pr.rd = fds[0]; fcntl(pr.rd, F_SETFL, fcntl(pr.rd, F_GETFL) | O_NONBLOCK); }
    else pr.rd = -1;
    if (pid < 0) { if (capture) close(pr.rd); return 0; }
    pr.pid = (long)pid; pr.os_pid = (int64_t)pid;
#endif
    if (g_nprocs == g_cprocs) {
        g_cprocs = g_cprocs ? g_cprocs * 2 : 8;
        g_procs = (lich_proc_t*)realloc(g_procs, (size_t)g_cprocs * sizeof *g_procs);
    }
    g_procs[g_nprocs++] = pr;
    return g_nprocs;
#endif
}

int64_t lich_proc_start(lich_str exe, lich_list args) { return lich_proc_start2(exe, args, false); }

/* Lee lo que haya escrito el proceso. block = 1: hasta que cierre su salida. */
static void proc_drain(lich_proc_t* p, int block) {
    if (!p || !p->capture || p->eof) return;
    char tmp[4096];
    for (;;) {
        long got = 0;
#if defined(LICH_NO_PROCESS) || defined(__wasi__)
        p->eof = 1; return;
#elif defined(_WIN32)
        DWORD avail = 0;
        if (!PeekNamedPipe(p->rd, NULL, 0, NULL, &avail, NULL)) { p->eof = 1; CloseHandle(p->rd); p->rd = NULL; return; }
        if (avail == 0 && !block) return;
        DWORD n = 0;
        if (!ReadFile(p->rd, tmp, avail > 0 && avail < sizeof tmp ? avail : sizeof tmp, &n, NULL) || n == 0) { p->eof = 1; CloseHandle(p->rd); p->rd = NULL; return; }
        got = (long)n;
#else
        ssize_t n = read(p->rd, tmp, sizeof tmp);
        if (n == 0) { p->eof = 1; close(p->rd); p->rd = -1; return; }
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) { if (!block) return; usleep(1000); continue; }
            p->eof = 1; close(p->rd); p->rd = -1; return;
        }
        got = (long)n;
#endif
        if (p->blen + got + 1 > p->bcap) { p->bcap = (p->blen + got + 1) * 2; p->buf = (char*)realloc(p->buf, (size_t)p->bcap); }
        memcpy(p->buf + p->blen, tmp, (size_t)got); p->blen += got;
    }
}

/* Comprueba sin esperar (block = 0) o esperando (block = 1) si terminó. */
static void proc_poll(lich_proc_t* p, int block) {
    if (!p || p->done) return;
    proc_drain(p, block);                /* con captura, vaciar la tubería antes de esperar (si no, el hijo se bloquea) */
#if defined(LICH_NO_PROCESS) || defined(__wasi__)
    (void)block; p->done = 1; p->code = -1;
#elif defined(_WIN32)
    if (WaitForSingleObject(p->h, block ? INFINITE : 0) != WAIT_OBJECT_0) return;
    DWORD rc = 0; GetExitCodeProcess(p->h, &rc);
    CloseHandle(p->h); p->h = NULL;
    p->done = 1; p->code = (int64_t)(int32_t)rc;
#else
    int st = 0; pid_t r = waitpid((pid_t)p->pid, &st, block ? 0 : WNOHANG);
    if (r == 0) return;
    p->done = 1;
    p->code = r < 0 ? -1 : (WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
#endif
}

bool lich_proc_running(int64_t id) { lich_proc_t* p = proc_get(id); proc_poll(p, 0); return p && !p->done; }
int64_t lich_proc_wait(int64_t id) { lich_proc_t* p = proc_get(id); if (!p) return -1; proc_poll(p, 1); return p->code; }
int64_t lich_proc_os_pid(int64_t id) { lich_proc_t* p = proc_get(id); return p ? p->os_pid : 0; }
/* Lo nuevo que escribió el proceso desde la última llamada (sin esperar). */
lich_str lich_proc_read(int64_t id) {
    lich_proc_t* p = proc_get(id); if (!p || !p->capture) return LICH_S("");
    proc_drain(p, 0);
    lich_str r = tmp_str(p->buf ? p->buf + p->bpos : "", p->blen - p->bpos); p->bpos = p->blen; return r;
}
/* Todo lo que ha escrito hasta ahora (si ya terminó, todo). */
lich_str lich_proc_captured(int64_t id) {
    lich_proc_t* p = proc_get(id); if (!p || !p->capture) return LICH_S("");
    proc_drain(p, p->done);
    return tmp_str(p->buf ? p->buf : "", p->blen);
}
bool lich_proc_kill(int64_t id) {
    lich_proc_t* p = proc_get(id); proc_poll(p, 0);
    if (!p || p->done) return false;
#if defined(LICH_NO_PROCESS) || defined(__wasi__)
    return false;
#elif defined(_WIN32)
    if (!TerminateProcess(p->h, 1)) return false;
#else
    if (kill((pid_t)p->pid, SIGKILL) != 0) return false;
#endif
    proc_poll(p, 1);
    return true;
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
/* Idioma de la interfaz de Windows ("es-ES", "en-US"...); "" en otros sistemas. */
lich_str lich_os_ui_lang(void) {
#if defined(_WIN32)
    wchar_t w[85]; int n = GetUserDefaultLocaleName(w, 85);
    if (n <= 0) return LICH_S("");
    char b[256]; int m = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, NULL, NULL);
    return m > 0 ? lich_str_own(lich_str_from_cstr(b)) : LICH_S("");
#else
    return LICH_S("");
#endif
}
/* Escribe y obliga al sistema a guardarlo en el disco antes de volver (para partidas:
 * si se va la luz justo después, el archivo está completo). */
bool lich_fs_write_sync(lich_str path, lich_str data) {
    FILE* f = fopen(lich_str_cstr(path), "wb"); if (!f) return false;
    size_t n = data.len ? fwrite(data.ptr, 1, (size_t)data.len, f) : 0;
    bool ok = n == (size_t)data.len && fflush(f) == 0;
#if defined(_WIN32)
    if (ok) ok = _commit(_fileno(f)) == 0;
#elif !defined(__wasi__)
    if (ok) ok = fsync(fileno(f)) == 0;
#endif
    return fclose(f) == 0 && ok;
}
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
/* ---- memoria del proceso (os.memory_used / os.memory_peak) ---------------------
 * Bytes de memoria física que usa el programa ahora y su máximo desde que empezó.
 * Windows: K32GetProcessMemoryInfo (kernel32, cargada en tiempo de ejecución para no
 * depender de psapi). Linux: /proc/self/status. Otros: getrusage (sólo el máximo). */
#if defined(_WIN32)
typedef struct { DWORD cb, faults; SIZE_T peak_ws, ws, qppp, qpp, qpnp, qnp, pf, peak_pf; } lich_pmc;
typedef BOOL (WINAPI *lich_pmi_fn)(HANDLE, lich_pmc*, DWORD);
static int64_t lich_mem_query(int peak) {
    static lich_pmi_fn f; static int tried;
    if (!tried) { tried = 1; f = (lich_pmi_fn)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32GetProcessMemoryInfo"); }
    if (!f) return -1;
    lich_pmc c; memset(&c, 0, sizeof c); c.cb = sizeof c;
    if (!f(GetCurrentProcess(), &c, sizeof c)) return -1;
    return (int64_t)(peak ? c.peak_ws : c.ws);
}
#elif defined(__wasi__)
static int64_t lich_mem_query(int peak) { (void)peak; return -1; }
#else
#include <sys/resource.h>
static int64_t lich_mem_query(int peak) {
#if defined(__linux__)
    FILE* f = fopen("/proc/self/status", "r");
    if (f) {
        char line[256]; const char* key = peak ? "VmHWM:" : "VmRSS:"; int64_t kb = -1;
        while (fgets(line, sizeof line, f)) if (!strncmp(line, key, 6)) { kb = strtoll(line + 6, NULL, 10); break; }
        fclose(f);
        if (kb >= 0) return kb * 1024;
    }
#endif
    if (!peak) return -1;
    struct rusage ru; if (getrusage(RUSAGE_SELF, &ru) != 0) return -1;
#if defined(__APPLE__)
    return (int64_t)ru.ru_maxrss;          /* macOS: ya en bytes */
#else
    return (int64_t)ru.ru_maxrss * 1024;   /* Linux y BSD: en KB */
#endif
}
#endif
int64_t lich_os_memory_used(void) { return lich_mem_query(0); }
int64_t lich_os_memory_peak(void) { return lich_mem_query(1); }

/* ---- perfilador (std/profile) ---------------------------------------------------------
 * Cada zona con nombre acumula el tiempo de sus tramos dentro del fotograma actual.
 * lich_prof_frame() cierra el fotograma: guarda lo acumulado en un historial circular de
 * PROF_HIST fotogramas (para medias y percentiles) y empieza otro. El inicio de cada tramo
 * lo guarda el struct Zone de Lich, así que las zonas pueden anidarse sin pila. */
#define PROF_HIST 240
typedef struct {
    char* name; int64_t len;
    double acc; int64_t calls;                /* fotograma actual */
    double hist[PROF_HIST]; int32_t hcalls[PROF_HIST];
    double total; int64_t total_calls;        /* desde el principio */
} prof_zone;
static prof_zone* g_pz; static int64_t g_npz, g_cpz;
static double g_pframe[PROF_HIST]; static int64_t g_pframes; static double g_pframe_t0;

int64_t lich_prof_id(lich_str name) {
    for (int64_t i = 0; i < g_npz; i++)
        if (g_pz[i].len == name.len && (g_pz[i].name == name.ptr || !memcmp(g_pz[i].name, name.ptr, (size_t)name.len))) return i;
    if (g_npz == g_cpz) {
        g_cpz = g_cpz ? g_cpz * 2 : 16;
        g_pz = (prof_zone*)realloc(g_pz, (size_t)g_cpz * sizeof *g_pz);
    }
    prof_zone* z = &g_pz[g_npz]; memset(z, 0, sizeof *z);
    z->name = (char*)malloc((size_t)name.len + 1); memcpy(z->name, name.ptr, (size_t)name.len); z->name[name.len] = 0;
    z->len = name.len;
    if (g_pframe_t0 == 0) g_pframe_t0 = lich_time_now();
    return g_npz++;
}
void lich_prof_add(int64_t id, double secs) {
    if (id < 0 || id >= g_npz) return;
    prof_zone* z = &g_pz[id]; z->acc += secs; z->calls++; z->total += secs; z->total_calls++;
}
void lich_prof_frame(void) {
    double t = lich_time_now();
    if (g_pframe_t0 == 0) { g_pframe_t0 = t; return; }   /* primera llamada sin zonas: sólo empieza a contar */
    int64_t slot = g_pframes % PROF_HIST;
    g_pframe[slot] = (t - g_pframe_t0) * 1000;
    g_pframe_t0 = t;
    for (int64_t i = 0; i < g_npz; i++) {
        prof_zone* z = &g_pz[i];
        z->hist[slot] = z->acc * 1000; z->hcalls[slot] = (int32_t)z->calls; z->acc = 0; z->calls = 0;
    }
    g_pframes++;
}
void lich_prof_reset(void) {
    for (int64_t i = 0; i < g_npz; i++) free(g_pz[i].name);
    g_npz = 0; g_pframes = 0; g_pframe_t0 = 0;
}
static int64_t prof_n(void) { return g_pframes < PROF_HIST ? g_pframes : PROF_HIST; }
static int prof_cmp(const void* a, const void* b) { double x = *(const double*)a, y = *(const double*)b; return x < y ? -1 : x > y; }
static double prof_stat(const double* v, int p99) {
    int64_t n = prof_n(); if (n == 0) return 0;
    if (!p99) { double s = 0; for (int64_t i = 0; i < n; i++) s += v[i]; return s / n; }
    double tmp[PROF_HIST]; memcpy(tmp, v, (size_t)n * sizeof(double)); qsort(tmp, (size_t)n, sizeof(double), prof_cmp);
    int64_t k = (int64_t)ceil(0.99 * n) - 1; if (k < 0) k = 0; return tmp[k];
}
int64_t lich_prof_count(void) { return g_npz; }
int64_t lich_prof_frames(void) { return g_pframes; }
lich_str lich_prof_name(int64_t i) { return (i >= 0 && i < g_npz) ? tmp_str(g_pz[i].name, g_pz[i].len) : LICH_S(""); }
double lich_prof_avg(int64_t i) { return (i >= 0 && i < g_npz) ? prof_stat(g_pz[i].hist, 0) : 0; }
double lich_prof_p99(int64_t i) { return (i >= 0 && i < g_npz) ? prof_stat(g_pz[i].hist, 1) : 0; }
double lich_prof_last(int64_t i) { return (i >= 0 && i < g_npz && g_pframes > 0) ? g_pz[i].hist[(g_pframes - 1) % PROF_HIST] : 0; }
double lich_prof_calls(int64_t i) {
    if (i < 0 || i >= g_npz) return 0; int64_t n = prof_n(); if (n == 0) return 0;
    double s = 0; for (int64_t k = 0; k < n; k++) s += g_pz[i].hcalls[k]; return s / n;
}
double lich_prof_total(int64_t i) { return (i >= 0 && i < g_npz) ? g_pz[i].total * 1000 : 0; }
int64_t lich_prof_total_calls(int64_t i) { return (i >= 0 && i < g_npz) ? g_pz[i].total_calls : 0; }
double lich_prof_frame_avg(void) { return prof_stat(g_pframe, 0); }
double lich_prof_frame_p99(void) { return prof_stat(g_pframe, 1); }
