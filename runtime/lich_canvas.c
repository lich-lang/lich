/* ==========================================================================
 *  lich_canvas.c — ventana, entrada, dibujo 2D/3D y audio para Lich.
 *  Backend nativo: Win32 + OpenGL 1.1 (incluido en Windows, sin dependencias).
 *  En otras plataformas se usa la integración con raylib (ver std/raylib.lich).
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>

#if defined(_WIN32) && !defined(LICH_USE_RAYLIB)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <mmsystem.h>
#include <commdlg.h>
#define COBJMACROS
#include <wincodec.h>
#include "lich_png.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

static HWND cv_wnd; static HDC cv_dc; static HGLRC cv_rc;
static int cv_w = 800, cv_h = 600, cv_open = 0, cv_closed = 0;
static unsigned char k_down[256], k_prev[256];
static unsigned char m_down[3], m_prev[3];
static double m_x, m_y, m_wheel, m_wheel_acc;
static int chars[64]; static int nchars;
static double t_last, t_dt = 1.0 / 60, t_start, fps_t; static int fps_n, fps_v = 60;
static long long frame_no; static long long max_frames = -1;
static double pending_time;

static double now_s(void) { return lich_time_now(); }
static double g_time, g_clock_base;
static double game_clock(void) { return g_clock_base + g_time; }   /* reloj de every/after con ventana */
static void pads_update(void);
static void mouse_lock_update(void);
static void batch_flush(void);
static void batch_init(void);
static void view_screen(void);
void lich_cv_sort_end(void);
double lich_cv_screen_to_world_x(double sx, double sy);
double lich_cv_screen_to_world_y(double sx, double sy);
static void batch_end_frame(void);

/* Destino de dibujo actual: la ventana, la pantalla virtual o un lienzo (ver más abajo).
 * vw x vh: píxeles reales (viewport); lw x lh: coordenadas lógicas con las que dibujas. */
static GLuint tg_fbo; static int tg_vw = 800, tg_vh = 600, tg_lw = 800, tg_lh = 600, tg_ox, tg_oy;
static double comp_x, comp_y, comp_w = 1, comp_h = 1, scr_lw = 800, scr_lh = 600;   /* dónde se ve la pantalla lógica en la ventana */
static void cv_project2d(void) {
    batch_flush();
    view_screen();
    glViewport(tg_ox, tg_oy, tg_vw, tg_vh);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrtho(0, tg_lw, tg_lh, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
static void screen_begin_frame(void);
static void screen_present(void);

static LRESULT CALLBACK cv_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE: cv_closed = 1; return 0;
    case WM_SIZE: cv_w = LOWORD(lp); cv_h = HIWORD(lp); if (cv_w < 1) cv_w = 1; if (cv_h < 1) cv_h = 1; return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: if (wp < 256) k_down[wp] = 1; if (wp == VK_F4 && (GetKeyState(VK_MENU) & 0x8000)) cv_closed = 1; return 0;
    case WM_KEYUP: case WM_SYSKEYUP: if (wp < 256) k_down[wp] = 0; return 0;
    case WM_CHAR: if (wp >= 32 && wp != 127 && nchars < 64) chars[nchars++] = (int)wp; return 0;
    case WM_MOUSEMOVE: m_x = (short)LOWORD(lp); m_y = (short)HIWORD(lp); return 0;
    case WM_LBUTTONDOWN: m_down[0] = 1; SetCapture(h); return 0;
    case WM_LBUTTONUP: m_down[0] = 0; ReleaseCapture(); return 0;
    case WM_RBUTTONDOWN: m_down[1] = 1; return 0;
    case WM_RBUTTONUP: m_down[1] = 0; return 0;
    case WM_MBUTTONDOWN: m_down[2] = 1; return 0;
    case WM_MBUTTONUP: m_down[2] = 0; return 0;
    case WM_MOUSEWHEEL: m_wheel_acc += (short)HIWORD(wp) / 120.0; return 0;
    case WM_KILLFOCUS: memset(k_down, 0, sizeof k_down); memset(m_down, 0, sizeof m_down); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static wchar_t* widen(lich_str s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.ptr, (int)s.len, NULL, 0);
    wchar_t* w = (wchar_t*)lich_temp_alloc((n + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, s.ptr, (int)s.len, w, n); w[n] = 0; return w;
}

typedef BOOL (WINAPI *swap_fn)(int);

bool lich_cv_open(int64_t w, int64_t h, lich_str title) {
    if (cv_open) return true;
    SetProcessDPIAware();
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW; wc.lpfnWndProc = cv_proc; wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"LichCanvas";
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1)); if (!wc.hIcon) wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassW(&wc);
    RECT r = {0, 0, (LONG)w, (LONG)h};
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&r, style, FALSE);
    cv_wnd = CreateWindowExW(0, L"LichCanvas", widen(title), style, CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    if (!cv_wnd) return false;
    cv_dc = GetDC(cv_wnd);
    PIXELFORMATDESCRIPTOR pfd = {0};
    pfd.nSize = sizeof pfd; pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24; pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(cv_dc, &pfd);
    SetPixelFormat(cv_dc, pf, &pfd);
    cv_rc = wglCreateContext(cv_dc);
    wglMakeCurrent(cv_dc, cv_rc);
    swap_fn swap = (swap_fn)(void*)wglGetProcAddress("wglSwapIntervalEXT");
    if (swap) swap(1);
    cv_w = (int)w; cv_h = (int)h;
    tg_vw = tg_lw = cv_w; tg_vh = tg_lh = cv_h; scr_lw = cv_w; scr_lh = cv_h; comp_w = cv_w; comp_h = cv_h;
    ShowWindow(cv_wnd, SW_SHOW); UpdateWindow(cv_wnd);
    cv_open = 1; cv_closed = 0;
    const char* mf = getenv("LICH_MAX_FRAMES"); if (mf) max_frames = atoll(mf);
    t_start = t_last = fps_t = now_s();
    g_clock_base = t_start - g_time; lich_clock_hook = game_clock;
    batch_init();
    cv_project2d();
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    return true;
}

void lich_cv_vsync(bool on) { swap_fn swap = (swap_fn)(void*)wglGetProcAddress("wglSwapIntervalEXT"); if (swap) swap(on ? 1 : 0); }
void lich_cv_title(lich_str t) { if (cv_wnd) SetWindowTextW(cv_wnd, widen(t)); }

/* ---- tiempo de juego: limitador de FPS, pausa y cámara lenta -------------------------
 * t_dt es el tiempo real entre fotogramas; g_dt el del juego (0 en pausa, multiplicado por
 * time_scale en cámara lenta). game.dt() devuelve g_dt; game.real_dt(), t_dt. */
static double fps_period, fps_deadline; static HANDLE hr_timer; static int hr_tried;
static int g_paused; static double g_scale = 1, g_dt = 1.0 / 60;

/* Espera hasta fps_deadline: duerme con un temporizador de alta resolución (Windows 10
 * 1803+) o Sleep(1 ms), y apura el último medio milisegundo dando vueltas. */
static void limiter_wait(void) {
    if (fps_period <= 0) return;
    double now = now_s();
    if (fps_deadline == 0 || now - fps_deadline > fps_period) { fps_deadline = now + fps_period; return; }
    double wait = fps_deadline - now;
    if (wait > 0.002) {
        if (!hr_tried) {
            hr_tried = 1;
            hr_timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
            if (!hr_timer) timeBeginPeriod(1);
        }
        double sleep_s = wait - 0.001;
        if (hr_timer) {
            LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(sleep_s * 1e7);
            if (SetWaitableTimer(hr_timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(hr_timer, INFINITE);
        } else if (sleep_s > 0.002) {
            Sleep((DWORD)((sleep_s - 0.001) * 1000));
        }
    }
    while (now_s() < fps_deadline) YieldProcessor();
    fps_deadline += fps_period;
}
void lich_cv_target_fps(int64_t fps) { fps_period = fps > 0 ? 1.0 / (double)fps : 0; fps_deadline = 0; }
void lich_cv_pause(bool on) { g_paused = on; }
bool lich_cv_paused(void) { return g_paused; }
void lich_cv_set_time_scale(double s) { g_scale = s < 0 ? 0 : s; }
double lich_cv_time_scale(void) { return g_scale; }
double lich_cv_real_dt(void) { return t_dt; }
double lich_cv_game_time(void) { return g_time; }

static void rec_frame(void);
bool lich_cv_running(void) {
    if (!cv_open) return false;
    limiter_wait();
    memcpy(k_prev, k_down, sizeof k_down); memcpy(m_prev, m_down, sizeof m_down);
    nchars = 0; m_wheel_acc = 0;
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    m_wheel = m_wheel_acc;
    mouse_lock_update();
    pads_update();
    double t = now_s(); t_dt = t - t_last; t_last = t;
    if (t_dt > 0.25) t_dt = 0.25; if (t_dt <= 0) t_dt = 1e-6;
    rec_frame();                       /* grabar o repetir la entrada (debug.record/replay) */
    g_dt = g_paused ? 0 : t_dt * g_scale; g_time += g_dt;
    fps_n++; if (t - fps_t >= 1.0) { fps_v = fps_n; fps_n = 0; fps_t = t; }
    if (max_frames >= 0 && frame_no >= max_frames) cv_closed = 1;
    screen_begin_frame();
    cv_project2d();
    return !cv_closed;
}

static void save_screenshot(const char* path) {
    int w = cv_w, h = cv_h; unsigned char* px = (unsigned char*)malloc((size_t)w * h * 4);
    glReadBuffer(GL_BACK); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    FILE* f = fopen(path, "wb"); if (!f) { free(px); return; }
    int rowb = w * 3, pad = (4 - rowb % 4) % 4, size = (rowb + pad) * h;
    unsigned char hd[54] = {'B', 'M'}; int fs = 54 + size;
    memcpy(hd + 2, &fs, 4); hd[10] = 54; hd[14] = 40; memcpy(hd + 18, &w, 4); memcpy(hd + 22, &h, 4);
    hd[26] = 1; hd[28] = 24; memcpy(hd + 34, &size, 4);
    fwrite(hd, 1, 54, f);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) { unsigned char* p = px + (y * w + x) * 4; unsigned char b[3] = {p[2], p[1], p[0]}; fwrite(b, 1, 3, f); }
        for (int i = 0; i < pad; i++) fputc(0, f);
    }
    fclose(f); free(px);
}

void lich_cv_present(void) {
    if (!cv_open) return;
    lich_cv_sort_end();
    batch_flush();
    screen_present();
    batch_end_frame();
    frame_no++;
    const char* shot = getenv("LICH_SCREENSHOT");
    if (shot && max_frames >= 0 && frame_no == max_frames) save_screenshot(shot);
    SwapBuffers(cv_dc);
}

void lich_cv_record_stop(void);
void lich_cv_close(void) {
    if (!cv_open) return;
    lich_cv_record_stop();
    batch_flush();
    lich_clock_hook = NULL;
    wglMakeCurrent(NULL, NULL); wglDeleteContext(cv_rc); ReleaseDC(cv_wnd, cv_dc); DestroyWindow(cv_wnd);
    cv_open = 0;
}

/* ---- colores (0xRRGGBBAA) -------------------------------------------- */
static void col(uint32_t c) { glColor4ub((GLubyte)(c >> 24), (GLubyte)(c >> 16), (GLubyte)(c >> 8), (GLubyte)c); }

/* ==========================================================================
 *  Renderizador por lotes (2D)
 *  Antes, cada rectángulo, sprite o letra era un glBegin/glEnd: una orden al
 *  controlador por figura. Ahora las figuras se escriben en un arreglo de vértices
 *  (triángulos con posición, coordenada de textura y color) y se envían juntas con
 *  una sola llamada glDrawArrays. El lote se vacía sólo cuando hace falta:
 *    - al cambiar de textura (las figuras sin imagen usan una textura blanca 1x1),
 *    - al cambiar la matriz (cámara, 3D), al limpiar la pantalla y al presentar,
 *    - antes de cualquier llamada directa a OpenGL desde gfx.
 *  Si el controlador ofrece buffers de vértices (OpenGL 1.5, cargados con
 *  wglGetProcAddress) los datos se suben a un VBO; si no, se usan arreglos de
 *  vértices en memoria (OpenGL 1.1), que existen en cualquier Windows.
 * ========================================================================== */
typedef struct { float x, y, u, v; uint32_t c; } bvert;     /* 20 bytes; c en orden de bytes R,G,B,A */
#define BATCH_MAX (6 * 65536)
#define ATLAS_SIZE 2048                                     /* lado de cada página del atlas */                               /* vértices antes de vaciar sí o sí */
static bvert* bv; static int bv_n, bv_cap; static GLuint bv_tex, white_tex;
static int bv_is_page; static int is_page(GLuint tex);
static int64_t st_culled, st_last_culled;
static int64_t st_draws, st_verts, st_tex, st_last_draws, st_last_verts, st_last_tex;

typedef ptrdiff_t lich_glsizeiptr;
typedef void (APIENTRY *gl_genbuf_fn)(GLsizei, GLuint*);
typedef void (APIENTRY *gl_bindbuf_fn)(GLenum, GLuint);
typedef void (APIENTRY *gl_bufdata_fn)(GLenum, lich_glsizeiptr, const void*, GLenum);
static gl_bindbuf_fn p_bind_buffer; static gl_bufdata_fn p_buffer_data; static GLuint vbo; static int use_vbo;
#define LICH_GL_ARRAY_BUFFER 0x8892
#define LICH_GL_STREAM_DRAW 0x88E0

static void* gl_proc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    if (p == (void*)0 || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1) return NULL;
    return p;
}

static void batch_init(void) {
    if (!bv) { bv_cap = 6 * 4096; bv = (bvert*)malloc((size_t)bv_cap * sizeof *bv); }
    uint32_t w = 0xFFFFFFFFu;
    glGenTextures(1, &white_tex); glBindTexture(GL_TEXTURE_2D, white_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &w);
    bv_tex = white_tex;
    const char* novbo = getenv("LICH_GL_NO_VBO");
    gl_genbuf_fn gen = (gl_genbuf_fn)gl_proc("glGenBuffers");
    p_bind_buffer = (gl_bindbuf_fn)gl_proc("glBindBuffer");
    p_buffer_data = (gl_bufdata_fn)gl_proc("glBufferData");
    use_vbo = gen && p_bind_buffer && p_buffer_data && !(novbo && novbo[0] == '1');
    if (use_vbo) gen(1, &vbo);
}

/* modos de mezcla: 0 normal, 1 aditivo, 2 multiplicar, 3 pantalla */
static int cur_blend, bv_blend;
static GLuint cur_prog, bv_prog;                 /* shader del lote (0 = ninguno) */
static void prog_bind(GLuint prog, GLuint tex);
static void apply_blend(int b) {
    switch (b) {
        case 1: glBlendFunc(GL_SRC_ALPHA, GL_ONE); break;                     /* luz, fuego, brillos */
        case 2: glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA); break;     /* sombras, tintes */
        case 3: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); break;           /* aclarar */
        default: glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
    }
}
static void batch_flush(void) {
    if (bv_n == 0) return;
    if (bv_blend != 0) apply_blend(bv_blend);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, bv_tex);
    if (bv_prog) prog_bind(bv_prog, bv_tex);
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_TEXTURE_COORD_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
    const char* base = (const char*)bv;
    if (use_vbo) {
        p_bind_buffer(LICH_GL_ARRAY_BUFFER, vbo);
        p_buffer_data(LICH_GL_ARRAY_BUFFER, (lich_glsizeiptr)bv_n * (lich_glsizeiptr)sizeof(bvert), bv, LICH_GL_STREAM_DRAW);
        base = NULL;
    }
    glVertexPointer(2, GL_FLOAT, sizeof(bvert), base);
    glTexCoordPointer(2, GL_FLOAT, sizeof(bvert), base + 8);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(bvert), base + 16);
    glDrawArrays(GL_TRIANGLES, 0, bv_n);
    if (use_vbo) p_bind_buffer(LICH_GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
    glDisable(GL_TEXTURE_2D); glColor4ub(255, 255, 255, 255);   /* el 3D y gfx esperan esto */
    if (bv_blend != 0) apply_blend(0);
    if (bv_prog) prog_bind(0, 0);
    st_draws++; st_verts += bv_n; bv_n = 0;
}

