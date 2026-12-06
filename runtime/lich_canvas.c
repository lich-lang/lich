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
static void pads_update(void);

static void cv_project2d(void) {
    glViewport(0, 0, cv_w, cv_h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrtho(0, cv_w, cv_h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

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
    ShowWindow(cv_wnd, SW_SHOW); UpdateWindow(cv_wnd);
    cv_open = 1; cv_closed = 0;
    const char* mf = getenv("LICH_MAX_FRAMES"); if (mf) max_frames = atoll(mf);
    t_start = t_last = fps_t = now_s();
    cv_project2d();
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    return true;
}

void lich_cv_vsync(bool on) { swap_fn swap = (swap_fn)(void*)wglGetProcAddress("wglSwapIntervalEXT"); if (swap) swap(on ? 1 : 0); }
void lich_cv_title(lich_str t) { if (cv_wnd) SetWindowTextW(cv_wnd, widen(t)); }

bool lich_cv_running(void) {
    if (!cv_open) return false;
    memcpy(k_prev, k_down, sizeof k_down); memcpy(m_prev, m_down, sizeof m_down);
    nchars = 0; m_wheel_acc = 0;
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    m_wheel = m_wheel_acc;
    pads_update();
    double t = now_s(); t_dt = t - t_last; t_last = t;
    if (t_dt > 0.25) t_dt = 0.25; if (t_dt <= 0) t_dt = 1e-6;
    fps_n++; if (t - fps_t >= 1.0) { fps_v = fps_n; fps_n = 0; fps_t = t; }
    if (max_frames >= 0 && frame_no >= max_frames) cv_closed = 1;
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
    frame_no++;
    const char* shot = getenv("LICH_SCREENSHOT");
    if (shot && max_frames >= 0 && frame_no == max_frames) save_screenshot(shot);
    SwapBuffers(cv_dc);
}

void lich_cv_close(void) {
    if (!cv_open) return;
    wglMakeCurrent(NULL, NULL); wglDeleteContext(cv_rc); ReleaseDC(cv_wnd, cv_dc); DestroyWindow(cv_wnd);
    cv_open = 0;
}

/* ---- colores (0xRRGGBBAA) -------------------------------------------- */
static void col(uint32_t c) { glColor4ub((GLubyte)(c >> 24), (GLubyte)(c >> 16), (GLubyte)(c >> 8), (GLubyte)c); }

void lich_cv_clear(uint32_t c) {
    glClearColor(((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
void lich_cv_rect(double x, double y, double w, double h, uint32_t c) {
    col(c); glBegin(GL_QUADS); glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h); glEnd();
}
void lich_cv_line(double x1, double y1, double x2, double y2, double th, uint32_t c) {
    double dx = x2 - x1, dy = y2 - y1, l = sqrt(dx * dx + dy * dy); if (l <= 0) return;
    double nx = -dy / l * th * 0.5, ny = dx / l * th * 0.5;
    col(c); glBegin(GL_QUADS);
    glVertex2d(x1 + nx, y1 + ny); glVertex2d(x2 + nx, y2 + ny); glVertex2d(x2 - nx, y2 - ny); glVertex2d(x1 - nx, y1 - ny);
    glEnd();
}
void lich_cv_rect_lines(double x, double y, double w, double h, double th, uint32_t c) {
    lich_cv_rect(x, y, w, th, c); lich_cv_rect(x, y + h - th, w, th, c);
    lich_cv_rect(x, y + th, th, h - 2 * th, c); lich_cv_rect(x + w - th, y + th, th, h - 2 * th, c);
}
static int segs(double r) { int n = (int)(r * 0.9) + 12; return n > 96 ? 96 : n; }
void lich_cv_circle(double x, double y, double r, uint32_t c) {
    int n = segs(r); col(c); glBegin(GL_TRIANGLE_FAN); glVertex2d(x, y);
    for (int i = 0; i <= n; i++) { double a = i * 6.283185307179586 / n; glVertex2d(x + cos(a) * r, y + sin(a) * r); }
    glEnd();
}
void lich_cv_circle_lines(double x, double y, double r, double th, uint32_t c) {
    int n = segs(r); col(c); glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= n; i++) { double a = i * 6.283185307179586 / n, ca = cos(a), sa = sin(a);
        glVertex2d(x + ca * r, y + sa * r); glVertex2d(x + ca * (r - th), y + sa * (r - th)); }
    glEnd();
}
void lich_cv_round_rect(double x, double y, double w, double h, double r, uint32_t c) {
    if (r * 2 > w) r = w / 2; if (r * 2 > h) r = h / 2;
    if (r <= 0.5) { lich_cv_rect(x, y, w, h, c); return; }
    col(c); glBegin(GL_POLYGON);
    double cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    for (int k = 0; k < 4; k++) for (int i = 0; i <= 8; i++) {
        double ang = (-90.0 + k * 90.0 + i * 90.0 / 8) * 3.141592653589793 / 180;
        glVertex2d(cx[k] + cos(ang) * r, cy[k] + sin(ang) * r);
    }
    glEnd();
}
void lich_cv_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c) {
    col(c); glBegin(GL_TRIANGLES); glVertex2d(x1, y1); glVertex2d(x2, y2); glVertex2d(x3, y3); glEnd();
}

/* ---- texto: atlas de glifos antialiasados generados con GDI ---------------- */
typedef struct { int size; GLuint tex; int tw, th, cw, ch, pw, ph, ascent; float adv[256];
                 GLuint tex2; int dyn_cp[256]; float dyn_adv[256]; int ndyn; } font_t;   /* tex2: glifos Unicode bajo demanda */
/* 32 símbolos extra además de Latin-1 */
static const int extra_cp[32] = { 0x2665, 0x2605, 0x2606, 0x25CF, 0x25CB, 0x25A0, 0x25B2, 0x25BC, 0x25C0, 0x25B6, 0x2713, 0x2717,
    0x2022, 0x2026, 0x2190, 0x2191, 0x2192, 0x2193, 0x20AC, 0x2122, 0x2660, 0x201C, 0x201D, 0x266A, 0x2600, 0x2014, 0x26A1,
    0x2764, 0x2716, 0x2714, 0x221E, 0x2013 };
static int glyph_index(int cp) {
    if (cp >= 32 && cp <= 255) return cp - 32;
    for (int i = 0; i < 32; i++) if (extra_cp[i] == cp) return 224 + i;
    return (int)('?' - 32);
}
static font_t fonts[24]; static int nfonts;
static int pot(int v) { int p = 1; while (p < v) p <<= 1; return p; }

static font_t* get_font(int size) {
    if (size < 6) size = 6; if (size > 160) size = 160;
    for (int i = 0; i < nfonts; i++) if (fonts[i].size == size) return &fonts[i];
    font_t* f = &fonts[nfonts < 24 ? nfonts++ : 23]; memset(f, 0, sizeof *f); f->size = size;
    HFONT hf = CreateFontW(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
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
    GdiFlush();
    unsigned char* px = (unsigned char*)bits;
    for (int i = 0; i < f->tw * f->th; i++) { unsigned char a = px[i * 4 + 1]; px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 255; px[i * 4 + 3] = a; }
    glGenTextures(1, &f->tex); glBindTexture(GL_TEXTURE_2D, f->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, f->tw, f->th, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    SelectObject(mdc, oldb); SelectObject(mdc, old); DeleteObject(bmp); DeleteObject(hf); DeleteDC(mdc);
    return f;
}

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
    for (int k = 0; k < (int)(sizeof fuentes / sizeof fuentes[0]) && !elegida; k++) {
        HFONT hf = CreateFontW(-f->size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, fuentes[k]);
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
    if (!f->tex2) {
        glGenTextures(1, &f->tex2); glBindTexture(GL_TEXTURE_2D, f->tex2);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        void* zero = calloc((size_t)f->tw * f->th, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, f->tw, f->th, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero);
        free(zero);
    }
    int slot = f->ndyn++;
    glBindTexture(GL_TEXTURE_2D, f->tex2);
    glTexSubImage2D(GL_TEXTURE_2D, 0, (slot % 16) * pw, (slot / 16) * ph, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, px);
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

void lich_cv_text(lich_str s, double x, double y, double size, uint32_t c) {
    font_t* f = get_font((int)(size + 0.5));
    int any_dyn = 0;
    for (int64_t i = 0; i < s.len;) {               /* rasterizar antes de dibujar (fuera de glBegin) */
        int cp = next_cp(s.ptr, s.len, &i);
        if (cp != '\n' && !is_base(cp) && dyn_slot(f, cp) >= 0) any_dyn = 1;
    }
    glEnable(GL_TEXTURE_2D); col(c);
    for (int pass = 0; pass < (any_dyn ? 2 : 1); pass++) {
        glBindTexture(GL_TEXTURE_2D, pass == 0 ? f->tex : f->tex2);
        glBegin(GL_QUADS);
        double pen = x, line_y = y;
        for (int64_t i = 0; i < s.len;) {
            int cp = next_cp(s.ptr, s.len, &i);
            if (cp == '\n') { pen = x; line_y += f->ch; continue; }
            int base = is_base(cp), d = base ? -1 : dyn_slot(f, cp);
            int gi = base ? glyph_index(cp) : (d >= 0 ? d : glyph_index('?'));
            int this_pass = (base || d < 0) ? 0 : 1;
            double adv = (this_pass == 1) ? f->dyn_adv[gi] : f->adv[gi];
            if (this_pass == pass) {
                double u0 = ((gi % 16) * f->pw + 2) / (double)f->tw, v0 = ((gi / 16) * f->ph + 2) / (double)f->th;
                double u1 = u0 + f->cw / (double)f->tw, v1 = v0 + f->ch / (double)f->th;
                double gx = pen - 1, gy = line_y - 1;
                glTexCoord2d(u0, v0); glVertex2d(gx, gy); glTexCoord2d(u1, v0); glVertex2d(gx + f->cw, gy);
                glTexCoord2d(u1, v1); glVertex2d(gx + f->cw, gy + f->ch); glTexCoord2d(u0, v1); glVertex2d(gx, gy + f->ch);
            }
            pen += adv;
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
}
double lich_cv_text_width(lich_str s, double size) {
    font_t* f = get_font((int)(size + 0.5)); double w = 0, best = 0;
    for (int64_t i = 0; i < s.len;) { int cp = next_cp(s.ptr, s.len, &i); if (cp == '\n') { if (w > best) best = w; w = 0; continue; }
        w += advance_of(f, cp); }
    return w > best ? w : best;
}

/* ---- texturas / imágenes ------------------------------------------------- */
typedef struct { GLuint id; int w, h, tw, th; } tex_t;
static tex_t texs[1024]; static int ntex = 1;

int64_t lich_cv_texture_pixels(int64_t w, int64_t h, const uint32_t* rgba) {
    if (ntex >= 1024 || w <= 0 || h <= 0) return 0;
    tex_t* t = &texs[ntex]; t->w = (int)w; t->h = (int)h; t->tw = pot((int)w); t->th = pot((int)h);
    unsigned char* buf = (unsigned char*)calloc((size_t)t->tw * t->th, 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint32_t p = rgba[y * w + x]; unsigned char* d = buf + (y * t->tw + x) * 4;
        d[0] = p >> 24; d[1] = p >> 16; d[2] = p >> 8; d[3] = p;
    }
    glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->tw, t->th, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    free(buf); return ntex++;
}
static int64_t bmp_load(lich_str path) {
    FILE* f = fopen(lich_str_cstr(path), "rb"); if (!f) return 0;
    unsigned char hd[54]; if (fread(hd, 1, 54, f) != 54 || hd[0] != 'B' || hd[1] != 'M') { fclose(f); return 0; }
    int off, w, h; short bpp; memcpy(&off, hd + 10, 4); memcpy(&w, hd + 18, 4); memcpy(&h, hd + 22, 4); memcpy(&bpp, hd + 28, 2);
    if (bpp != 24 && bpp != 32) { fclose(f); return 0; }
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
    int64_t id = lich_cv_texture_pixels(w, h, px); free(px); return id;
}
int64_t lich_cv_texture_load(lich_str path) {
    FILE* f = fopen(lich_str_cstr(path), "rb"); if (!f) return 0;
    unsigned char sig[8] = {0}; size_t got = fread(sig, 1, 8, f);
    if (got == 8 && sig[0] == 137 && sig[1] == 'P') {
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t* d = (uint8_t*)malloc((size_t)n); size_t r = fread(d, 1, (size_t)n, f); fclose(f);
        int w, h; uint32_t* px = lich_png_decode(d, r, &w, &h); free(d);
        if (!px) return 0;
        int64_t id = lich_cv_texture_pixels(w, h, px); free(px); return id;
    }
    fclose(f);
    return bmp_load(path);
}
void lich_cv_texture_filter(int64_t id, bool smooth) {
    if (id <= 0 || id >= ntex) return;
    glBindTexture(GL_TEXTURE_2D, texs[id].id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
}
/* imagen con rotación (grados, alrededor del centro), escala y espejo */
void lich_cv_image_ex(int64_t id, double sx, double sy, double sw, double sh, double cx, double cy, double w, double h,
                     double rot, bool flip_x, bool flip_y, uint32_t tint) {
    if (id <= 0 || id >= ntex) return; tex_t* t = &texs[id];
    double u0 = sx / t->tw, v0 = sy / t->th, u1 = (sx + sw) / t->tw, v1 = (sy + sh) / t->th;
    if (flip_x) { double k = u0; u0 = u1; u1 = k; }
    if (flip_y) { double k = v0; v0 = v1; v1 = k; }
    glPushMatrix(); glTranslated(cx, cy, 0); glRotated(rot, 0, 0, 1);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, t->id); col(tint);
    glBegin(GL_QUADS);
    glTexCoord2d(u0, v0); glVertex2d(-w / 2, -h / 2); glTexCoord2d(u1, v0); glVertex2d(w / 2, -h / 2);
    glTexCoord2d(u1, v1); glVertex2d(w / 2, h / 2); glTexCoord2d(u0, v1); glVertex2d(-w / 2, h / 2);
    glEnd(); glDisable(GL_TEXTURE_2D); glPopMatrix();
}
/* ---- cámara 2D -------------------------------------------------------- */
static double cam_x, cam_y, cam_zoom = 1, cam_rot;
void lich_cv_camera2d_begin(double x, double y, double zoom, double rot) {
    cam_x = x; cam_y = y; cam_zoom = zoom; cam_rot = rot;
    glPushMatrix(); glTranslated(cv_w / 2.0, cv_h / 2.0, 0); glRotated(rot, 0, 0, 1); glScaled(zoom, zoom, 1); glTranslated(-x, -y, 0);
}
void lich_cv_camera2d_end(void) { glPopMatrix(); }
double lich_cv_screen_to_world_x(double sx, double sy) {
    double dx = (sx - cv_w / 2.0) / cam_zoom, dy = (sy - cv_h / 2.0) / cam_zoom, a = -cam_rot * 3.141592653589793 / 180;
    return cam_x + dx * cos(a) - dy * sin(a);
}
double lich_cv_screen_to_world_y(double sx, double sy) {
    double dx = (sx - cv_w / 2.0) / cam_zoom, dy = (sy - cv_h / 2.0) / cam_zoom, a = -cam_rot * 3.141592653589793 / 180;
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
    double u0 = sx / t->tw, v0 = sy / t->th, u1 = (sx + sw) / t->tw, v1 = (sy + sh) / t->th;
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, t->id); col(tint);
    glBegin(GL_QUADS);
    glTexCoord2d(u0, v0); glVertex2d(x, y); glTexCoord2d(u1, v0); glVertex2d(x + w, y);
    glTexCoord2d(u1, v1); glVertex2d(x + w, y + h); glTexCoord2d(u0, v1); glVertex2d(x, y + h);
    glEnd(); glDisable(GL_TEXTURE_2D);
}
void lich_cv_image(int64_t id, double x, double y, double w, double h, uint32_t tint) {
    if (id <= 0 || id >= ntex) return;
    lich_cv_image_part(id, 0, 0, texs[id].w, texs[id].h, x, y, w, h, tint);
}

/* ---- entrada ------------------------------------------------------------- */
bool lich_cv_key_down(int64_t k) { return k >= 0 && k < 256 && k_down[k]; }
bool lich_cv_key_pressed(int64_t k) { return k >= 0 && k < 256 && k_down[k] && !k_prev[k]; }
bool lich_cv_key_released(int64_t k) { return k >= 0 && k < 256 && !k_down[k] && k_prev[k]; }
double lich_cv_mouse_x(void) { return m_x; }
double lich_cv_mouse_y(void) { return m_y; }
bool lich_cv_mouse_down(int64_t b) { return b >= 0 && b < 3 && m_down[b]; }
bool lich_cv_mouse_pressed(int64_t b) { return b >= 0 && b < 3 && m_down[b] && !m_prev[b]; }
bool lich_cv_mouse_released(int64_t b) { return b >= 0 && b < 3 && !m_down[b] && m_prev[b]; }
double lich_cv_wheel(void) { return m_wheel; }
int64_t lich_cv_char_count(void) { return nchars; }
int64_t lich_cv_char_at(int64_t i) { return i >= 0 && i < nchars ? chars[i] : 0; }
double lich_cv_dt(void) { return t_dt; }
double lich_cv_time(void) { return now_s() - t_start; }
int64_t lich_cv_fps(void) { return fps_v; }
int64_t lich_cv_width(void) { return cv_w; }
int64_t lich_cv_height(void) { return cv_h; }
int64_t lich_cv_frame(void) { return frame_no; }

/* ---- audio --------------------------------------------------------------- */
void lich_cv_play_wav(lich_str path) { PlaySoundW(widen(path), NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT); }
void lich_cv_stop_sound(void) { PlaySoundW(NULL, NULL, 0); }

/* ---- 3D básico (pipeline fijo) -------------------------------------------- */
static double cam_fov = 60, cam_aspect = 1.333;
void lich_cv_begin3d(uint32_t clear, double fov, double aspect) {
    cam_fov = fov; cam_aspect = aspect;
    glViewport(0, 0, cv_w, cv_h);
    glClearColor(((clear >> 24) & 255) / 255.f, ((clear >> 16) & 255) / 255.f, ((clear >> 8) & 255) / 255.f, 1);
    glClearDepth(1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    double zn = 0.05, zf = 500, top = zn * tan(fov * 3.141592653589793 / 360.0), right = top * aspect;
    glFrustum(-right, right, -top, top, zn, zf);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
}
void lich_cv_camera(double ex, double ey, double ez, double tx, double ty, double tz) {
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
    col(c); glBegin(GL_LINES); glVertex3d(x1, y1, z1); glVertex3d(x2, y2, z2); glEnd();
}
void lich_cv_grid(int64_t n, double sp) {
    glBegin(GL_LINES);
    for (int64_t i = -n; i <= n; i++) {
        if (i == 0) glColor4ub(120, 120, 160, 255); else glColor4ub(55, 58, 75, 255);
        glVertex3d(i * sp, 0, -n * sp); glVertex3d(i * sp, 0, n * sp);
        glVertex3d(-n * sp, 0, i * sp); glVertex3d(n * sp, 0, i * sp);
    }
    glEnd();
}
void lich_cv_tri3d(double x1, double y1, double z1, double x2, double y2, double z2, double x3, double y3, double z3, uint32_t c) {
    col(c); glBegin(GL_TRIANGLES); glVertex3d(x1, y1, z1); glVertex3d(x2, y2, z2); glVertex3d(x3, y3, z3); glEnd();
}
void lich_cv_end3d(void) {
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    cv_project2d();
}

/* ---- mallas, luces, niebla (std/gfx) ----------------------------------------- */
#include "lich_g3d_common.h"
static int g3_lit = 0;
void lich_g3_light(bool on, double dx, double dy, double dz, uint32_t c, double ambient) {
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
    if (!on) { glDisable(GL_FOG); return; }
    float col[4] = { ((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, 1 };
    glEnable(GL_FOG); glFogi(GL_FOG_MODE, GL_LINEAR); glFogfv(GL_FOG_COLOR, col);
    glFogf(GL_FOG_START, (float)start); glFogf(GL_FOG_END, (float)end);
}
void lich_g3_wireframe(bool on) { glPolygonMode(GL_FRONT_AND_BACK, on ? GL_LINE : GL_FILL); }
void lich_g3_draw(int64_t id, double x, double y, double z, double rx, double ry, double rz, double sx, double sy, double sz, uint32_t c) {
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