static int64_t st_alloc_mark, st_last_allocs;
static void batch_end_frame(void) {
    int64_t a = lich_allocations(); st_last_allocs = a - st_alloc_mark; st_alloc_mark = a;
    st_last_draws = st_draws; st_last_verts = st_verts; st_last_tex = st_tex; st_last_culled = st_culled;
    st_draws = st_verts = st_tex = st_culled = 0;
}

/* Reserva n vértices dibujados con la textura tex (vacía el lote si cambia). */
/* ---- dibujo ordenado (sort_begin / sort_key / sort_end) --------------------------------
 * Mientras está activo, cada figura se guarda (con su clave capa + y, su textura y su
 * mezcla) en vez de ir al lote. sort_end las ordena (a igual clave, en el orden en que
 * se dibujaron) y las pasa al lote, que sigue agrupando las que comparten textura. */
typedef struct { double layer, y; int64_t seq; GLuint tex, prog; int blend; int start, n; } sort_item;
static int sorting; static double sort_layer, sort_y; static int64_t sort_seq;
static sort_item* s_items; static int s_n, s_cap; static bvert* s_v; static int s_vn, s_vcap;
static bvert* batch_get_direct(GLuint tex, int n);
static inline bvert* batch_get(GLuint tex, int n) {
    if (!sorting) return batch_get_direct(tex, n);
    if (s_n == s_cap) { s_cap = s_cap ? s_cap * 2 : 1024; s_items = (sort_item*)realloc(s_items, (size_t)s_cap * sizeof *s_items); }
    if (s_vn + n > s_vcap) { while (s_vn + n > s_vcap) s_vcap = s_vcap ? s_vcap * 2 : 6 * 1024; s_v = (bvert*)realloc(s_v, (size_t)s_vcap * sizeof *s_v); }
    sort_item* it = &s_items[s_n++];
    it->layer = sort_layer; it->y = sort_y; it->seq = sort_seq++; it->tex = tex; it->blend = cur_blend; it->prog = cur_prog; it->start = s_vn; it->n = n;
    bvert* p = s_v + s_vn; s_vn += n; return p;
}
static int sort_cmp(const void* a, const void* b) {
    const sort_item* x = (const sort_item*)a; const sort_item* y = (const sort_item*)b;
    if (x->layer != y->layer) return x->layer < y->layer ? -1 : 1;
    if (x->y != y->y) return x->y < y->y ? -1 : 1;
    return x->seq < y->seq ? -1 : (x->seq > y->seq);
}
void lich_cv_sort_begin(void) { sorting = 1; s_n = 0; s_vn = 0; sort_seq = 0; sort_layer = 0; sort_y = 0; }
void lich_cv_sort_key(double layer, double y) { sort_layer = layer; sort_y = y; }
void lich_cv_sort_end(void) {
    if (!sorting) return;
    sorting = 0;
    qsort(s_items, (size_t)s_n, sizeof *s_items, sort_cmp);
    int keep = cur_blend; GLuint keep_p = cur_prog;
    for (int i = 0; i < s_n; i++) {
        sort_item* it = &s_items[i];
        cur_blend = it->blend; cur_prog = it->prog;
        memcpy(batch_get_direct(it->tex, it->n), s_v + it->start, (size_t)it->n * sizeof(bvert));
    }
    cur_blend = keep; cur_prog = keep_p; s_n = 0; s_vn = 0;
}
void lich_cv_blend(int64_t mode) { cur_blend = (mode >= 0 && mode <= 3) ? (int)mode : 0; }
int64_t lich_cv_get_blend(void) { return cur_blend; }

static inline bvert* batch_get_direct(GLuint tex, int n) {
    if (tex != bv_tex || cur_blend != bv_blend || cur_prog != bv_prog) {
        batch_flush();
        if (tex != bv_tex) { bv_tex = tex; bv_is_page = is_page(tex); st_tex++; }
        bv_blend = cur_blend; bv_prog = cur_prog;
    }
    if (bv_n + n > bv_cap) {
        if (bv_n + n > BATCH_MAX) batch_flush();
        while (bv_n + n > bv_cap) bv_cap *= 2;
        bv = (bvert*)realloc(bv, (size_t)bv_cap * sizeof *bv);
    }
    bvert* p = bv + bv_n; bv_n += n; return p;
}


/* ---- recorte (culling) ---------------------------------------------------------------
 * Lo que queda entero fuera de la zona visible no se envía a la GPU: se descarta aquí,
 * antes de escribir sus vértices. La zona visible es la pantalla o, con cámara, el
 * rectángulo del mundo que la cámara ve (si la cámara gira, el rectángulo que lo
 * contiene). Si un motor cambia las matrices con OpenGL directo (gfx) o se dibuja en
 * 3D, el recorte se apaga hasta el siguiente fotograma, porque ya no sabemos qué se ve. */
static int cull_on = 1; static double vx0, vy0, vx1, vy1;
static double view_stack[8][4]; static int view_depth;
static void view_screen(void) { cull_on = 1; view_depth = 0; vx0 = 0; vy0 = 0; vx1 = tg_lw; vy1 = tg_lh; }
static inline int culled(double x0, double y0, double x1, double y1) {
    if (x1 < vx0 || x0 > vx1 || y1 < vy0 || y0 > vy1) { st_culled++; return 1; }
    return 0;
}
void lich_cv_nocull(void) { cull_on = 0; }
double lich_cv_view_left(void) { return vx0; }
double lich_cv_view_top(void) { return vy0; }
double lich_cv_view_right(void) { return vx1; }
double lich_cv_view_bottom(void) { return vy1; }
bool lich_cv_visible(double x, double y, double w, double h) { return !cull_on || !(x + w < vx0 || x > vx1 || y + h < vy0 || y > vy1); }
int64_t lich_cv_stat_culled(void) { return st_last_culled; }
static inline double mn(double a, double b) { return a < b ? a : b; }
static inline double mx(double a, double b) { return a > b ? a : b; }
#define MIN4(a, b, c, d) mn(mn(a, b), mn(c, d))
#define MAX4(a, b, c, d) mx(mx(a, b), mx(c, d))

/* 0xRRGGBBAA -> bytes R,G,B,A en memoria */
static inline uint32_t pack(uint32_t c) {
    return ((c >> 24) & 0xFF) | (((c >> 16) & 0xFF) << 8) | (((c >> 8) & 0xFF) << 16) | ((c & 0xFF) << 24);
}
static inline void vtx(bvert* v, double x, double y, float u, float w, uint32_t c) { v->x = (float)x; v->y = (float)y; v->u = u; v->v = w; v->c = c; }

/* Cuadrilátero con esquinas en orden (sup. izq., sup. der., inf. der., inf. izq.) */
static void quad(GLuint tex, double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3,
                 float u0, float v0, float u1, float v1, uint32_t c) {
    if (cull_on && culled(MIN4(x0, x1, x2, x3), MIN4(y0, y1, y2, y3), MAX4(x0, x1, x2, x3), MAX4(y0, y1, y2, y3))) return;
    bvert* v = batch_get(tex, 6); uint32_t k = pack(c);
    vtx(v + 0, x0, y0, u0, v0, k); vtx(v + 1, x1, y1, u1, v0, k); vtx(v + 2, x2, y2, u1, v1, k);
    vtx(v + 3, x0, y0, u0, v0, k); vtx(v + 4, x2, y2, u1, v1, k); vtx(v + 5, x3, y3, u0, v1, k);
}
/* Figuras sin imagen: si el lote actual usa una página del atlas, se dibujan con su
 * cuadrito blanco (sin vaciar el lote); si no, con la textura blanca de 1x1. */
static GLuint shape_tex(float* uv) {
    if (bv_is_page) { *uv = 1.5f / ATLAS_SIZE; return bv_tex; }
    *uv = 0.5f; return white_tex;
}
static void tri_white(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t k) {
    if (cull_on && culled(mn(x1, mn(x2, x3)), mn(y1, mn(y2, y3)), mx(x1, mx(x2, x3)), mx(y1, mx(y2, y3)))) return;
    float uv; GLuint t = shape_tex(&uv);
    bvert* v = batch_get(t, 3);
    vtx(v + 0, x1, y1, uv, uv, k); vtx(v + 1, x2, y2, uv, uv, k); vtx(v + 2, x3, y3, uv, uv, k);
}
static void quad_white(double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c) {
    float uv; GLuint t = shape_tex(&uv);
    quad(t, x0, y0, x1, y1, x2, y2, x3, y3, uv, uv, uv, uv, c);
}

void lich_cv_flush(void) { batch_flush(); }
int64_t lich_cv_stat_draws(void) { return st_last_draws; }
int64_t lich_cv_stat_verts(void) { return st_last_verts; }
int64_t lich_cv_stat_tex(void) { return st_last_tex; }
int64_t lich_cv_stat_allocs(void) { return st_last_allocs; }

void lich_cv_clear(uint32_t c) {
    batch_flush();
    glClearColor(((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
/* El rectángulo es la figura más usada: camino corto (recorte sin girar, 6 vértices directos). */
void lich_cv_rect(double x, double y, double w, double h, uint32_t c) {
    double x1 = x + w, y1 = y + h;
    if (cull_on) {
        double ax = x < x1 ? x : x1, bx = x < x1 ? x1 : x, ay = y < y1 ? y : y1, by = y < y1 ? y1 : y;
        if (culled(ax, ay, bx, by)) return;
    }
    float uv; GLuint t = shape_tex(&uv);
    bvert* v = batch_get(t, 6); uint32_t k = pack(c);
    float fx0 = (float)x, fy0 = (float)y, fx1 = (float)x1, fy1 = (float)y1;
    v[0] = (bvert){ fx0, fy0, uv, uv, k }; v[1] = (bvert){ fx1, fy0, uv, uv, k }; v[2] = (bvert){ fx1, fy1, uv, uv, k };
    v[3] = (bvert){ fx0, fy0, uv, uv, k }; v[4] = (bvert){ fx1, fy1, uv, uv, k }; v[5] = (bvert){ fx0, fy1, uv, uv, k };
}
void lich_cv_line(double x1, double y1, double x2, double y2, double th, uint32_t c) {
    double dx = x2 - x1, dy = y2 - y1, l = sqrt(dx * dx + dy * dy); if (l <= 0) return;
    double nx = -dy / l * th * 0.5, ny = dx / l * th * 0.5;
    quad_white(x1 + nx, y1 + ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, x1 - nx, y1 - ny, c);
}
void lich_cv_rect_lines(double x, double y, double w, double h, double th, uint32_t c) {
    lich_cv_rect(x, y, w, th, c); lich_cv_rect(x, y + h - th, w, th, c);
    lich_cv_rect(x, y + th, th, h - 2 * th, c); lich_cv_rect(x + w - th, y + th, th, h - 2 * th, c);
}
static int segs(double r) { int n = (int)(r * 0.9) + 12; return n > 96 ? 96 : n; }
/* Tabla de cos/sin para cada número de segmentos (12..96), calculada una sola vez: con
 * miles de círculos por fotograma, el seno y el coseno eran lo más caro del dibujo. */
static float* circ_tab[97];
static const float* circle_table(int n) {
    if (!circ_tab[n]) {
        float* t = (float*)malloc(sizeof(float) * 2 * (n + 1));
        for (int i = 0; i <= n; i++) { double a = i * 6.283185307179586 / n; t[i * 2] = (float)cos(a); t[i * 2 + 1] = (float)sin(a); }
        circ_tab[n] = t;
    }
    return circ_tab[n];
}
void lich_cv_circle(double x, double y, double r, uint32_t c) {
    if (cull_on && culled(x - r, y - r, x + r, y + r)) return;
    int n = segs(r); uint32_t k = pack(c);
    float uv; GLuint t = shape_tex(&uv);
    bvert* v = batch_get(t, n * 3);
    const float* tb = circle_table(n);
    double px = x + r, py = y;
    for (int i = 1; i <= n; i++) {
        double qx = x + tb[i * 2] * r, qy = y + tb[i * 2 + 1] * r;
        vtx(v++, x, y, uv, uv, k); vtx(v++, px, py, uv, uv, k); vtx(v++, qx, qy, uv, uv, k);
        px = qx; py = qy;
    }
}
void lich_cv_circle_lines(double x, double y, double r, double th, uint32_t c) {
    if (cull_on && culled(x - r, y - r, x + r, y + r)) return;
    int n = segs(r);
    const float* tb = circle_table(n);
    double ox = x + r, oy = y, ix = x + r - th, iy = y;
    for (int i = 1; i <= n; i++) {
        double ca = tb[i * 2], sa = tb[i * 2 + 1];
        double ox2 = x + ca * r, oy2 = y + sa * r, ix2 = x + ca * (r - th), iy2 = y + sa * (r - th);
        quad_white(ox, oy, ox2, oy2, ix2, iy2, ix, iy, c);
        ox = ox2; oy = oy2; ix = ix2; iy = iy2;
    }
}
void lich_cv_round_rect(double x, double y, double w, double h, double r, uint32_t c) {
    if (r * 2 > w) r = w / 2; if (r * 2 > h) r = h / 2;
    if (r <= 0.5) { lich_cv_rect(x, y, w, h, c); return; }
    double px[36], py[36]; int n = 0;
    double cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    for (int k = 0; k < 4; k++) for (int i = 0; i <= 8; i++) {
        double ang = (-90.0 + k * 90.0 + i * 90.0 / 8) * 3.141592653589793 / 180;
        px[n] = cx[k] + cos(ang) * r; py[n] = cy[k] + sin(ang) * r; n++;
    }
    uint32_t kk = pack(c); double mx = x + w / 2, my = y + h / 2;      /* abanico desde el centro (la figura es convexa) */
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; tri_white(mx, my, px[i], py[i], px[j], py[j], kk); }
}
void lich_cv_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c) {
    tri_white(x1, y1, x2, y2, x3, y3, pack(c));
}

/* ---- formas (comunes a los dos backends: ver lich_shapes.h) -------------------------- */
static void shape_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c1, uint32_t c2, uint32_t c3) {
    if (cull_on && culled(mn(x1, mn(x2, x3)), mn(y1, mn(y2, y3)), mx(x1, mx(x2, x3)), mx(y1, mx(y2, y3)))) return;
    float uv; GLuint t = shape_tex(&uv);
    bvert* v = batch_get(t, 3);
    vtx(v + 0, x1, y1, uv, uv, pack(c1)); vtx(v + 1, x2, y2, uv, uv, pack(c2)); vtx(v + 2, x3, y3, uv, uv, pack(c3));
}
static int shape_cull(double x0, double y0, double x1, double y1) { return cull_on && culled(x0, y0, x1, y1); }
/* ==========================================================================
 *  Atlas de texturas automático
 *  Las imágenes pequeñas (hasta 1024x1024) y las letras no van cada una en su
 *  textura: se colocan juntas en "páginas" de 2048x2048. Así un sprite, otro
 *  sprite distinto, un texto y un rectángulo pueden ir en el MISMO lote (una sola
 *  llamada de dibujo), porque todos usan la misma textura. Cada página guarda en
 *  la esquina un cuadrito blanco: las figuras sin imagen lo usan para no tener
 *  que cambiar de textura. Hay páginas nítidas (pixel art) y suaves (fotos).
 *  Cada imagen lleva un borde de 1 píxel copiado de su propio borde, para que al
 *  escalar o girar no se cuelen píxeles de la imagen vecina.
 * ========================================================================== */
#define ATLAS_MAX_ITEM 1024
typedef struct { GLuint id; int smooth; int x, y, shelf_h; } atlas_page;
static atlas_page* pages; static int npages, cpages;

static int is_page(GLuint tex) { for (int i = 0; i < npages; i++) if (pages[i].id == tex) return 1; return 0; }

static atlas_page* new_page(int smooth) {
    if (npages == cpages) { cpages = cpages ? cpages * 2 : 4; pages = (atlas_page*)realloc(pages, (size_t)cpages * sizeof *pages); }
    atlas_page* pg = &pages[npages++]; memset(pg, 0, sizeof *pg); pg->smooth = smooth;
    batch_flush();
    glGenTextures(1, &pg->id); glBindTexture(GL_TEXTURE_2D, pg->id);
    GLint f = smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    /* sin datos iniciales: cada hueco se rellena entero al usarlo (imagen + borde, o letras) */
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, ATLAS_SIZE, ATLAS_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    uint32_t white[9]; for (int i = 0; i < 9; i++) white[i] = 0xFFFFFFFFu;
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 3, 3, GL_RGBA, GL_UNSIGNED_BYTE, white);
    pg->x = 3; pg->y = 0; pg->shelf_h = 3;
    return pg;
}

/* Busca hueco de w x h en una página (estantes: filas de alto variable). */
static atlas_page* atlas_alloc(int w, int h, int smooth, int* ox, int* oy) {
    if (w > ATLAS_MAX_ITEM || h > ATLAS_MAX_ITEM) return NULL;
    for (int i = 0; i < npages; i++) {
        atlas_page* pg = &pages[i];
        if (pg->smooth != smooth) continue;
        if (pg->x + w > ATLAS_SIZE) { pg->y += pg->shelf_h; pg->x = 0; pg->shelf_h = 0; }
        if (pg->y + h > ATLAS_SIZE) continue;
        *ox = pg->x; *oy = pg->y; pg->x += w; if (h > pg->shelf_h) pg->shelf_h = h;
        return pg;
    }
    atlas_page* pg = new_page(smooth);
    if (pg->x + w > ATLAS_SIZE) { pg->y += pg->shelf_h; pg->x = 0; pg->shelf_h = 0; }
    *ox = pg->x; *oy = pg->y; pg->x += w; if (h > pg->shelf_h) pg->shelf_h = h;
    return pg;
}

/* ---- texto: atlas de glifos antialiasados generados con GDI ---------------- */
typedef struct { int size; GLuint tex; int tw, th, cw, ch, pw, ph, ascent; float adv[256];
                 GLuint tex2; int dyn_cp[256]; float dyn_adv[256]; int ndyn;
                 int ox, oy, ox2, oy2, ptw, pth; int fam;
                 uint32_t* kern_key; float* kern_val; int nkern; } font_t;   /* parejas de kerning ordenadas */   /* posición en el atlas y tamaño de su textura */   /* tex2: glifos Unicode bajo demanda */
/* 32 símbolos extra además de Latin-1 */
static const int extra_cp[32] = { 0x2665, 0x2605, 0x2606, 0x25CF, 0x25CB, 0x25A0, 0x25B2, 0x25BC, 0x25C0, 0x25B6, 0x2713, 0x2717,
    0x2022, 0x2026, 0x2190, 0x2191, 0x2192, 0x2193, 0x20AC, 0x2122, 0x2660, 0x201C, 0x201D, 0x266A, 0x2600, 0x2014, 0x26A1,
    0x2764, 0x2716, 0x2714, 0x221E, 0x2013 };
static int glyph_index(int cp) {
    if (cp >= 32 && cp <= 255) return cp - 32;
    for (int i = 0; i < 32; i++) if (extra_cp[i] == cp) return 224 + i;
    return (int)('?' - 32);
}
static font_t** fonts; static int nfonts, cfonts;          /* tabla que crece sola: sin límite de tamaños */
/* Familias de letra: 0 = Segoe UI (la de siempre); las demás, archivos .ttf/.otf cargados
 * con game.load_font. sharp = sin suavizado (fuentes de píxeles). */
typedef struct { wchar_t name[64]; int sharp; } fam_t;
static fam_t* fams; static int nfams, cfams;
static void fams_init(void) {
    if (nfams) return;
    cfams = 8; fams = (fam_t*)calloc((size_t)cfams, sizeof *fams);
    wcscpy(fams[0].name, L"Segoe UI"); nfams = 1;
}
static int pot(int v) { int p = 1; while (p < v) p <<= 1; return p; }

static font_t* get_font2(int fam, int size) {
    fams_init();
    if (fam < 0 || fam >= nfams) fam = 0;
    if (size < 6) size = 6; if (size > 160) size = 160;
    for (int i = 0; i < nfonts; i++) if (fonts[i]->size == size && fonts[i]->fam == fam) return fonts[i];
    if (nfonts == cfonts) { cfonts = cfonts ? cfonts * 2 : 8; fonts = (font_t**)realloc(fonts, (size_t)cfonts * sizeof *fonts); }
    font_t* f = (font_t*)calloc(1, sizeof *f); fonts[nfonts++] = f; f->size = size; f->fam = fam;
    DWORD quality = fams[fam].sharp ? NONANTIALIASED_QUALITY : ANTIALIASED_QUALITY;
    HFONT hf = CreateFontW(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           quality, DEFAULT_PITCH | FF_SWISS, fams[fam].name);
    HDC mdc = CreateCompatibleDC(NULL); HGDIOBJ old = SelectObject(mdc, hf);
    TEXTMETRICW tm; GetTextMetricsW(mdc, &tm);
    f->ascent = tm.tmAscent; f->ch = tm.tmHeight + 2; f->cw = tm.tmMaxCharWidth + 2;
    f->pw = f->cw + 6; f->ph = f->ch + 6; f->tw = pot(f->pw * 16); f->th = pot(f->ph * 16);
    BITMAPINFO bi = {0}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = f->tw;
    bi.bmiHeader.biHeight = -f->th; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits; HBITMAP bmp = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ oldb = SelectObject(mdc, bmp);
    memset(bits, 0, (size_t)f->tw * f->th * 4);
    SetBkMode(mdc, TRANSPARENT); SetTextColor(mdc, RGB(255, 255, 255));
    HFONT hsym = CreateFontW(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Symbol");
    for (int i = 0; i < 256; i++) {
        if (i == 224) SelectObject(mdc, hsym);
        wchar_t ch = (wchar_t)(i < 224 ? 32 + i : extra_cp[i - 224]); int cx = (i % 16) * f->pw + 2, cy = (i / 16) * f->ph + 2;
        TextOutW(mdc, cx + 1, cy + 1, &ch, 1);
        SIZE sz; GetTextExtentPoint32W(mdc, &ch, 1, &sz); f->adv[i] = (float)sz.cx;
    }
    SelectObject(mdc, hf); DeleteObject(hsym);
    /* kerning: cuánto se acercan o separan parejas como "Te" o "AV" (sólo en text_ex) */
    DWORD np = GetKerningPairsW(mdc, 0, NULL);
    if (np > 0) {
        KERNINGPAIR* kp = (KERNINGPAIR*)malloc(sizeof(KERNINGPAIR) * np);
        np = GetKerningPairsW(mdc, np, kp);
        f->kern_key = (uint32_t*)malloc(sizeof(uint32_t) * np); f->kern_val = (float*)malloc(sizeof(float) * np);
        for (DWORD i = 0; i < np; i++) if (kp[i].iKernAmount) {
            uint32_t key = ((uint32_t)kp[i].wFirst << 16) | kp[i].wSecond; int j = f->nkern++;
            while (j > 0 && f->kern_key[j - 1] > key) { f->kern_key[j] = f->kern_key[j - 1]; f->kern_val[j] = f->kern_val[j - 1]; j--; }
            f->kern_key[j] = key; f->kern_val[j] = (float)kp[i].iKernAmount;
        }
        free(kp);
    }
    GdiFlush();
    unsigned char* px = (unsigned char*)bits;
    for (int i = 0; i < f->tw * f->th; i++) { unsigned char a = px[i * 4 + 1]; px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 255; px[i * 4 + 3] = a; }
    atlas_page* pg = atlas_alloc(f->tw, f->th, 0, &f->ox, &f->oy);
    batch_flush();
    if (pg) {
        f->tex = pg->id; f->ptw = f->pth = ATLAS_SIZE;
        glBindTexture(GL_TEXTURE_2D, f->tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, f->ox, f->oy, f->tw, f->th, GL_RGBA, GL_UNSIGNED_BYTE, px);
    } else {                                   /* letras enormes: textura propia */
        f->ox = f->oy = 0; f->ptw = f->tw; f->pth = f->th;
        glGenTextures(1, &f->tex); glBindTexture(GL_TEXTURE_2D, f->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, f->tw, f->th, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    SelectObject(mdc, oldb); SelectObject(mdc, old); DeleteObject(bmp); DeleteObject(hf); DeleteDC(mdc);
    return f;
}
static font_t* get_font(int size) { return get_font2(0, size); }

static int next_cp(const char* s, int64_t n, int64_t* i) {
    unsigned char c = (unsigned char)s[*i]; int cp; int len;
    if (c < 0x80) { cp = c; len = 1; } else if ((c >> 5) == 6) { cp = c & 31; len = 2; }
    else if ((c >> 4) == 14) { cp = c & 15; len = 3; } else { cp = c & 7; len = 4; }
    for (int k = 1; k < len && *i + k < n; k++) cp = (cp << 6) | ((unsigned char)s[*i + k] & 63);
    *i += len; return cp;
}

/* ---- glifos fuera de Latin-1 (griego, cirílico, flechas, CJK, símbolos...) ----
 * Se rasterizan la primera vez que aparecen en una segunda textura de 16x16 celdas
 * por tamaño de letra, probando varias fuentes hasta encontrar una que tenga el glifo. */
static int dyn_slot(font_t* f, int cp) {
    for (int i = 0; i < f->ndyn; i++) if (f->dyn_cp[i] == cp) return i;
    if (f->ndyn >= 256) return -1;
    static const wchar_t* fuentes[] = { L"Segoe UI", L"Segoe UI Symbol", L"Segoe UI Emoji", L"Microsoft YaHei", L"Malgun Gothic", L"Yu Gothic", L"Nirmala UI", L"Ebrima" };
    wchar_t wc[2]; int nwc = 1;
    if (cp > 0xFFFF) { int v = cp - 0x10000; wc[0] = (wchar_t)(0xD800 + (v >> 10)); wc[1] = (wchar_t)(0xDC00 + (v & 0x3FF)); nwc = 2; }
    else wc[0] = (wchar_t)cp;
    HDC mdc = CreateCompatibleDC(NULL);
    HFONT elegida = NULL;
    int nf = (int)(sizeof fuentes / sizeof fuentes[0]);
    for (int k = -1; k < nf && !elegida; k++) {                /* primero, la familia de la fuente */
        if (k == -1 && f->fam == 0) continue;
        const wchar_t* nombre = k < 0 ? fams[f->fam].name : fuentes[k];
        DWORD quality = (k < 0 && fams[f->fam].sharp) ? NONANTIALIASED_QUALITY : ANTIALIASED_QUALITY;
        HFONT hf = CreateFontW(-f->size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               quality, DEFAULT_PITCH | FF_SWISS, nombre);
        HGDIOBJ o = SelectObject(mdc, hf);
        WORD gi[2] = { 0xFFFF, 0xFFFF };
        GetGlyphIndicesW(mdc, wc, nwc, gi, GGI_MARK_NONEXISTING_GLYPHS);
        SelectObject(mdc, o);
        if (gi[0] != 0xFFFF) elegida = hf; else DeleteObject(hf);
    }
    if (!elegida) { DeleteDC(mdc); return -1; }
    int pw = f->pw, ph = f->ph;
    BITMAPINFO bi = {0}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = pw;
    bi.bmiHeader.biHeight = -ph; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits; HBITMAP bmp = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ ob = SelectObject(mdc, bmp), of = SelectObject(mdc, elegida);
    memset(bits, 0, (size_t)pw * ph * 4);
    SetBkMode(mdc, TRANSPARENT); SetTextColor(mdc, RGB(255, 255, 255));
    TextOutW(mdc, 3, 3, wc, nwc);
    SIZE sz; GetTextExtentPoint32W(mdc, wc, nwc, &sz);
    GdiFlush();
    unsigned char* px = (unsigned char*)bits;
    for (int i = 0; i < pw * ph; i++) { unsigned char a = px[i * 4 + 1]; px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 255; px[i * 4 + 3] = a; }
    batch_flush();
    if (!f->tex2) {
        void* zero = calloc((size_t)f->tw * f->th, 4);
        atlas_page* pg = (f->ptw == ATLAS_SIZE) ? atlas_alloc(f->tw, f->th, 0, &f->ox2, &f->oy2) : NULL;
        if (pg) {
            f->tex2 = pg->id; glBindTexture(GL_TEXTURE_2D, f->tex2);
            glTexSubImage2D(GL_TEXTURE_2D, 0, f->ox2, f->oy2, f->tw, f->th, GL_RGBA, GL_UNSIGNED_BYTE, zero);
        } else {
            f->ox2 = f->oy2 = 0;
            glGenTextures(1, &f->tex2); glBindTexture(GL_TEXTURE_2D, f->tex2);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, f->tw, f->th, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero);
        }
        free(zero);
    }
    int slot = f->ndyn++;
    glBindTexture(GL_TEXTURE_2D, f->tex2);
    glTexSubImage2D(GL_TEXTURE_2D, 0, f->ox2 + (slot % 16) * pw, f->oy2 + (slot / 16) * ph, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, px);
    f->dyn_cp[slot] = cp; f->dyn_adv[slot] = (float)sz.cx;
    SelectObject(mdc, of); SelectObject(mdc, ob); DeleteObject(bmp); DeleteObject(elegida); DeleteDC(mdc);
    return slot;
}

static int is_base(int cp) {
    if (cp >= 32 && cp <= 255) return 1;
    for (int i = 0; i < 32; i++) if (extra_cp[i] == cp) return 1;
    return 0;
}

static float advance_of(font_t* f, int cp) {
    if (is_base(cp)) return f->adv[glyph_index(cp)];
    int d = dyn_slot(f, cp);
    return d >= 0 ? f->dyn_adv[d] : f->adv[glyph_index('?')];
}

/* Dibuja una letra con su esquina superior izquierda en (pen, line_y). */
static void draw_glyph(font_t* f, int cp, double pen, double line_y, uint32_t c) {
    if (cp == ' ') return;
    int base = is_base(cp), d = base ? -1 : dyn_slot(f, cp);
    int dyn = !base && d >= 0;
    int gi = base ? glyph_index(cp) : (d >= 0 ? d : glyph_index('?'));
    double adv = dyn ? f->dyn_adv[gi] : f->adv[gi];
    GLuint tex = dyn ? f->tex2 : f->tex;
    int bx = dyn ? f->ox2 : f->ox, by = dyn ? f->oy2 : f->oy;
    float u0 = (float)((bx + (gi % 16) * f->pw + 2) / (double)f->ptw), v0 = (float)((by + (gi / 16) * f->ph + 2) / (double)f->pth);
    /* el cuadro de cada letra mide su avance + 4 px, no el ancho de la letra más
     * ancha: menos píxeles que pintar (la GPU era el cuello de botella del texto) */
    double gw = adv + 4 < f->cw ? adv + 4 : f->cw;
    float u1 = u0 + (float)(gw / (double)f->ptw), v1 = v0 + (float)(f->ch / (double)f->pth);
    double gx = pen - 1, gy = line_y - 1;
    quad(tex, gx, gy, gx + gw, gy, gx + gw, gy + f->ch, gx, gy + f->ch, u0, v0, u1, v1, c);
}

void lich_cv_text(lich_str s, double x, double y, double size, uint32_t c) {
    font_t* f = get_font((int)(size + 0.5));
    for (int64_t i = 0; i < s.len;) {               /* rasterizar los glifos nuevos antes de dibujar */
        int cp = next_cp(s.ptr, s.len, &i);
        if (cp != '\n' && !is_base(cp)) dyn_slot(f, cp);
    }
    /* primero las letras base y luego las de la segunda textura: menos cambios de textura */
    for (int pass = 0; pass < 2; pass++) {
        double pen = x, line_y = y;
        for (int64_t i = 0; i < s.len;) {
            int cp = next_cp(s.ptr, s.len, &i);
            if (cp == '\n') { pen = x; line_y += f->ch; continue; }
            int dyn = !is_base(cp) && dyn_slot(f, cp) >= 0;
            if (dyn == pass) draw_glyph(f, cp, pen, line_y, c);
            pen += advance_of(f, cp);
        }
    }
}

/* Funciones que usa el texto con formato (lich_text.h). fid = familia de letra. */
static double txt_adv(int fid, double size, int cp) { return advance_of(get_font2(fid, (int)(size + 0.5)), cp); }
static double txt_line_h(int fid, double size) { return get_font2(fid, (int)(size + 0.5))->ch; }
static double txt_kern(int fid, double size, int a, int b) {
    if (a > 0xFFFF || b > 0xFFFF || a <= 0) return 0;
    font_t* f = get_font2(fid, (int)(size + 0.5));
    uint32_t key = ((uint32_t)a << 16) | (uint32_t)b; int lo = 0, hi = f->nkern - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (f->kern_key[m] == key) return f->kern_val[m]; if (f->kern_key[m] < key) lo = m + 1; else hi = m - 1; }
    return 0;
}
static void txt_glyph(int fid, double size, int cp, double x, double y, uint32_t c) { draw_glyph(get_font2(fid, (int)(size + 0.5)), cp, x, y, c); }
static int txt_next_cp(const char* s, int64_t n, int64_t* i) { return next_cp(s, n, i); }
#include "lich_text.h"

/* game.load_font: registra el archivo sólo para este programa y lee el nombre de su
 * familia (tabla 'name' del archivo TrueType/OpenType) para poder pedírsela a Windows. */
static int ttf_family(const char* path, wchar_t* out, int cap) {
    FILE* fp = fopen(path, "rb"); if (!fp) return 0;
    fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
    unsigned char* d = (unsigned char*)malloc((size_t)n); size_t got = fread(d, 1, (size_t)n, fp); fclose(fp);
    #define U16(o) ((int)((o) + 1 < (long)got ? (d[o] << 8) | d[(o) + 1] : 0))
    #define U32(o) ((unsigned)((o) + 3 < (long)got ? ((unsigned)d[o] << 24) | (d[(o) + 1] << 16) | (d[(o) + 2] << 8) | d[(o) + 3] : 0))
    int ok = 0, ntab = U16(4);
    for (int t = 0; t < ntab && !ok; t++) {
        long rec = 12 + t * 16;
        if (memcmp(d + rec, "name", 4) != 0) continue;
        long off = U32(rec + 8), cnt = U16(off + 2), sto = off + U16(off + 4);
        int best = -1, best_score = -1;
        for (int r = 0; r < cnt; r++) {
            long nr = off + 6 + r * 12;
            int plat = U16(nr), enc = U16(nr + 2), lang = U16(nr + 4), nid = U16(nr + 6);
            if (nid != 1) continue;
            int score = plat == 3 && (enc == 1 || enc == 0) ? (lang == 0x409 ? 3 : 2) : plat == 1 ? 1 : 0;
            if (score > best_score) { best_score = score; best = r; }
        }
        if (best >= 0) {
            long nr = off + 6 + best * 12; int plat = U16(nr), len = U16(nr + 8); long so = sto + U16(nr + 10);
            int k = 0;
            if (plat == 3) for (int i = 0; i + 1 < len && k < cap - 1; i += 2) out[k++] = (wchar_t)U16(so + i);
            else for (int i = 0; i < len && k < cap - 1; i++) out[k++] = (wchar_t)d[so + i];
            out[k] = 0; ok = k > 0;
        }
    }
    #undef U16
    #undef U32
    free(d); return ok;
}
int64_t lich_cv_font_load(lich_str path, bool sharp) {
    fams_init();
    wchar_t fam[64];
    if (!ttf_family(lich_str_cstr(path), fam, 64)) return -1;
    if (AddFontResourceExW(widen(path), FR_PRIVATE, 0) == 0) return -1;
    for (int i = 1; i < nfams; i++) if (!wcscmp(fams[i].name, fam) && fams[i].sharp == (int)sharp) return i;
    if (nfams == cfams) { cfams *= 2; fams = (fam_t*)realloc(fams, (size_t)cfams * sizeof *fams); }
    wcscpy(fams[nfams].name, fam); fams[nfams].sharp = sharp;
    return nfams++;
}
double lich_cv_text_width(lich_str s, double size) {
    font_t* f = get_font((int)(size + 0.5)); double w = 0, best = 0;
    for (int64_t i = 0; i < s.len;) { int cp = next_cp(s.ptr, s.len, &i); if (cp == '\n') { if (w > best) best = w; w = 0; continue; }
        w += advance_of(f, cp); }
    return w > best ? w : best;
}

/* ---- texturas / imágenes ------------------------------------------------- */
/* id: textura de OpenGL (una página del atlas o una propia); (ox, oy): esquina de la
 * imagen dentro de ella; tw x th: tamaño de esa textura (para las coordenadas u, v). */
typedef struct { GLuint id; int w, h, tw, th, ox, oy, page, smooth; GLuint fbo, depth; int flipv; } tex_t;
static tex_t* texs; static int ntex = 1, ctex;              /* tabla que crece sola: sin límite de imágenes */
static int default_smooth;                                  /* game.default_filter */
void lich_cv_default_filter(bool smooth) { default_smooth = smooth; }

/* Sube la imagen (bytes R,G,B,A, w x h) a un hueco del atlas con un borde de 1 píxel
 * repetido, o a una textura propia si es demasiado grande. */
static void tex_place(tex_t* t, const unsigned char* rgba, int smooth) {
    int w = t->w, h = t->h, ox, oy;
    t->smooth = smooth;
    batch_flush();
    atlas_page* pg = atlas_alloc(w + 2, h + 2, smooth, &ox, &oy);
    if (pg) {
        unsigned char* buf = (unsigned char*)malloc((size_t)(w + 2) * (h + 2) * 4);
        for (int y = -1; y <= h; y++) for (int x = -1; x <= w; x++) {
            int sx = x < 0 ? 0 : x >= w ? w - 1 : x, sy = y < 0 ? 0 : y >= h ? h - 1 : y;
            memcpy(buf + ((size_t)(y + 1) * (w + 2) + (x + 1)) * 4, rgba + ((size_t)sy * w + sx) * 4, 4);
        }
        glBindTexture(GL_TEXTURE_2D, pg->id);
        glTexSubImage2D(GL_TEXTURE_2D, 0, ox, oy, w + 2, h + 2, GL_RGBA, GL_UNSIGNED_BYTE, buf);
        free(buf);
        t->id = pg->id; t->ox = ox + 1; t->oy = oy + 1; t->tw = t->th = ATLAS_SIZE; t->page = (int)(pg - pages);
        return;
    }
    t->tw = pot(w); t->th = pot(h); t->ox = t->oy = 0; t->page = -1;
    unsigned char* buf = (unsigned char*)calloc((size_t)t->tw * t->th, 4);
    for (int y = 0; y < h; y++) memcpy(buf + (size_t)y * t->tw * 4, rgba + (size_t)y * w * 4, (size_t)w * 4);
    glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
    GLint f = smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->tw, t->th, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    free(buf);
}

int64_t lich_cv_texture_pixels(int64_t w, int64_t h, const uint32_t* rgba) {
    if (w <= 0 || h <= 0) return 0;
    if (ntex >= ctex) { ctex = ctex ? ctex * 2 : 256; texs = (tex_t*)realloc(texs, (size_t)ctex * sizeof *texs); }
    tex_t* t = &texs[ntex]; memset(t, 0, sizeof *t); t->w = (int)w; t->h = (int)h;
    unsigned char* buf = (unsigned char*)malloc((size_t)w * h * 4);
    for (int64_t i = 0; i < w * h; i++) {
        uint32_t p = rgba[i]; unsigned char* d = buf + i * 4;
        d[0] = p >> 24; d[1] = p >> 16; d[2] = p >> 8; d[3] = p;
    }
    tex_place(t, buf, default_smooth);
    free(buf); return ntex++;
}
/* ---- descodificar imágenes (sin OpenGL: se puede hacer en otro hilo) ------------ */
static uint32_t* bmp_decode(const char* path, int* ow, int* oh) {
    FILE* f = fopen(path, "rb"); if (!f) return NULL;
    unsigned char hd[54]; if (fread(hd, 1, 54, f) != 54 || hd[0] != 'B' || hd[1] != 'M') { fclose(f); return NULL; }
    int off, w, h; short bpp; memcpy(&off, hd + 10, 4); memcpy(&w, hd + 18, 4); memcpy(&h, hd + 22, 4); memcpy(&bpp, hd + 28, 2);
    if ((bpp != 24 && bpp != 32) || w <= 0 || h == 0) { fclose(f); return NULL; }
    int flip = h > 0; if (h < 0) h = -h;
    int rowb = ((w * bpp / 8) + 3) & ~3; unsigned char* row = (unsigned char*)malloc(rowb);
    uint32_t* px = (uint32_t*)malloc((size_t)w * h * 4); fseek(f, off, SEEK_SET);
    for (int y = 0; y < h; y++) {
        if (fread(row, 1, rowb, f) != (size_t)rowb) break;
        int ty = flip ? h - 1 - y : y;
        for (int x = 0; x < w; x++) {
            unsigned char* p = row + x * (bpp / 8); unsigned a = bpp == 32 ? p[3] : 255;
            px[ty * w + x] = ((uint32_t)p[2] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[0] << 8) | a;
        }
    }
    fclose(f); free(row);
    *ow = w; *oh = h; return px;
}
/* JPEG, GIF, TIFF... con WIC (Windows Imaging Component), que viene con Windows. Se carga
 * en tiempo de ejecución (ole32) para no añadir bibliotecas al enlazar. Cada hilo usa su
 * propia "fábrica" de WIC (así sirve también para la carga en segundo plano). */
static const GUID L_CLSID_WICImagingFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID L_IID_IWICImagingFactory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
static const GUID L_WICPixelFormat32bppRGBA = {0xf5c7ad2d, 0x6a8d, 0x43dd, {0xa7, 0xa8, 0xa2, 0x99, 0x35, 0x26, 0x1a, 0xe9}};
typedef HRESULT (WINAPI *co_init_fn)(LPVOID, DWORD);
typedef HRESULT (WINAPI *co_create_fn)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
static LICH_TLS IWICImagingFactory* wic;
static uint32_t* wic_decode(const char* path, int* ow, int* oh) {
    if (!wic) {
        HMODULE ole = LoadLibraryA("ole32.dll"); if (!ole) return NULL;
        co_init_fn init = (co_init_fn)(void*)GetProcAddress(ole, "CoInitializeEx");
        co_create_fn create = (co_create_fn)(void*)GetProcAddress(ole, "CoCreateInstance");
        if (!init || !create) return NULL;
        init(NULL, 0x2 /* COINIT_APARTMENTTHREADED */);
        if (FAILED(create(&L_CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &L_IID_IWICImagingFactory, (LPVOID*)&wic))) { wic = NULL; return NULL; }
    }
    int wn = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    wchar_t* wp = (wchar_t*)malloc(sizeof(wchar_t) * wn); MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, wn);
    IWICBitmapDecoder* dec = NULL; IWICBitmapFrameDecode* frame = NULL; IWICFormatConverter* conv = NULL; uint32_t* px = NULL;
    HRESULT hr = IWICImagingFactory_CreateDecoderFromFilename(wic, wp, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec);
    free(wp);
    if (FAILED(hr)) return NULL;
    if (SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame)) && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(wic, &conv)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource*)frame, &L_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0; IWICFormatConverter_GetSize(conv, &w, &h);
        if (w > 0 && h > 0) {
            unsigned char* buf = (unsigned char*)malloc((size_t)w * h * 4);
            if (SUCCEEDED(IWICFormatConverter_CopyPixels(conv, NULL, w * 4, w * h * 4, buf))) {
                px = (uint32_t*)malloc((size_t)w * h * 4);
                for (size_t i = 0; i < (size_t)w * h; i++) { unsigned char* p = buf + i * 4; px[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
                *ow = (int)w; *oh = (int)h;
            }
            free(buf);
        }
    }
    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    IWICBitmapDecoder_Release(dec);
    return px;
}
/* Descodifica PNG (propio), BMP (propio) o JPG/GIF/TIF (WIC) a píxeles 0xRRGGBBAA. */
static uint32_t* image_decode(const char* path, int* w, int* h) {
    FILE* f = fopen(path, "rb"); if (!f) return NULL;
    unsigned char sig[8] = {0}; size_t got = fread(sig, 1, 8, f);
    if (got == 8 && sig[0] == 137 && sig[1] == 'P') {
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t* d = (uint8_t*)malloc((size_t)n); size_t r = fread(d, 1, (size_t)n, f); fclose(f);
        uint32_t* px = lich_png_decode(d, r, w, h); free(d); return px;
    }
    fclose(f);
    if (got >= 2 && sig[0] == 'B' && sig[1] == 'M') return bmp_decode(path, w, h);
    return wic_decode(path, w, h);
}
int64_t lich_cv_texture_load(lich_str path) {
    int w = 0, h = 0; uint32_t* px = image_decode(lich_str_cstr(path), &w, &h);
    if (!px) return 0;
    int64_t id = lich_cv_texture_pixels(w, h, px); free(px); return id;
}
/* Recarga en caliente: la imagen `id` pasa a tener los píxeles del archivo (mismo id, así
 * todo lo que la usa ve la nueva). */
bool lich_cv_texture_replace(int64_t id, lich_str path) {
    if (id <= 0 || id >= ntex || texs[id].fbo) return false;
    int w = 0, h = 0; uint32_t* px = image_decode(lich_str_cstr(path), &w, &h);
    if (!px) return false;
    tex_t* t = &texs[id]; int smooth = t->smooth;
    batch_flush();
    if (t->page < 0 && t->id) glDeleteTextures(1, &t->id);   /* en el atlas, el hueco viejo se queda sin usar */
    memset(t, 0, sizeof *t); t->w = w; t->h = h;
    unsigned char* buf = (unsigned char*)malloc((size_t)w * h * 4);
    for (int64_t i = 0; i < (int64_t)w * h; i++) { uint32_t p = px[i]; buf[i * 4] = p >> 24; buf[i * 4 + 1] = p >> 16; buf[i * 4 + 2] = p >> 8; buf[i * 4 + 3] = p; }
    tex_place(t, buf, smooth);
    free(buf); free(px);
    return true;
}

/* ---- carga en segundo plano ---------------------------------------------------------
 * Un hilo descodifica las imágenes (y lee los textos) mientras el juego sigue; el hilo
 * principal sólo sube a la GPU lo ya descodificado (res_pump), poco a poco. */
typedef struct { char* path; int kind; volatile int state; uint32_t* px; int w, h; char* text; int64_t tlen; int64_t result; } res_job;
static res_job* rjobs; static int64_t nrjobs, crjobs; static CRITICAL_SECTION rlock; static HANDLE rthread, revent; static int rinit;
static DWORD WINAPI res_worker(LPVOID p) {
    (void)p;
    for (;;) {
        WaitForSingleObject(revent, 200);
        for (;;) {
            res_job* j = NULL; int64_t k;
            EnterCriticalSection(&rlock);
            for (k = 0; k < nrjobs; k++) if (rjobs[k].state == 0) { j = &rjobs[k]; j->state = 3; break; }   /* 3 = trabajando */
            char* path = j ? j->path : NULL; int kind = j ? j->kind : 0;
            LeaveCriticalSection(&rlock);
            if (!j) break;
            uint32_t* px = NULL; int w = 0, h = 0; char* text = NULL; int64_t tlen = 0;
            if (kind == 0) px = image_decode(path, &w, &h);
            else {
                FILE* f = fopen(path, "rb");
                if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); text = (char*)malloc((size_t)n + 1);
                         tlen = (int64_t)fread(text, 1, (size_t)n, f); text[tlen] = 0; fclose(f); }
            }
            EnterCriticalSection(&rlock);
            j = &rjobs[k];                     /* la tabla pudo crecer: volver a buscarla */
            j->px = px; j->w = w; j->h = h; j->text = text; j->tlen = tlen;
            j->state = (px || text) ? 1 : -1;
            LeaveCriticalSection(&rlock);
        }
    }
    return 0;
}
/* Pide cargar un archivo: kind 0 imagen, 2 texto. Devuelve el número de trabajo. */
int64_t lich_res_job(lich_str path, int64_t kind) {
    if (!rinit) { InitializeCriticalSection(&rlock); revent = CreateEventA(NULL, FALSE, FALSE, NULL); rthread = CreateThread(NULL, 0, res_worker, NULL, 0, NULL); rinit = 1; }
    EnterCriticalSection(&rlock);
    if (nrjobs == crjobs) { crjobs = crjobs ? crjobs * 2 : 32; rjobs = (res_job*)realloc(rjobs, (size_t)crjobs * sizeof *rjobs); }
    res_job* j = &rjobs[nrjobs]; memset(j, 0, sizeof *j);
    j->path = _strdup(lich_str_cstr(path)); j->kind = (int)kind;
    int64_t id = nrjobs++;
    LeaveCriticalSection(&rlock);
    SetEvent(revent);
    return id + 1;
}
/* Estado: 0 en cola, 3 descodificando, 1 listo para subir, 2 hecho, -1 falló. */
int64_t lich_res_state(int64_t id) {
    if (id <= 0 || id > nrjobs) return -1;
    EnterCriticalSection(&rlock); int st = rjobs[id - 1].state; LeaveCriticalSection(&rlock);
    return st == 3 ? 0 : st;
}
/* Sube a la GPU como mucho `max` imágenes ya descodificadas. Devuelve cuántas quedan sin terminar. */
int64_t lich_res_pump(int64_t max) {
    if (!rinit) return 0;
    int64_t pendientes = 0, hechos = 0;
    for (int64_t k = 0; k < nrjobs; k++) {
        EnterCriticalSection(&rlock);
        res_job j = rjobs[k];
        LeaveCriticalSection(&rlock);
        if (j.state == 0 || j.state == 3) { pendientes++; continue; }
        if (j.state != 1 || j.kind != 0) continue;
        if (hechos >= max) { pendientes++; continue; }
        int64_t tid = lich_cv_texture_pixels(j.w, j.h, j.px);
        free(j.px);
        EnterCriticalSection(&rlock); rjobs[k].px = NULL; rjobs[k].result = tid; rjobs[k].state = tid > 0 ? 2 : -1; LeaveCriticalSection(&rlock);
        hechos++;
    }
    return pendientes;
}
int64_t lich_res_result(int64_t id) { return (id > 0 && id <= nrjobs) ? rjobs[id - 1].result : 0; }
lich_str lich_res_text(int64_t id) {
    if (id <= 0 || id > nrjobs) return LICH_S("");
    EnterCriticalSection(&rlock);
    res_job* j = &rjobs[id - 1]; lich_str r = LICH_S("");
    if (j->state == 1 && j->kind == 2) { r = lich_str_own((lich_str){ j->text, j->tlen, 1 }); free(j->text); j->text = NULL; j->state = 2; }
    LeaveCriticalSection(&rlock);
    return r;
}
void lich_cv_texture_filter(int64_t id, bool smooth) {
    if (id <= 0 || id >= ntex) return;
    tex_t* t = &texs[id];
    if (t->smooth == (int)smooth) return;
    batch_flush();
    if (t->page < 0) {                         /* textura propia: basta con cambiar el filtro */
        t->smooth = smooth;
        glBindTexture(GL_TEXTURE_2D, t->id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        return;
    }
    /* en el atlas: se copia la imagen a una página con el otro filtro (pasa una vez) */
    unsigned char* page = (unsigned char*)malloc((size_t)ATLAS_SIZE * ATLAS_SIZE * 4);
    glBindTexture(GL_TEXTURE_2D, t->id);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, page);
    unsigned char* img = (unsigned char*)malloc((size_t)t->w * t->h * 4);
    for (int y = 0; y < t->h; y++) memcpy(img + (size_t)y * t->w * 4, page + ((size_t)(t->oy + y) * ATLAS_SIZE + t->ox) * 4, (size_t)t->w * 4);
    free(page);
    tex_place(t, img, smooth);
    free(img);
}
/* imagen con rotación (grados, alrededor del centro), escala y espejo: las esquinas se giran aquí */
/* Como image_ex, pero el punto (cx, cy) es el "origen" de la imagen: (0, 0) su esquina
 * superior izquierda, (0.5, 0.5) su centro, (0.5, 1) el centro de sus pies. Gira y escala
 * alrededor de ese punto. */
void lich_cv_image_ex2(int64_t id, double sx, double sy, double sw, double sh, double cx, double cy, double w, double h,
                      double rot, bool flip_x, bool flip_y, uint32_t tint, double ox, double oy) {
    if (id <= 0 || id >= ntex) return; tex_t* t = &texs[id];
    float u0 = (float)((t->ox + sx) / t->tw), v0 = (float)((t->oy + sy) / t->th);
    float u1 = (float)((t->ox + sx + sw) / t->tw), v1 = (float)((t->oy + sy + sh) / t->th);
    if (t->flipv) { v0 = 1 - v0; v1 = 1 - v1; }        /* lienzo: su textura está boca abajo */
    if (flip_x) { float k = u0; u0 = u1; u1 = k; }
    if (flip_y) { float k = v0; v0 = v1; v1 = k; }
    double l = -ox * w, r = (1 - ox) * w, tp = -oy * h, bt = (1 - oy) * h;
    if (rot == 0) {
        quad(t->id, cx + l, cy + tp, cx + r, cy + tp, cx + r, cy + bt, cx + l, cy + bt, u0, v0, u1, v1, tint);
        return;
    }
    double a = rot * 3.141592653589793 / 180, ca = cos(a), sa = sin(a);
    #define RX(px, py) (cx + (px) * ca - (py) * sa)
    #define RY(px, py) (cy + (px) * sa + (py) * ca)
    quad(t->id, RX(l, tp), RY(l, tp), RX(r, tp), RY(r, tp), RX(r, bt), RY(r, bt), RX(l, bt), RY(l, bt), u0, v0, u1, v1, tint);
    #undef RX
    #undef RY
}
void lich_cv_image_ex(int64_t id, double sx, double sy, double sw, double sh, double cx, double cy, double w, double h,
                     double rot, bool flip_x, bool flip_y, uint32_t tint) {
    if (id <= 0 || id >= ntex) return; tex_t* t = &texs[id];
    float u0 = (float)((t->ox + sx) / t->tw), v0 = (float)((t->oy + sy) / t->th);
    float u1 = (float)((t->ox + sx + sw) / t->tw), v1 = (float)((t->oy + sy + sh) / t->th);
    if (t->flipv) { v0 = 1 - v0; v1 = 1 - v1; }        /* lienzo: su textura está boca abajo */
    if (flip_x) { float k = u0; u0 = u1; u1 = k; }
    if (flip_y) { float k = v0; v0 = v1; v1 = k; }
    double hw = w / 2, hh = h / 2;
    if (rot == 0) {
        quad(t->id, cx - hw, cy - hh, cx + hw, cy - hh, cx + hw, cy + hh, cx - hw, cy + hh, u0, v0, u1, v1, tint);
        return;
    }
    double a = rot * 3.141592653589793 / 180, ca = cos(a), sa = sin(a);
    #define RX(px, py) (cx + (px) * ca - (py) * sa)
    #define RY(px, py) (cy + (px) * sa + (py) * ca)
    quad(t->id, RX(-hw, -hh), RY(-hw, -hh), RX(hw, -hh), RY(hw, -hh), RX(hw, hh), RY(hw, hh), RX(-hw, hh), RY(-hw, hh),
         u0, v0, u1, v1, tint);
    #undef RX
    #undef RY
}
/* ==========================================================================
 *  Shaders 2D
 *  Un shader de Lich es una función GLSL  vec4 effect(vec4 color, sampler2D tex, vec2 uv)
 *  que decide el color de cada píxel de lo que se dibuje mientras esté activo. Aquí se
 *  le añade lo demás (versión de GLSL, variables y main) para que el mismo código sirva
 *  también con raylib, que usa otra versión de GLSL. Siempre tiene:
 *    time    segundos de juego     texel   tamaño de un píxel de la textura (1/ancho, 1/alto)
 *  y las variables uniform que declares tú, que se cambian con shader.set(...).
 * ========================================================================== */
typedef GLuint (APIENTRY *gl_create_shader_fn)(GLenum);
typedef void (APIENTRY *gl_shader_source_fn)(GLuint, GLsizei, const char* const*, const GLint*);
typedef void (APIENTRY *gl_uint_fn)(GLuint);
typedef void (APIENTRY *gl_getiv_fn)(GLuint, GLenum, GLint*);
typedef void (APIENTRY *gl_log_fn)(GLuint, GLsizei, GLsizei*, char*);
typedef GLuint (APIENTRY *gl_create_prog_fn)(void);
typedef void (APIENTRY *gl_attach_fn)(GLuint, GLuint);
typedef GLint (APIENTRY *gl_uniloc_fn)(GLuint, const char*);
typedef void (APIENTRY *gl_u1i_fn)(GLint, GLint);
typedef void (APIENTRY *gl_u1f_fn)(GLint, GLfloat);
typedef void (APIENTRY *gl_u2f_fn)(GLint, GLfloat, GLfloat);
typedef void (APIENTRY *gl_u4f_fn)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
static gl_create_shader_fn p_create_shader; static gl_shader_source_fn p_shader_source; static gl_uint_fn p_compile, p_link, p_use;
static gl_getiv_fn p_shader_iv, p_prog_iv; static gl_log_fn p_shader_log, p_prog_log; static gl_create_prog_fn p_create_prog;
static gl_attach_fn p_attach; static gl_uniloc_fn p_uniloc; static gl_u1i_fn p_u1i; static gl_u1f_fn p_u1f; static gl_u2f_fn p_u2f; static gl_u4f_fn p_u4f;
static int sh_tried, sh_ok;
static char sh_error[2048];
#define L_FRAGMENT_SHADER 0x8B30
#define L_VERTEX_SHADER 0x8B31
#define L_COMPILE_STATUS 0x8B81
#define L_LINK_STATUS 0x8B82

static int sh_load(void) {
    if (sh_tried) return sh_ok;
    sh_tried = 1;
    p_create_shader = (gl_create_shader_fn)gl_proc("glCreateShader"); p_shader_source = (gl_shader_source_fn)gl_proc("glShaderSource");
    p_compile = (gl_uint_fn)gl_proc("glCompileShader"); p_link = (gl_uint_fn)gl_proc("glLinkProgram"); p_use = (gl_uint_fn)gl_proc("glUseProgram");
    p_shader_iv = (gl_getiv_fn)gl_proc("glGetShaderiv"); p_prog_iv = (gl_getiv_fn)gl_proc("glGetProgramiv");
    p_shader_log = (gl_log_fn)gl_proc("glGetShaderInfoLog"); p_prog_log = (gl_log_fn)gl_proc("glGetProgramInfoLog");
    p_create_prog = (gl_create_prog_fn)gl_proc("glCreateProgram"); p_attach = (gl_attach_fn)gl_proc("glAttachShader");
    p_uniloc = (gl_uniloc_fn)gl_proc("glGetUniformLocation"); p_u1i = (gl_u1i_fn)gl_proc("glUniform1i");
    p_u1f = (gl_u1f_fn)gl_proc("glUniform1f"); p_u2f = (gl_u2f_fn)gl_proc("glUniform2f"); p_u4f = (gl_u4f_fn)gl_proc("glUniform4f");
    sh_ok = p_create_shader && p_shader_source && p_compile && p_link && p_use && p_shader_iv && p_prog_iv && p_shader_log &&
            p_prog_log && p_create_prog && p_attach && p_uniloc && p_u1i && p_u1f && p_u2f && p_u4f;
    return sh_ok;
}
static const char* SH_VERT =
    "#version 120\n"
    "varying vec2 uv; varying vec4 color;\n"
    "void main() { uv = gl_MultiTexCoord0.xy; color = gl_Color; gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex; }\n";
static const char* SH_FRAG_HEAD =
    "#version 120\n"
    "uniform sampler2D tex; uniform float time; uniform vec2 texel;\n"
    "varying vec2 uv; varying vec4 color;\n"
    "#line 0\n";
static const char* SH_FRAG_MAIN = "\nvoid main() { gl_FragColor = effect(color, tex, uv); }\n";

static GLuint sh_compile(GLenum kind, const char* a, const char* b, const char* c) {
    GLuint sh = p_create_shader(kind); const char* src[3] = { a, b, c };
    p_shader_source(sh, 3, src, NULL); p_compile(sh);
    GLint ok = 0; p_shader_iv(sh, L_COMPILE_STATUS, &ok);
    if (!ok) { p_shader_log(sh, sizeof sh_error, NULL, sh_error); return 0; }
    return sh;
}
int64_t lich_cv_shader_new(lich_str code) {
    sh_error[0] = 0;
    if (!cv_open) { snprintf(sh_error, sizeof sh_error, "abre la ventana (game.open) antes de crear shaders"); return 0; }
    if (!sh_load()) { snprintf(sh_error, sizeof sh_error, "tu tarjeta gráfica no admite shaders (OpenGL 2.0)"); return 0; }
    batch_flush();
    GLuint vs = sh_compile(L_VERTEX_SHADER, SH_VERT, "", "");
    if (!vs) return 0;
    GLuint fs = sh_compile(L_FRAGMENT_SHADER, SH_FRAG_HEAD, lich_str_cstr(code), SH_FRAG_MAIN);
    if (!fs) return 0;
    GLuint pr = p_create_prog(); p_attach(pr, vs); p_attach(pr, fs); p_link(pr);
    GLint ok = 0; p_prog_iv(pr, L_LINK_STATUS, &ok);
    if (!ok) { p_prog_log(pr, sizeof sh_error, NULL, sh_error); return 0; }
    return (int64_t)pr;
}
lich_str lich_cv_shader_error(void) { return lich_str_from_cstr(sh_error); }
void lich_cv_shader_use(int64_t prog) { cur_prog = (GLuint)(prog > 0 ? prog : 0); }
static void prog_bind(GLuint prog, GLuint tex) {
    if (!sh_ok) return;
    p_use(prog);
    if (!prog) return;
    p_u1i(p_uniloc(prog, "tex"), 0);
    p_u1f(p_uniloc(prog, "time"), (float)g_time);
    double tw = 1, th = 1;
    if (is_page(tex)) tw = th = ATLAS_SIZE;
    else for (int i = 1; i < ntex; i++) if (texs[i].id == tex) { tw = texs[i].tw; th = texs[i].th; break; }
    p_u2f(p_uniloc(prog, "texel"), (float)(1.0 / tw), (float)(1.0 / th));
}
/* Cambiar una variable del shader: si hay figuras pendientes con él, se dibujan antes
 * (con el valor anterior). */
static void sh_prep(int64_t prog) { if (bv_prog == (GLuint)prog) batch_flush(); p_use((GLuint)prog); }
void lich_cv_shader_set1(int64_t prog, lich_str name, double v) {
    if (prog <= 0 || !sh_ok) return; sh_prep(prog); p_u1f(p_uniloc((GLuint)prog, lich_str_cstr(name)), (float)v); p_use(0);
}
void lich_cv_shader_set2(int64_t prog, lich_str name, double x, double y) {
    if (prog <= 0 || !sh_ok) return; sh_prep(prog); p_u2f(p_uniloc((GLuint)prog, lich_str_cstr(name)), (float)x, (float)y); p_use(0);
}
void lich_cv_shader_set_color(int64_t prog, lich_str name, uint32_t c) {
    if (prog <= 0 || !sh_ok) return; sh_prep(prog);
    p_u4f(p_uniloc((GLuint)prog, lich_str_cstr(name)), ((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f);
    p_use(0);
}

/* ==========================================================================
 *  Destinos de dibujo: lienzos (render a textura), resolución virtual y efectos
 *  Un lienzo es una imagen en la que se puede dibujar (un "framebuffer" de OpenGL).
 *  La resolución virtual dibuja todo el juego en un lienzo interno de, por ejemplo,
 *  320x180 y al presentar lo amplía a la ventana por un número entero (píxeles
 *  cuadrados, nítidos) con bandas negras. El pixelado usa la misma idea con un
 *  lienzo más pequeño. Si el controlador no tiene framebuffers, los lienzos no se
 *  crean (ok() es false) y la resolución virtual se hace escalando sin lienzo.
 * ========================================================================== */
typedef void (APIENTRY *fb_gen_fn)(GLsizei, GLuint*);
typedef void (APIENTRY *fb_bind_fn)(GLenum, GLuint);
typedef void (APIENTRY *fb_tex_fn)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum (APIENTRY *fb_status_fn)(GLenum);
typedef void (APIENTRY *rb_storage_fn)(GLenum, GLenum, GLsizei, GLsizei);
typedef void (APIENTRY *fb_rb_fn)(GLenum, GLenum, GLenum, GLuint);
static fb_gen_fn p_gen_fb, p_gen_rb; static fb_bind_fn p_bind_fb, p_bind_rb; static fb_tex_fn p_fb_tex;
static fb_status_fn p_fb_status; static rb_storage_fn p_rb_storage; static fb_rb_fn p_fb_rb; static int fb_tried, fb_ok;
#define L_FRAMEBUFFER 0x8D40
#define L_RENDERBUFFER 0x8D41
#define L_COLOR_ATTACHMENT0 0x8CE0
#define L_DEPTH_ATTACHMENT 0x8D00
#define L_FRAMEBUFFER_COMPLETE 0x8CD5
#define L_DEPTH_COMPONENT24 0x81A6

static int fb_load(void) {
    if (fb_tried) return fb_ok;
    fb_tried = 1;
    p_gen_fb = (fb_gen_fn)gl_proc("glGenFramebuffers"); p_bind_fb = (fb_bind_fn)gl_proc("glBindFramebuffer");
    p_fb_tex = (fb_tex_fn)gl_proc("glFramebufferTexture2D"); p_fb_status = (fb_status_fn)gl_proc("glCheckFramebufferStatus");
    p_gen_rb = (fb_gen_fn)gl_proc("glGenRenderbuffers"); p_bind_rb = (fb_bind_fn)gl_proc("glBindRenderbuffer");
    p_rb_storage = (rb_storage_fn)gl_proc("glRenderbufferStorage"); p_fb_rb = (fb_rb_fn)gl_proc("glFramebufferRenderbuffer");
    fb_ok = p_gen_fb && p_bind_fb && p_fb_tex && p_fb_status && p_gen_rb && p_bind_rb && p_rb_storage && p_fb_rb;
    return fb_ok;
}

/* Crea (o rehace con otro tamaño) el framebuffer de una textura de la tabla. */
static int fb_make(tex_t* t, int w, int h) {
    if (!fb_load()) return 0;
    batch_flush();
    if (!t->id) glGenTextures(1, &t->id);
    glBindTexture(GL_TEXTURE_2D, t->id);
    GLint f = t->smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    if (!t->fbo) p_gen_fb(1, &t->fbo);
    if (!t->depth) p_gen_rb(1, &t->depth);
    p_bind_rb(L_RENDERBUFFER, t->depth); p_rb_storage(L_RENDERBUFFER, L_DEPTH_COMPONENT24, w, h);
    p_bind_fb(L_FRAMEBUFFER, t->fbo);
    p_fb_tex(L_FRAMEBUFFER, L_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->id, 0);
    p_fb_rb(L_FRAMEBUFFER, L_DEPTH_ATTACHMENT, L_RENDERBUFFER, t->depth);
    int ok = p_fb_status(L_FRAMEBUFFER) == L_FRAMEBUFFER_COMPLETE;
    glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    p_bind_fb(L_FRAMEBUFFER, tg_fbo);
    t->w = t->tw = w; t->h = t->th = h; t->ox = t->oy = 0; t->page = -1; t->flipv = 1;
    return ok;
}
static void bind_target(GLuint fbo, int vw, int vh, int lw, int lh) {
    batch_flush();
    tg_fbo = fbo; tg_vw = vw; tg_vh = vh; tg_lw = lw; tg_lh = lh; tg_ox = tg_oy = 0;
    if (fb_ok) p_bind_fb(L_FRAMEBUFFER, fbo);
    cv_project2d();
}

/* ---- lienzos -------------------------------------------------------------------- */
typedef struct { GLuint fbo; int vw, vh, lw, lh, ox, oy; double vx0, vy0, vx1, vy1; int cull; } saved_target;
static saved_target tg_stack[16]; static int tg_depth;
int64_t lich_cv_canvas_new(int64_t w, int64_t h) {
    if (w <= 0 || h <= 0 || !cv_open) return 0;
    if (ntex >= ctex) { ctex = ctex ? ctex * 2 : 256; texs = (tex_t*)realloc(texs, (size_t)ctex * sizeof *texs); }
    tex_t* t = &texs[ntex]; memset(t, 0, sizeof *t);
    if (!fb_make(t, (int)w, (int)h)) return 0;
    return ntex++;
}
bool lich_cv_canvas_begin(int64_t id) {
    if (id <= 0 || id >= ntex || !texs[id].fbo || tg_depth >= 16) return false;
    lich_cv_sort_end(); batch_flush();
    saved_target* sv = &tg_stack[tg_depth++];
    sv->fbo = tg_fbo; sv->vw = tg_vw; sv->vh = tg_vh; sv->lw = tg_lw; sv->lh = tg_lh; sv->ox = tg_ox; sv->oy = tg_oy;
    sv->vx0 = vx0; sv->vy0 = vy0; sv->vx1 = vx1; sv->vy1 = vy1; sv->cull = cull_on;
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glMatrixMode(GL_MODELVIEW); glPushMatrix();
    tex_t* t = &texs[id];
    bind_target(t->fbo, t->w, t->h, t->w, t->h);
    return true;
}
void lich_cv_canvas_end(void) {
    if (tg_depth <= 0) return;
    lich_cv_sort_end(); batch_flush();
    saved_target* sv = &tg_stack[--tg_depth];
    tg_fbo = sv->fbo; tg_vw = sv->vw; tg_vh = sv->vh; tg_lw = sv->lw; tg_lh = sv->lh; tg_ox = sv->ox; tg_oy = sv->oy;
    if (fb_ok) p_bind_fb(L_FRAMEBUFFER, tg_fbo);
    glViewport(tg_ox, tg_oy, tg_vw, tg_vh);
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix();
    vx0 = sv->vx0; vy0 = sv->vy0; vx1 = sv->vx1; vy1 = sv->vy1; cull_on = sv->cull;
}
/* Limpia el lienzo actual (o la pantalla) dejando transparente: para lienzos que se
 * reutilizan. game.clear() pone color opaco. */
void lich_cv_clear_transparent(void) { batch_flush(); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }

static int rg_depth; void lich_cv_region_end(void);      /* regiones: más abajo */
/* ---- pantalla virtual, pixelado y efectos -------------------------------------- */
static int virt_w, virt_h, pix_n = 1;
static tex_t scr_tex; static int scr_tw, scr_th;
static uint32_t fx_fade_c; static double fx_fade_a, fx_vignette;
static uint32_t fx_flash_c; static double fx_flash_dur, fx_flash_t;

void lich_cv_virtual_size(int64_t w, int64_t h) { virt_w = w > 0 ? (int)w : 0; virt_h = h > 0 ? (int)h : 0; }
void lich_cv_screen_fade(uint32_t c, double a) { fx_fade_c = c; fx_fade_a = a < 0 ? 0 : a > 1 ? 1 : a; }
void lich_cv_screen_flash(uint32_t c, double secs) { fx_flash_c = c; fx_flash_dur = secs > 0 ? secs : 0; fx_flash_t = 0; }
void lich_cv_screen_vignette(double s) { fx_vignette = s < 0 ? 0 : s > 1 ? 1 : s; }
void lich_cv_screen_pixelate(int64_t n) { pix_n = n < 1 ? 1 : (int)n; }

/* Al empezar cada fotograma: decide el tamaño lógico y si hace falta el lienzo interno. */
static void screen_begin_frame(void) {
    tg_depth = 0;
    int lw = virt_w ? virt_w : cv_w, lh = virt_h ? virt_h : cv_h;
    scr_lw = lw; scr_lh = lh;
    /* dónde se ve en la ventana: con virtual, escala entera y centrado; si no, toda */
    if (virt_w) {
        int k = cv_w / lw < cv_h / lh ? cv_w / lw : cv_h / lh;
        if (k < 1) {                                       /* ventana más pequeña que la virtual */
            double kk = (double)cv_w / lw < (double)cv_h / lh ? (double)cv_w / lw : (double)cv_h / lh;
            comp_w = lw * kk; comp_h = lh * kk;
        } else { comp_w = lw * k; comp_h = lh * k; }
        comp_x = (int)((cv_w - comp_w) / 2); comp_y = (int)((cv_h - comp_h) / 2);
    } else { comp_x = comp_y = 0; comp_w = cv_w; comp_h = cv_h; }
    int need = (virt_w || pix_n > 1) && fb_load();
    if (need) {
        int tw = lw / pix_n, th = lh / pix_n; if (tw < 1) tw = 1; if (th < 1) th = 1;
        if (tw != scr_tw || th != scr_th) { scr_tex.smooth = 0; fb_make(&scr_tex, tw, th); scr_tw = tw; scr_th = th; }
        tg_fbo = scr_tex.fbo; tg_vw = tw; tg_vh = th; tg_ox = tg_oy = 0;
        if (fb_ok) p_bind_fb(L_FRAMEBUFFER, tg_fbo);
    } else {
        tg_fbo = 0; if (fb_ok) p_bind_fb(L_FRAMEBUFFER, 0);
        if (virt_w) {                                       /* sin framebuffers: escalar el viewport */
            tg_vw = (int)comp_w; tg_vh = (int)comp_h; tg_ox = (int)comp_x; tg_oy = cv_h - (int)comp_y - (int)comp_h;
        } else { tg_vw = cv_w; tg_vh = cv_h; tg_ox = tg_oy = 0; }
    }
    tg_lw = lw; tg_lh = lh;
}

/* Cuadros de color sobre toda la ventana (en coordenadas de ventana). */
static void window_space(void) {
    glViewport(0, 0, cv_w, cv_h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, cv_w, cv_h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    cull_on = 0;
}
static void screen_present(void) {
    while (rg_depth > 0) lich_cv_region_end();
    while (tg_depth > 0) lich_cv_canvas_end();
    if (tg_fbo) {                                          /* componer el lienzo interno en la ventana */
        batch_flush();
        p_bind_fb(L_FRAMEBUFFER, 0); tg_fbo = 0;
        window_space();
        glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        quad(scr_tex.id, comp_x, comp_y, comp_x + comp_w, comp_y, comp_x + comp_w, comp_y + comp_h, comp_x, comp_y + comp_h,
             0, 1, 1, 0, 0xFFFFFFFFu);
    } else if (fx_vignette > 0 || fx_fade_a > 0 || fx_flash_dur > 0) {
        batch_flush(); window_space();
    }
    if (fx_vignette > 0) {                                 /* viñeta: oscurece los bordes con una rejilla de degradados */
        const int GX = 16, GY = 9; uint32_t base = 0x00000000u;
        for (int j = 0; j < GY; j++) for (int i = 0; i < GX; i++) {
            double xs[2] = { comp_x + comp_w * i / GX, comp_x + comp_w * (i + 1) / GX }, ys[2] = { comp_y + comp_h * j / GY, comp_y + comp_h * (j + 1) / GY };
            uint32_t k[4];
            for (int q = 0; q < 4; q++) {
                double u = (double)(i + (q == 1 || q == 2)) / GX * 2 - 1, v = (double)(j + (q >= 2)) / GY * 2 - 1;
                double d = sqrt(u * u + v * v) / 1.4142, a = (d - 0.35) / 0.65; if (a < 0) a = 0; if (a > 1) a = 1;
                a = a * a * fx_vignette; k[q] = base | (uint32_t)(a * 255);
            }
            shape_tri(xs[0], ys[0], xs[1], ys[0], xs[1], ys[1], k[0], k[1], k[2]);
            shape_tri(xs[0], ys[0], xs[1], ys[1], xs[0], ys[1], k[0], k[2], k[3]);
        }
    }
    if (fx_fade_a > 0) lich_cv_rect(0, 0, cv_w, cv_h, (fx_fade_c & 0xFFFFFF00u) | (uint32_t)(fx_fade_a * (fx_fade_c & 255)));
    if (fx_flash_dur > 0) {
        double a = 1 - fx_flash_t / fx_flash_dur;
        if (a <= 0) fx_flash_dur = 0;
        else lich_cv_rect(0, 0, cv_w, cv_h, (fx_flash_c & 0xFFFFFF00u) | (uint32_t)(a * (fx_flash_c & 255)));
        fx_flash_t += t_dt;
    }
    batch_flush();
}

/* ---- regiones (pantalla dividida) ------------------------------------------------
 * Dibujar sólo en un rectángulo de la pantalla, con sus propias coordenadas 0..w, 0..h:
 * la cámara se centra en él. Para pantalla dividida y minimapas sin lienzo. */
typedef struct { int vw, vh, lw, lh, ox, oy; double vx0, vy0, vx1, vy1; int cull; } saved_region;
static saved_region rg_stack[8];
void lich_cv_region_begin(double x, double y, double w, double h) {
    if (rg_depth >= 8 || w <= 0 || h <= 0) return;
    lich_cv_sort_end(); batch_flush();
    saved_region* r = &rg_stack[rg_depth++];
    r->vw = tg_vw; r->vh = tg_vh; r->lw = tg_lw; r->lh = tg_lh; r->ox = tg_ox; r->oy = tg_oy;
    r->vx0 = vx0; r->vy0 = vy0; r->vx1 = vx1; r->vy1 = vy1; r->cull = cull_on;
    double sx = (double)tg_vw / tg_lw, sy = (double)tg_vh / tg_lh;
    int px = tg_ox + (int)(x * sx + 0.5), pw = (int)(w * sx + 0.5), ph = (int)(h * sy + 0.5);
    int py = tg_oy + (int)((tg_lh - (y + h)) * sy + 0.5);
    tg_ox = px; tg_oy = py; tg_vw = pw; tg_vh = ph; tg_lw = (int)w; tg_lh = (int)h;
    glEnable(GL_SCISSOR_TEST); glScissor(px, py, pw, ph);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glMatrixMode(GL_MODELVIEW); glPushMatrix();
    cv_project2d();
}
void lich_cv_region_end(void) {
    if (rg_depth <= 0) return;
    lich_cv_sort_end(); batch_flush();
    saved_region* r = &rg_stack[--rg_depth];
    tg_vw = r->vw; tg_vh = r->vh; tg_lw = r->lw; tg_lh = r->lh; tg_ox = r->ox; tg_oy = r->oy;
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glViewport(tg_ox, tg_oy, tg_vw, tg_vh);
    if (rg_depth == 0) glDisable(GL_SCISSOR_TEST);
    else { saved_region* q = &rg_stack[rg_depth - 1]; (void)q; glScissor(tg_ox, tg_oy, tg_vw, tg_vh); }
    vx0 = r->vx0; vy0 = r->vy0; vx1 = r->vx1; vy1 = r->vy1; cull_on = r->cull;
}

/* ---- cámara 2D -------------------------------------------------------- */
static double cam_x, cam_y, cam_zoom = 1, cam_rot;
void lich_cv_camera2d_begin(double x, double y, double zoom, double rot) {
    lich_cv_sort_end();
    batch_flush();
    cam_x = x; cam_y = y; cam_zoom = zoom; cam_rot = rot;
    glPushMatrix(); glTranslated(tg_lw / 2.0, tg_lh / 2.0, 0); glRotated(rot, 0, 0, 1); glScaled(zoom, zoom, 1); glTranslated(-x, -y, 0);
    if (view_depth < 8) { double* sv = view_stack[view_depth]; sv[0] = vx0; sv[1] = vy0; sv[2] = vx1; sv[3] = vy1; }
    view_depth++;
    /* rectángulo del mundo que se ve: las 4 esquinas de la pantalla pasadas al mundo */
    double cx[4] = {0, (double)tg_lw, (double)tg_lw, 0}, cy[4] = {0, 0, (double)tg_lh, (double)tg_lh}, wx[4], wy[4];
    for (int i = 0; i < 4; i++) { wx[i] = lich_cv_screen_to_world_x(cx[i], cy[i]); wy[i] = lich_cv_screen_to_world_y(cx[i], cy[i]); }
    vx0 = MIN4(wx[0], wx[1], wx[2], wx[3]); vx1 = MAX4(wx[0], wx[1], wx[2], wx[3]);
    vy0 = MIN4(wy[0], wy[1], wy[2], wy[3]); vy1 = MAX4(wy[0], wy[1], wy[2], wy[3]);
}
void lich_cv_camera2d_end(void) {
    lich_cv_sort_end();
    batch_flush(); glPopMatrix();
    if (view_depth > 0) view_depth--;
    if (view_depth < 8) { double* sv = view_stack[view_depth]; vx0 = sv[0]; vy0 = sv[1]; vx1 = sv[2]; vy1 = sv[3]; }
}
double lich_cv_screen_to_world_x(double sx, double sy) {
    double dx = (sx - tg_lw / 2.0) / cam_zoom, dy = (sy - tg_lh / 2.0) / cam_zoom, a = -cam_rot * 3.141592653589793 / 180;
    return cam_x + dx * cos(a) - dy * sin(a);
}
double lich_cv_screen_to_world_y(double sx, double sy) {
    double dx = (sx - tg_lw / 2.0) / cam_zoom, dy = (sy - tg_lh / 2.0) / cam_zoom, a = -cam_rot * 3.141592653589793 / 180;
    return cam_y + dx * sin(a) + dy * cos(a);
}
/* ---- ventana -------------------------------------------------------------- */
static WINDOWPLACEMENT prev_place = { sizeof(WINDOWPLACEMENT) }; static int is_full = 0;
void lich_cv_fullscreen(bool on) {
    if (!cv_wnd || on == is_full) return;
    DWORD style = GetWindowLong(cv_wnd, GWL_STYLE);
    if (on) {
        MONITORINFO mi = { sizeof mi };
        if (GetWindowPlacement(cv_wnd, &prev_place) && GetMonitorInfo(MonitorFromWindow(cv_wnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLong(cv_wnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(cv_wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLong(cv_wnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(cv_wnd, &prev_place);
        SetWindowPos(cv_wnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    is_full = on;
}
bool lich_cv_is_fullscreen(void) { return is_full; }
void lich_cv_show_cursor(bool on) { ShowCursor(on ? TRUE : FALSE); }
void lich_cv_resize(int64_t w, int64_t h) {
    if (!cv_wnd) return; RECT r = {0, 0, (LONG)w, (LONG)h}; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(cv_wnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
}
/* ---- mandos (XInput, cargado dinámicamente) ------------------------------- */
typedef struct { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } xi_pad;
typedef struct { DWORD packet; xi_pad pad; } xi_state;
typedef DWORD (WINAPI *xi_get_fn)(DWORD, xi_state*);
typedef struct { WORD l, r; } xi_vib;
typedef DWORD (WINAPI *xi_set_fn)(DWORD, xi_vib*);
static xi_get_fn xi_get; static xi_set_fn xi_set; static int xi_tried;
static xi_state pads[4], pads_prev[4]; static int pad_ok[4];
static void pads_update(void) {
    if (!xi_tried) {
        xi_tried = 1; HMODULE m = LoadLibraryA("xinput1_4.dll"); if (!m) m = LoadLibraryA("xinput9_1_0.dll"); if (!m) m = LoadLibraryA("xinput1_3.dll");
        if (m) { xi_get = (xi_get_fn)(void*)GetProcAddress(m, "XInputGetState"); xi_set = (xi_set_fn)(void*)GetProcAddress(m, "XInputSetState"); }
    }
    if (!xi_get) return;
    for (int i = 0; i < 4; i++) { pads_prev[i] = pads[i]; pad_ok[i] = xi_get((DWORD)i, &pads[i]) == 0; if (!pad_ok[i]) memset(&pads[i], 0, sizeof pads[i]); }
}
bool lich_cv_pad_connected(int64_t i) { return i >= 0 && i < 4 && pad_ok[i]; }
bool lich_cv_pad_down(int64_t i, int64_t btn) { return i >= 0 && i < 4 && (pads[i].pad.buttons & btn); }
bool lich_cv_pad_pressed(int64_t i, int64_t btn) { return i >= 0 && i < 4 && (pads[i].pad.buttons & btn) && !(pads_prev[i].pad.buttons & btn); }
static double axis_norm(SHORT v) { double f = v / 32767.0; if (f < -1) f = -1; if (f > -0.15 && f < 0.15) return 0; return f; }
double lich_cv_pad_axis(int64_t i, int64_t axis) {
    if (i < 0 || i >= 4 || !pad_ok[i]) return 0; xi_pad* p = &pads[i].pad;
    switch (axis) { case 0: return axis_norm(p->lx); case 1: return -axis_norm(p->ly); case 2: return axis_norm(p->rx);
        case 3: return -axis_norm(p->ry); case 4: return p->lt / 255.0; case 5: return p->rt / 255.0; }
    return 0;
}
void lich_cv_pad_vibrate(int64_t i, double left, double right) {
    if (!xi_set || i < 0 || i >= 4) return; xi_vib v = { (WORD)(left * 65535), (WORD)(right * 65535) }; xi_set((DWORD)i, &v);
}
/* ---- diálogos nativos y portapapeles ---------------------------------------- */
static lich_str narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char* s = (char*)lich_temp_alloc(n + 1); WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return (lich_str){ s, n > 0 ? n - 1 : 0, 1 };
}
lich_str lich_cv_open_file(lich_str title, lich_str filter, bool save) {
    wchar_t file[1024] = {0}; wchar_t flt[512] = {0};
    /* filtro "Imágenes|*.png;*.bmp|Todo|*.*" -> formato de Windows con \0 */
    wchar_t* wf = widen(filter); int k = 0;
    for (int i = 0; wf[i] && k < 509; i++) flt[k++] = wf[i] == L'|' ? 0 : wf[i];
    flt[k++] = 0; flt[k] = 0;
    OPENFILENAMEW of = {0}; of.lStructSize = sizeof of; of.hwndOwner = cv_wnd; of.lpstrFile = file; of.nMaxFile = 1024;
    of.lpstrFilter = filter.len ? flt : NULL; of.lpstrTitle = widen(title);
    of.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
    return ok ? narrow(file) : LICH_S("");
}
int64_t lich_cv_message(lich_str title, lich_str text, int64_t kind) {
    UINT t = kind == 1 ? (MB_YESNO | MB_ICONQUESTION) : kind == 2 ? MB_ICONWARNING : kind == 3 ? MB_ICONERROR : MB_ICONINFORMATION;
    int r = MessageBoxW(cv_wnd, widen(text), widen(title), t);
    return r == IDYES || r == IDOK ? 1 : 0;
}
bool lich_cv_set_clipboard(lich_str s) {
    if (!OpenClipboard(cv_wnd)) return false; EmptyClipboard();
    wchar_t* w = widen(s); size_t n = (wcslen(w) + 1) * sizeof(wchar_t);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n); memcpy(GlobalLock(g), w, n); GlobalUnlock(g);
    SetClipboardData(CF_UNICODETEXT, g); CloseClipboard(); return true;
}
lich_str lich_cv_get_clipboard(void) {
    if (!OpenClipboard(cv_wnd)) return LICH_S("");
    HANDLE h = GetClipboardData(CF_UNICODETEXT); lich_str r = LICH_S("");
    if (h) { wchar_t* w = (wchar_t*)GlobalLock(h); if (w) r = narrow(w); GlobalUnlock(h); }
    CloseClipboard(); return r;
}
int64_t lich_cv_texture_w(int64_t id) { return id > 0 && id < ntex ? texs[id].w : 0; }
int64_t lich_cv_texture_h(int64_t id) { return id > 0 && id < ntex ? texs[id].h : 0; }
void lich_cv_image_part(int64_t id, double sx, double sy, double sw, double sh, double x, double y, double w, double h, uint32_t tint) {
    if (id <= 0 || id >= ntex) return; tex_t* t = &texs[id];
    float u0 = (float)((t->ox + sx) / t->tw), v0 = (float)((t->oy + sy) / t->th);
    float u1 = (float)((t->ox + sx + sw) / t->tw), v1 = (float)((t->oy + sy + sh) / t->th);
    if (t->flipv) { v0 = 1 - v0; v1 = 1 - v1; }        /* lienzo: su textura está boca abajo */
    quad(t->id, x, y, x + w, y, x + w, y + h, x, y + h, u0, v0, u1, v1, tint);
}
void lich_cv_image(int64_t id, double x, double y, double w, double h, uint32_t tint) {
    if (id <= 0 || id >= ntex) return;
    lich_cv_image_part(id, 0, 0, texs[id].w, texs[id].h, x, y, w, h, tint);
}

void lich_cv_image_part(int64_t id, double sx, double sy, double sw, double sh, double x, double y, double w, double h, uint32_t tint);
static void tex_size(int64_t id, double* w, double* h) { if (id > 0 && id < ntex) { *w = texs[id].w; *h = texs[id].h; } else *w = *h = 0; }
#include "lich_shapes.h"

/* ---- entrada ------------------------------------------------------------- */
bool lich_cv_key_down(int64_t k) { return k >= 0 && k < 256 && k_down[k]; }
bool lich_cv_key_pressed(int64_t k) { return k >= 0 && k < 256 && k_down[k] && !k_prev[k]; }
bool lich_cv_key_released(int64_t k) { return k >= 0 && k < 256 && !k_down[k] && k_prev[k]; }
/* Ratón relativo (juegos en primera persona, apuntar): se esconde, se queda en el centro
 * de la ventana y se mide cuánto se movió en cada fotograma. */
static int m_lock; static double m_dx, m_dy;
void lich_cv_mouse_lock(bool on) {
    if (!cv_wnd || on == m_lock) return;
    m_lock = on; ShowCursor(on ? FALSE : TRUE);
    if (on) { RECT r; GetClientRect(cv_wnd, &r); POINT c = { r.right / 2, r.bottom / 2 }; ClientToScreen(cv_wnd, &c); SetCursorPos(c.x, c.y); m_x = r.right / 2; m_y = r.bottom / 2; }
    else ClipCursor(NULL);
    m_dx = m_dy = 0;
}
bool lich_cv_mouse_locked(void) { return m_lock; }
static void mouse_lock_update(void) {
    if (!m_lock) { return; }
    if (GetForegroundWindow() != cv_wnd) { m_dx = m_dy = 0; return; }
    RECT r; GetClientRect(cv_wnd, &r); double cx = r.right / 2, cy = r.bottom / 2;
    m_dx = m_x - cx; m_dy = m_y - cy;
    POINT c = { (LONG)cx, (LONG)cy }; ClientToScreen(cv_wnd, &c); SetCursorPos(c.x, c.y); m_x = cx; m_y = cy;
    RECT sr = r; MapWindowPoints(cv_wnd, NULL, (POINT*)&sr, 2); ClipCursor(&sr);
}
double lich_cv_mouse_dx(void) { return m_lock ? m_dx * scr_lw / comp_w : 0; }
double lich_cv_mouse_dy(void) { return m_lock ? m_dy * scr_lh / comp_h : 0; }
double lich_cv_mouse_x(void) { return (m_x - comp_x) * scr_lw / comp_w; }
double lich_cv_mouse_y(void) { return (m_y - comp_y) * scr_lh / comp_h; }
bool lich_cv_mouse_down(int64_t b) { return b >= 0 && b < 3 && m_down[b]; }
bool lich_cv_mouse_pressed(int64_t b) { return b >= 0 && b < 3 && m_down[b] && !m_prev[b]; }
bool lich_cv_mouse_released(int64_t b) { return b >= 0 && b < 3 && !m_down[b] && m_prev[b]; }
double lich_cv_wheel(void) { return m_wheel; }

/* ---- grabar y repetir la entrada ---------------------------------------------
 * Cada fotograma se guarda el estado completo de teclado, ratón, mandos, letras
 * escritas y el dt real. Al repetir se sustituye la entrada real por la grabada
 * (la ventana sigue respondiendo) y se usa el mismo dt: con la misma semilla de
 * rand, el juego hace exactamente lo mismo. Formato: "LICHREC1", semilla (8 bytes)
 * y un rec_t por fotograma. */
typedef struct {
    unsigned char keys[256], mouse[3], npads, nch, pad_ok[4];
    double mx, my, wheel, mdx, mdy, dt;
    xi_state pads[4];
    int ch[64];
} rec_t;
static FILE* rec_out; static FILE* rec_in; static int64_t rec_frames;
bool lich_cv_record_start(lich_str path, int64_t seed) {
    if (rec_out) fclose(rec_out);
    if (rec_in) { fclose(rec_in); rec_in = NULL; }
    rec_out = _wfopen(widen(path), L"wb"); rec_frames = 0;
    if (!rec_out) return false;
    fwrite("LICHREC1", 1, 8, rec_out); fwrite(&seed, 8, 1, rec_out);
    return true;
}
/* Devuelve la semilla grabada, o -1 si el archivo no existe o no es una grabación. */
int64_t lich_cv_replay_start(lich_str path) {
    if (rec_in) fclose(rec_in);
    if (rec_out) { fclose(rec_out); rec_out = NULL; }
    rec_in = _wfopen(widen(path), L"rb"); rec_frames = 0;
    if (!rec_in) return -1;
    char mag[8]; int64_t seed = -1;
    if (fread(mag, 1, 8, rec_in) != 8 || memcmp(mag, "LICHREC1", 8) != 0 || fread(&seed, 8, 1, rec_in) != 1) { fclose(rec_in); rec_in = NULL; return -1; }
    return seed;
}
void lich_cv_record_stop(void) {
    if (rec_out) { fclose(rec_out); rec_out = NULL; }
    if (rec_in) { fclose(rec_in); rec_in = NULL; }
}
bool lich_cv_recording(void) { return rec_out != NULL; }
bool lich_cv_replaying(void) { return rec_in != NULL; }
int64_t lich_cv_record_frames(void) { return rec_frames; }
static void rec_frame(void) {
    if (rec_out) {
        rec_t r; memset(&r, 0, sizeof r);
        memcpy(r.keys, k_down, 256); memcpy(r.mouse, m_down, 3);
        r.mx = m_x; r.my = m_y; r.wheel = m_wheel; r.mdx = m_dx; r.mdy = m_dy; r.dt = t_dt;
        for (int i = 0; i < 4; i++) { r.pads[i] = pads[i]; r.pad_ok[i] = (unsigned char)pad_ok[i]; }
        r.nch = (unsigned char)(nchars < 64 ? nchars : 64); memcpy(r.ch, chars, sizeof(int) * r.nch);
        fwrite(&r, sizeof r, 1, rec_out); rec_frames++;
    } else if (rec_in) {
        rec_t r;
        if (fread(&r, sizeof r, 1, rec_in) != 1) { fclose(rec_in); rec_in = NULL; return; }   /* fin: vuelve la entrada real */
        memcpy(k_down, r.keys, 256); memcpy(m_down, r.mouse, 3);
        m_x = r.mx; m_y = r.my; m_wheel = r.wheel; m_dx = r.mdx; m_dy = r.mdy; t_dt = r.dt;
        for (int i = 0; i < 4; i++) { pads[i] = r.pads[i]; pad_ok[i] = r.pad_ok[i]; }
        nchars = r.nch; memcpy(chars, r.ch, sizeof(int) * r.nch);
        rec_frames++;
    }
}
int64_t lich_cv_char_count(void) { return nchars; }
int64_t lich_cv_char_at(int64_t i) { return i >= 0 && i < nchars ? chars[i] : 0; }
double lich_cv_dt(void) { return g_dt; }
double lich_cv_time(void) { return now_s() - t_start; }
int64_t lich_cv_fps(void) { return fps_v; }
int64_t lich_cv_width(void) { return (int64_t)scr_lw; }
int64_t lich_cv_height(void) { return (int64_t)scr_lh; }
int64_t lich_cv_frame(void) { return frame_no; }

/* ---- audio --------------------------------------------------------------- */
void lich_cv_play_wav(lich_str path) { PlaySoundW(widen(path), NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT); }
void lich_cv_stop_sound(void) { PlaySoundW(NULL, NULL, 0); }

/* ---- 3D básico (pipeline fijo) -------------------------------------------- */
static double cam_fov = 60, cam_aspect = 1.333;
void lich_cv_begin3d(uint32_t clear, double fov, double aspect) {
    batch_flush();
    cull_on = 0;
    cam_fov = fov; cam_aspect = aspect;
    glViewport(tg_ox, tg_oy, tg_vw, tg_vh);
    glClearColor(((clear >> 24) & 255) / 255.f, ((clear >> 16) & 255) / 255.f, ((clear >> 8) & 255) / 255.f, 1);
    glClearDepth(1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    double zn = 0.05, zf = 500, top = zn * tan(fov * 3.141592653589793 / 360.0), right = top * aspect;
    glFrustum(-right, right, -top, top, zn, zf);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
}
void lich_cv_camera(double ex, double ey, double ez, double tx, double ty, double tz) {
    batch_flush();
    double fx = tx - ex, fy = ty - ey, fz = tz - ez, fl = sqrt(fx * fx + fy * fy + fz * fz); fx /= fl; fy /= fl; fz /= fl;
    double ux = 0, uy = 1, uz = 0;
    double sx = fy * uz - fz * uy, sy = fz * ux - fx * uz, sz = fx * uy - fy * ux, sl = sqrt(sx * sx + sy * sy + sz * sz);
    sx /= sl; sy /= sl; sz /= sl;
    ux = sy * fz - sz * fy; uy = sz * fx - sx * fz; uz = sx * fy - sy * fx;
    double m[16] = {sx, ux, -fx, 0, sy, uy, -fy, 0, sz, uz, -fz, 0, 0, 0, 0, 1};
    glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glMultMatrixd(m); glTranslated(-ex, -ey, -ez);
}
static void shade(uint32_t c, double k) {
    glColor4ub((GLubyte)(((c >> 24) & 255) * k), (GLubyte)(((c >> 16) & 255) * k), (GLubyte)(((c >> 8) & 255) * k), (GLubyte)c);
}
void lich_cv_cube(double x, double y, double z, double s, double angle, uint32_t c) {
    batch_flush();
    glPushMatrix(); glTranslated(x, y, z); glRotated(angle, 0.3, 1, 0.1); double h = s / 2;
    glBegin(GL_QUADS);
    shade(c, 1.00); glVertex3d(-h, h, -h); glVertex3d(-h, h, h); glVertex3d(h, h, h); glVertex3d(h, h, -h);
    shade(c, 0.35); glVertex3d(-h, -h, -h); glVertex3d(h, -h, -h); glVertex3d(h, -h, h); glVertex3d(-h, -h, h);
    shade(c, 0.85); glVertex3d(-h, -h, h); glVertex3d(h, -h, h); glVertex3d(h, h, h); glVertex3d(-h, h, h);
    shade(c, 0.55); glVertex3d(-h, -h, -h); glVertex3d(-h, h, -h); glVertex3d(h, h, -h); glVertex3d(h, -h, -h);
    shade(c, 0.70); glVertex3d(h, -h, -h); glVertex3d(h, h, -h); glVertex3d(h, h, h); glVertex3d(h, -h, h);
    shade(c, 0.45); glVertex3d(-h, -h, -h); glVertex3d(-h, -h, h); glVertex3d(-h, h, h); glVertex3d(-h, h, -h);
    glEnd(); glPopMatrix();
}
void lich_cv_sphere(double x, double y, double z, double r, uint32_t c) {
    batch_flush();
    glPushMatrix(); glTranslated(x, y, z);
    int st = 16, sl = 24;
    for (int i = 0; i < st; i++) {
        double a0 = 3.141592653589793 * (-0.5 + (double)i / st), a1 = 3.141592653589793 * (-0.5 + (double)(i + 1) / st);
        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= sl; j++) {
            double b = 2 * 3.141592653589793 * j / sl, cb = cos(b), sb = sin(b);
            double k0 = 0.45 + 0.55 * (sin(a0) * 0.5 + 0.5), k1 = 0.45 + 0.55 * (sin(a1) * 0.5 + 0.5);
            shade(c, k0); glVertex3d(r * cos(a0) * cb, r * sin(a0), r * cos(a0) * sb);
            shade(c, k1); glVertex3d(r * cos(a1) * cb, r * sin(a1), r * cos(a1) * sb);
        }
        glEnd();
    }
    glPopMatrix();
}
void lich_cv_line3d(double x1, double y1, double z1, double x2, double y2, double z2, uint32_t c) {
    batch_flush();
    col(c); glBegin(GL_LINES); glVertex3d(x1, y1, z1); glVertex3d(x2, y2, z2); glEnd();
}
void lich_cv_grid(int64_t n, double sp) {
    batch_flush();
    glBegin(GL_LINES);
    for (int64_t i = -n; i <= n; i++) {
        if (i == 0) glColor4ub(120, 120, 160, 255); else glColor4ub(55, 58, 75, 255);
        glVertex3d(i * sp, 0, -n * sp); glVertex3d(i * sp, 0, n * sp);
        glVertex3d(-n * sp, 0, i * sp); glVertex3d(n * sp, 0, i * sp);
    }
    glEnd();
}
void lich_cv_tri3d(double x1, double y1, double z1, double x2, double y2, double z2, double x3, double y3, double z3, uint32_t c) {
    batch_flush();
    col(c); glBegin(GL_TRIANGLES); glVertex3d(x1, y1, z1); glVertex3d(x2, y2, z2); glVertex3d(x3, y3, z3); glEnd();
}
void lich_cv_end3d(void) {
    batch_flush();
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    cv_project2d();
}

/* ---- mallas, luces, niebla (std/gfx) ----------------------------------------- */
#include "lich_g3d_common.h"
static int g3_lit = 0;
void lich_g3_light(bool on, double dx, double dy, double dz, uint32_t c, double ambient) {
    batch_flush();
    g3_lit = on;
    if (!on) { glDisable(GL_LIGHTING); return; }
    float dir[4] = { (float)-dx, (float)-dy, (float)-dz, 0 };       /* luz direccional: apunta en (dx,dy,dz) */
    float col[4] = { ((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, 1 };
    float amb[4] = { (float)ambient, (float)ambient, (float)ambient, 1 };
    glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_NORMALIZE);
    glLightfv(GL_LIGHT0, GL_POSITION, dir); glLightfv(GL_LIGHT0, GL_DIFFUSE, col);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
}
void lich_g3_fog(bool on, uint32_t c, double start, double end) {
    batch_flush();
    if (!on) { glDisable(GL_FOG); return; }
    float col[4] = { ((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, 1 };
    glEnable(GL_FOG); glFogi(GL_FOG_MODE, GL_LINEAR); glFogfv(GL_FOG_COLOR, col);
    glFogf(GL_FOG_START, (float)start); glFogf(GL_FOG_END, (float)end);
}
void lich_g3_wireframe(bool on) { batch_flush(); glPolygonMode(GL_FRONT_AND_BACK, on ? GL_LINE : GL_FILL); }
void lich_g3_draw(int64_t id, double x, double y, double z, double rx, double ry, double rz, double sx, double sy, double sz, uint32_t c) {
    batch_flush();
    g3_mesh* m = g3_get(id);
    if (!m || !m->tris) return;
    if (m->dirty) {                                   /* lista de visualización: se compila una vez y se dibuja rapidísimo */
        if (m->list) glDeleteLists(m->list, 1);
        m->list = glGenLists(1);
        glNewList(m->list, GL_COMPILE);
        glBegin(GL_TRIANGLES);
        for (int64_t i = 0; i < m->tris * 3; i++) { glNormal3fv(m->n + i * 3); glVertex3fv(m->v + i * 3); }
        glEnd();
        glEndList();
        m->dirty = 0;
    }
    glPushMatrix();
    glTranslated(x, y, z); glRotated(ry, 0, 1, 0); glRotated(rx, 1, 0, 0); glRotated(rz, 0, 0, 1); glScaled(sx, sy, sz);
    col(c);
    if (!g3_lit) glEnable(GL_LIGHTING), glEnable(GL_LIGHT0), glEnable(GL_COLOR_MATERIAL), glEnable(GL_NORMALIZE);
    glCallList(m->list);
    if (!g3_lit) glDisable(GL_LIGHTING);
    glPopMatrix();
}

#else /* Linux, macOS, Android, Web: mismo API sobre raylib */
#include "lich_canvas_raylib.c"
#endif

/* ---- descompresión zlib / gzip (capas comprimidas de Tiled) ------------------
 * Usa el mismo inflate que el lector de PNG. Devuelve "" si los datos no son
 * válidos. Detecta gzip (1f 8b) y zlib (cabecera de 2 bytes). */
#ifndef LICH_PNG_H
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "lich_png.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
lich_str lich_inflate(lich_str s) {
    const uint8_t* p = (const uint8_t*)s.ptr; size_t n = (size_t)s.len;
    if (n < 2) return LICH_S("");
    if (p[0] == 0x1f && p[1] == 0x8b) {                 /* gzip: saltar la cabecera */
        if (n < 18 || p[2] != 8) return LICH_S("");
        uint8_t fl = p[3]; size_t h = 10;
        if (fl & 4) { if (h + 2 > n) return LICH_S(""); h += 2 + (size_t)(p[h] | p[h + 1] << 8); }
        if (fl & 8) { while (h < n && p[h]) h++; h++; }
        if (fl & 16) { while (h < n && p[h]) h++; h++; }
        if (fl & 2) h += 2;
        if (h >= n) return LICH_S("");
        p += h - 2; n -= h - 2;                          /* png_inflate salta 2 bytes */
    } else if ((p[0] & 15) != 8 || ((p[0] << 8) | p[1]) % 31 != 0) {
        return LICH_S("");                               /* no es zlib */
    }
    uint8_t* out = NULL; long len = png_inflate(p, n, &out);
    if (len < 0) { free(out); return LICH_S(""); }
    char* d = (char*)lich_temp_alloc(len + 1); memcpy(d, out, (size_t)len); d[len] = 0; free(out);
    return (lich_str){ d, len, 1 };
}
