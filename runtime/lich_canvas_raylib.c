/* ==========================================================================
 *  lich_canvas_raylib.c — backend de `game`, `ui` y `gfx` para Linux, macOS,
 *  Android y Web, construido sobre raylib (https://www.raylib.com).
 *  Implementa exactamente la misma API (lich_cv_*) que el backend de Windows,
 *  así los programas de Lich funcionan sin cambios en cualquier sistema.
 *  Lo incluye lich_canvas.c cuando no se compila para Windows.
 * ========================================================================== */
#include <raylib.h>
#include <rlgl.h>
#include <stdio.h>
#include <math.h>

static int cv_open_ = 0, cv_in_frame = 0, cv_in_3d = 0, cv_in_cam_ = 0;
static long long frame_no_ = 0, max_frames_ = -1;
static int chars_[64]; static int nchars_ = 0;
static Camera2D cam2d = { {0, 0}, {0, 0}, 0, 1 };
static int64_t allocs_mark_, allocs_last_;                  /* reservas por fotograma */
static int rg_depth_; static int rg_x_[8], rg_y_[8], rg_w_[8], rg_h_[8];   /* regiones (pantalla dividida) */
static int g_paused_; static double g_scale_ = 1, g_time_, g_clock_base_;   /* pausa, cámara lenta y tiempo de juego */
static double game_clock_(void) { return g_clock_base_ + g_time_; }          /* reloj de every/after con ventana */
double lich_cv_dt(void);
int64_t lich_cv_width(void);
int64_t lich_cv_height(void);
static double cam_fov_ = 60;

static Color C(uint32_t c) { return (Color){ (unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c }; }

/* códigos de tecla de Lich (estilo Windows) -> raylib */
static int key_rl(int64_t k) {
    if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9') || k == 32) return (int)k;
    switch (k) {
        case 8: return KEY_BACKSPACE; case 9: return KEY_TAB; case 13: return KEY_ENTER; case 16: return KEY_LEFT_SHIFT;
        case 17: return KEY_LEFT_CONTROL; case 18: return KEY_LEFT_ALT; case 27: return KEY_ESCAPE;
        case 33: return KEY_PAGE_UP; case 34: return KEY_PAGE_DOWN; case 35: return KEY_END; case 36: return KEY_HOME;
        case 37: return KEY_LEFT; case 38: return KEY_UP; case 39: return KEY_RIGHT; case 40: return KEY_DOWN; case 46: return KEY_DELETE;
        case 192: return 96;   /* ` (KEY_GRAVE de raylib) */
        case 220: return 92;   /* \ / º (KEY_BACKSLASH de raylib) */
    }
    if (k >= 112 && k <= 123) return KEY_F1 + (int)(k - 112);
    return 0;
}

bool lich_cv_open(int64_t w, int64_t h, lich_str title) {
    if (cv_open_) return true;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow((int)w, (int)h, lich_str_cstr(title));
    if (!IsWindowReady()) return false;
    SetExitKey(0);
    const char* mf = getenv("LICH_MAX_FRAMES"); if (mf) max_frames_ = atoll(mf);
    g_clock_base_ = lich_time_now() - g_time_; lich_clock_hook = game_clock_;
    cv_open_ = 1; return true;
}
void lich_cv_vsync(bool on) { if (on) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT); }
void lich_cv_title(lich_str t) { SetWindowTitle(lich_str_cstr(t)); }
static void screen_begin_(void);
static void screen_present_(void);
bool lich_cv_running(void) {
    if (!cv_open_) return false;
    if (cv_in_frame) { EndDrawing(); cv_in_frame = 0; }
    nchars_ = 0; int ch;
    while ((ch = GetCharPressed()) > 0 && nchars_ < 64) chars_[nchars_++] = ch;
    if (max_frames_ >= 0 && frame_no_ >= max_frames_) return false;
    if (WindowShouldClose()) return false;
    BeginDrawing(); cv_in_frame = 1;
    g_time_ += lich_cv_dt();
    { extern void lich_audio_update(void); lich_audio_update(); }   /* música en streaming y fundidos */
    screen_begin_();
    return true;
}
void lich_cv_present(void) {
    if (!cv_in_frame) return;
    screen_present_();
    frame_no_++;
    const char* shot = getenv("LICH_SCREENSHOT");
    if (shot && max_frames_ >= 0 && frame_no_ == max_frames_) TakeScreenshot(shot);
    EndDrawing(); cv_in_frame = 0;
    int64_t a = lich_allocations(); allocs_last_ = a - allocs_mark_; allocs_mark_ = a;
}
void lich_cv_close(void) { lich_clock_hook = NULL; if (cv_open_) { if (cv_in_frame) EndDrawing(); CloseWindow(); cv_open_ = 0; } }

/* ---- dibujo 2D ----------------------------------------------------------- */
void lich_cv_clear(uint32_t c) { ClearBackground(C(c)); }
void lich_cv_rect(double x, double y, double w, double h, uint32_t c) { DrawRectangleRec((Rectangle){ (float)x, (float)y, (float)w, (float)h }, C(c)); }
void lich_cv_rect_lines(double x, double y, double w, double h, double th, uint32_t c) { DrawRectangleLinesEx((Rectangle){ (float)x, (float)y, (float)w, (float)h }, (float)th, C(c)); }
void lich_cv_round_rect(double x, double y, double w, double h, double r, uint32_t c) {
    double m = w < h ? w : h; float rr = m > 0 ? (float)(2 * r / m) : 0; if (rr > 1) rr = 1;
    DrawRectangleRounded((Rectangle){ (float)x, (float)y, (float)w, (float)h }, rr, 8, C(c));
}
void lich_cv_circle(double x, double y, double r, uint32_t c) { DrawCircleV((Vector2){ (float)x, (float)y }, (float)r, C(c)); }
void lich_cv_circle_lines(double x, double y, double r, double th, uint32_t c) { DrawRing((Vector2){ (float)x, (float)y }, (float)(r - th), (float)r, 0, 360, 48, C(c)); }
void lich_cv_line(double x1, double y1, double x2, double y2, double th, uint32_t c) { DrawLineEx((Vector2){ (float)x1, (float)y1 }, (Vector2){ (float)x2, (float)y2 }, (float)th, C(c)); }
void lich_cv_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c) {
    Vector2 a = { (float)x1, (float)y1 }, b = { (float)x2, (float)y2 }, d = { (float)x3, (float)y3 };
    /* raylib espera orden antihorario */
    if ((b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x) > 0) DrawTriangle(a, d, b, C(c)); else DrawTriangle(a, b, d, C(c));
}
void lich_cv_text(lich_str s, double x, double y, double size, uint32_t c) {
    DrawTextEx(GetFontDefault(), lich_str_cstr(s), (Vector2){ (float)x, (float)y }, (float)size, (float)(size / 10), C(c));
}
double lich_cv_text_width(lich_str s, double size) { return MeasureTextEx(GetFontDefault(), lich_str_cstr(s), (float)size, (float)(size / 10)).x; }

/* ---- texturas -------------------------------------------------------------- */
static Texture2D* tex_; static int ntex_ = 1, ctex_;          /* tabla que crece sola */
static RenderTexture2D* rt_;                                 /* lienzos: rt_[id].id != 0 */
static void tex_grow_(void) {
    if (ntex_ >= ctex_) {
        int old = ctex_; ctex_ = ctex_ ? ctex_ * 2 : 256;
        tex_ = (Texture2D*)realloc(tex_, (size_t)ctex_ * sizeof *tex_);
        rt_ = (RenderTexture2D*)realloc(rt_, (size_t)ctex_ * sizeof *rt_);
        memset(rt_ + old, 0, (size_t)(ctex_ - old) * sizeof *rt_);
    }
}
static float flipv_(int64_t id) { return rt_[id].id ? -1.0f : 1.0f; }
static int default_smooth_;
void lich_cv_default_filter(bool smooth) { default_smooth_ = smooth; }
int64_t lich_cv_texture_load(lich_str path) {
    Texture2D t = LoadTexture(lich_str_cstr(path)); if (t.id == 0) return 0;
    if (default_smooth_) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    tex_grow_(); tex_[ntex_] = t; return ntex_++;
}
int64_t lich_cv_texture_pixels(int64_t w, int64_t h, const uint32_t* px) {
    if (w <= 0 || h <= 0) return 0;
    tex_grow_();
    unsigned char* buf = (unsigned char*)malloc((size_t)(w * h * 4));
    for (int64_t i = 0; i < w * h; i++) { buf[i*4] = px[i] >> 24; buf[i*4+1] = px[i] >> 16; buf[i*4+2] = px[i] >> 8; buf[i*4+3] = px[i]; }
    Image img = { buf, (int)w, (int)h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    tex_[ntex_] = LoadTextureFromImage(img); free(buf);
    if (default_smooth_) SetTextureFilter(tex_[ntex_], TEXTURE_FILTER_BILINEAR);
    return ntex_++;
}
int64_t lich_cv_texture_w(int64_t id) { return id > 0 && id < ntex_ ? tex_[id].width : 0; }
int64_t lich_cv_texture_h(int64_t id) { return id > 0 && id < ntex_ ? tex_[id].height : 0; }
void lich_cv_texture_filter(int64_t id, bool smooth) { if (id > 0 && id < ntex_) SetTextureFilter(tex_[id], smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT); }
void lich_cv_image_part(int64_t id, double sx, double sy, double sw, double sh, double x, double y, double w, double h, uint32_t tint) {
    if (id <= 0 || id >= ntex_) return;
    DrawTexturePro(tex_[id], (Rectangle){ (float)sx, (float)sy, (float)sw, (float)sh * flipv_(id) }, (Rectangle){ (float)x, (float)y, (float)w, (float)h }, (Vector2){ 0, 0 }, 0, C(tint));
}
void lich_cv_image(int64_t id, double x, double y, double w, double h, uint32_t tint) {
    if (id > 0 && id < ntex_) lich_cv_image_part(id, 0, 0, tex_[id].width, tex_[id].height, x, y, w, h, tint);
}
void lich_cv_image_ex(int64_t id, double sx, double sy, double sw, double sh, double cx, double cy, double w, double h,
                     double rot, bool fx, bool fy, uint32_t tint) {
    if (id <= 0 || id >= ntex_) return;
    Rectangle src = { (float)sx, (float)sy, (float)(fx ? -sw : sw), (float)(fy ? -sh : sh) * flipv_(id) };
    DrawTexturePro(tex_[id], src, (Rectangle){ (float)cx, (float)cy, (float)w, (float)h }, (Vector2){ (float)(w / 2), (float)(h / 2) }, (float)rot, C(tint));
}

/* ---- cámara 2D y ventana -------------------------------------------------- */
void lich_cv_camera2d_begin(double x, double y, double zoom, double rot) {
    float ox = lich_cv_width() / 2.0f, oy = lich_cv_height() / 2.0f;
    if (rg_depth_ > 0) { int k = rg_depth_ - 1; ox = rg_x_[k] + rg_w_[k] / 2.0f; oy = rg_y_[k] + rg_h_[k] / 2.0f; }
    cam2d = (Camera2D){ { ox, oy }, { (float)x, (float)y }, (float)rot, (float)zoom };
    BeginMode2D(cam2d); cv_in_cam_ = 1;
}
void lich_cv_camera2d_end(void) { EndMode2D(); cv_in_cam_ = 0; }
/* Orden por capa e Y: raylib no deja guardar figuras para ordenarlas, así que aquí se
 * dibujan en el orden en que llegan (sólo el backend de Windows las ordena). */
void lich_cv_sort_begin(void) {}
void lich_cv_sort_key(double layer, double y) { (void)layer; (void)y; }
void lich_cv_sort_end(void) {}
static int blend_ = 0;
void lich_cv_blend(int64_t mode) {
    static const int modos[4] = { BLEND_ALPHA, BLEND_ADDITIVE, BLEND_MULTIPLIED, BLEND_ADD_COLORS };
    if (mode < 0 || mode > 3) mode = 0;
    if (blend_ != 0) EndBlendMode();
    blend_ = (int)mode;
    if (blend_ != 0) BeginBlendMode(modos[blend_]);
}
int64_t lich_cv_get_blend(void) { return blend_; }
void lich_cv_image_ex2(int64_t id, double sx, double sy, double sw, double sh, double cx, double cy, double w, double h,
                      double rot, bool flip_x, bool flip_y, uint32_t tint, double ox, double oy) {
    if (id <= 0 || id >= ntex_) return;
    Rectangle src = { (float)sx, (float)sy, (float)(flip_x ? -sw : sw), (float)(flip_y ? -sh : sh) * flipv_(id) };
    DrawTexturePro(tex_[id], src, (Rectangle){ (float)cx, (float)cy, (float)w, (float)h }, (Vector2){ (float)(w * ox), (float)(h * oy) }, (float)rot, C(tint));
}
/* raylib ya agrupa las figuras en lotes (rlgl): vaciar = enviar el lote actual. */
void lich_cv_flush(void) { rlDrawRenderBatchActive(); }
/* zona visible del mundo (para recortar mapas y listas grandes) */
static Rectangle view_rl_(void) {
    Vector2 a = GetScreenToWorld2D((Vector2){ 0, 0 }, cam2d), b = GetScreenToWorld2D((Vector2){ (float)GetScreenWidth(), 0 }, cam2d);
    Vector2 c = GetScreenToWorld2D((Vector2){ (float)GetScreenWidth(), (float)GetScreenHeight() }, cam2d), d = GetScreenToWorld2D((Vector2){ 0, (float)GetScreenHeight() }, cam2d);
    float x0 = fminf(fminf(a.x, b.x), fminf(c.x, d.x)), x1 = fmaxf(fmaxf(a.x, b.x), fmaxf(c.x, d.x));
    float y0 = fminf(fminf(a.y, b.y), fminf(c.y, d.y)), y1 = fmaxf(fmaxf(a.y, b.y), fmaxf(c.y, d.y));
    if (!cv_in_cam_) return (Rectangle){ 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() };
    return (Rectangle){ x0, y0, x1 - x0, y1 - y0 };
}
void lich_cv_nocull(void) {}
double lich_cv_view_left(void) { return view_rl_().x; }
double lich_cv_view_top(void) { return view_rl_().y; }
double lich_cv_view_right(void) { Rectangle r = view_rl_(); return r.x + r.width; }
double lich_cv_view_bottom(void) { Rectangle r = view_rl_(); return r.y + r.height; }
bool lich_cv_visible(double x, double y, double w, double h) {
    Rectangle r = view_rl_(); return !(x + w < r.x || x > r.x + r.width || y + h < r.y || y > r.y + r.height);
}
int64_t lich_cv_stat_culled(void) { return -1; }
/* Los contadores del renderizador sólo existen en el backend de Windows. */
int64_t lich_cv_stat_draws(void) { return -1; }
int64_t lich_cv_stat_verts(void) { return -1; }
int64_t lich_cv_stat_tex(void) { return -1; }
int64_t lich_cv_stat_allocs(void) { return allocs_last_; }
double lich_cv_screen_to_world_x(double sx, double sy) { return GetScreenToWorld2D((Vector2){ (float)sx, (float)sy }, cam2d).x; }
double lich_cv_screen_to_world_y(double sx, double sy) { return GetScreenToWorld2D((Vector2){ (float)sx, (float)sy }, cam2d).y; }
void lich_cv_fullscreen(bool on) { if (on != IsWindowFullscreen()) ToggleFullscreen(); }
bool lich_cv_is_fullscreen(void) { return IsWindowFullscreen(); }
void lich_cv_show_cursor(bool on) { if (on) ShowCursor(); else HideCursor(); }
void lich_cv_resize(int64_t w, int64_t h) { SetWindowSize((int)w, (int)h); }

/* ---- entrada ---------------------------------------------------------------- */
bool lich_cv_key_down(int64_t k) { int r = key_rl(k); return r && IsKeyDown(r); }
bool lich_cv_key_pressed(int64_t k) { int r = key_rl(k); return r && IsKeyPressed(r); }
bool lich_cv_key_released(int64_t k) { int r = key_rl(k); return r && IsKeyReleased(r); }
static double comp_x_, comp_y_, comp_k_ = 1;                 /* dónde se ve la pantalla virtual */
static int virt_w_, virt_h_;
double lich_cv_mouse_x(void) { return virt_w_ ? (GetMouseX() - comp_x_) / comp_k_ : GetMouseX(); }
double lich_cv_mouse_y(void) { return virt_w_ ? (GetMouseY() - comp_y_) / comp_k_ : GetMouseY(); }
bool lich_cv_mouse_down(int64_t b) { return IsMouseButtonDown((int)b); }
bool lich_cv_mouse_pressed(int64_t b) { return IsMouseButtonPressed((int)b); }
bool lich_cv_mouse_released(int64_t b) { return IsMouseButtonReleased((int)b); }
double lich_cv_wheel(void) { return GetMouseWheelMove(); }
int64_t lich_cv_char_count(void) { return nchars_; }
int64_t lich_cv_char_at(int64_t i) { return i >= 0 && i < nchars_ ? chars_[i] : 0; }
static double real_dt_(void) { double d = GetFrameTime(); return d > 0.25 ? 0.25 : d; }
double lich_cv_real_dt(void) { return real_dt_(); }
double lich_cv_dt(void) { return g_paused_ ? 0 : real_dt_() * g_scale_; }
double lich_cv_game_time(void) { return g_time_; }
void lich_cv_target_fps(int64_t fps) { SetTargetFPS((int)(fps > 0 ? fps : 0)); }
void lich_cv_pause(bool on) { g_paused_ = on; }
bool lich_cv_paused(void) { return g_paused_; }
void lich_cv_set_time_scale(double s) { g_scale_ = s < 0 ? 0 : s; }
double lich_cv_time_scale(void) { return g_scale_; }
double lich_cv_time(void) { return GetTime(); }
int64_t lich_cv_fps(void) { return GetFPS(); }
int64_t lich_cv_width(void) { return virt_w_ ? virt_w_ : GetScreenWidth(); }
int64_t lich_cv_height(void) { return virt_w_ ? virt_h_ : GetScreenHeight(); }
int64_t lich_cv_frame(void) { return frame_no_; }

/* mandos: botones con las máscaras de XInput, ejes como en Windows (Y hacia arriba positivo) */
static int pad_rl(int64_t mask) {
    switch (mask) {
        case 0x0001: return GAMEPAD_BUTTON_LEFT_FACE_UP; case 0x0002: return GAMEPAD_BUTTON_LEFT_FACE_DOWN;
        case 0x0004: return GAMEPAD_BUTTON_LEFT_FACE_LEFT; case 0x0008: return GAMEPAD_BUTTON_LEFT_FACE_RIGHT;
        case 0x0010: return GAMEPAD_BUTTON_MIDDLE_RIGHT; case 0x0020: return GAMEPAD_BUTTON_MIDDLE_LEFT;
        case 0x0040: return GAMEPAD_BUTTON_LEFT_THUMB; case 0x0080: return GAMEPAD_BUTTON_RIGHT_THUMB;
        case 0x0100: return GAMEPAD_BUTTON_LEFT_TRIGGER_1; case 0x0200: return GAMEPAD_BUTTON_RIGHT_TRIGGER_1;
        case 0x1000: return GAMEPAD_BUTTON_RIGHT_FACE_DOWN; case 0x2000: return GAMEPAD_BUTTON_RIGHT_FACE_RIGHT;
        case 0x4000: return GAMEPAD_BUTTON_RIGHT_FACE_LEFT; case 0x8000: return GAMEPAD_BUTTON_RIGHT_FACE_UP;
    }
    return 0;
}
bool lich_cv_pad_connected(int64_t i) { return IsGamepadAvailable((int)i); }
bool lich_cv_pad_down(int64_t i, int64_t b) { return IsGamepadAvailable((int)i) && IsGamepadButtonDown((int)i, pad_rl(b)); }
bool lich_cv_pad_pressed(int64_t i, int64_t b) { return IsGamepadAvailable((int)i) && IsGamepadButtonPressed((int)i, pad_rl(b)); }
double lich_cv_pad_axis(int64_t i, int64_t a) {
    if (!IsGamepadAvailable((int)i)) return 0;
    double v;
    switch (a) {
        case 0: v = GetGamepadAxisMovement((int)i, GAMEPAD_AXIS_LEFT_X); break;
        case 1: v = -GetGamepadAxisMovement((int)i, GAMEPAD_AXIS_LEFT_Y); break;
        case 2: v = GetGamepadAxisMovement((int)i, GAMEPAD_AXIS_RIGHT_X); break;
        case 3: v = -GetGamepadAxisMovement((int)i, GAMEPAD_AXIS_RIGHT_Y); break;
        case 4: return (GetGamepadAxisMovement((int)i, GAMEPAD_AXIS_LEFT_TRIGGER) + 1) / 2;
        case 5: return (GetGamepadAxisMovement((int)i, GAMEPAD_AXIS_RIGHT_TRIGGER) + 1) / 2;
        default: return 0;
    }
    return (v > -0.15 && v < 0.15) ? 0 : v;
}
void lich_cv_pad_vibrate(int64_t i, double l, double r) { (void)i; (void)l; (void)r; }

/* ---- sonido simple, diálogos y portapapeles ---------------------------------- */
static Sound wav_cache_[64]; static char* wav_names_[64]; static int nwav_ = 0;
void lich_cv_play_wav(lich_str path) {
    if (!IsAudioDeviceReady()) InitAudioDevice();
    const char* p = lich_str_cstr(path);
    for (int i = 0; i < nwav_; i++) if (!strcmp(wav_names_[i], p)) { PlaySound(wav_cache_[i]); return; }
    if (nwav_ >= 64) return;
    wav_cache_[nwav_] = LoadSound(p); wav_names_[nwav_] = strdup(p); PlaySound(wav_cache_[nwav_++]);
}
void lich_cv_stop_sound(void) { for (int i = 0; i < nwav_; i++) StopSound(wav_cache_[i]); }
static lich_str run_dialog(const char* cmd) {
    FILE* f = popen(cmd, "r"); if (!f) return LICH_S("");
    char buf[2048] = {0}; size_t n = fread(buf, 1, sizeof buf - 1, f); pclose(f);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    char* d = (char*)lich_temp_alloc((int64_t)n + 1); memcpy(d, buf, n + 1); return (lich_str){ d, (int64_t)n, 1 };
}
lich_str lich_cv_open_file(lich_str title, lich_str filter, bool save) {
    (void)filter; char cmd[1024];
#ifdef __APPLE__
    snprintf(cmd, sizeof cmd, "osascript -e 'POSIX path of (choose %s with prompt \"%s\")' 2>/dev/null", save ? "file name" : "file", lich_str_cstr(title));
#else
    snprintf(cmd, sizeof cmd, "zenity --file-selection %s --title=\"%s\" 2>/dev/null", save ? "--save" : "", lich_str_cstr(title));
#endif
    return run_dialog(cmd);
}
int64_t lich_cv_message(lich_str title, lich_str text, int64_t kind) {
    char cmd[2048];
#ifdef __APPLE__
    snprintf(cmd, sizeof cmd, "osascript -e 'display dialog \"%s\" with title \"%s\"%s' >/dev/null 2>&1", lich_str_cstr(text), lich_str_cstr(title), kind == 1 ? "" : " buttons {\"OK\"}");
#else
    snprintf(cmd, sizeof cmd, "zenity --%s --title=\"%s\" --text=\"%s\" 2>/dev/null", kind == 1 ? "question" : kind >= 2 ? "warning" : "info", lich_str_cstr(title), lich_str_cstr(text));
#endif
    return system(cmd) == 0 ? 1 : 0;
}
bool lich_cv_set_clipboard(lich_str s) { SetClipboardText(lich_str_cstr(s)); return true; }
lich_str lich_cv_get_clipboard(void) { const char* t = GetClipboardText(); return t ? lich_str_from_cstr(t) : LICH_S(""); }

/* ---- 3D ---------------------------------------------------------------------- */
static uint32_t clear3d_;
void lich_cv_begin3d(uint32_t clear, double fov, double aspect) { (void)aspect; clear3d_ = clear; cam_fov_ = fov; ClearBackground(C(clear)); }
void lich_cv_camera(double ex, double ey, double ez, double tx, double ty, double tz) {
    if (cv_in_3d) EndMode3D();
    Camera3D cam = { { (float)ex, (float)ey, (float)ez }, { (float)tx, (float)ty, (float)tz }, { 0, 1, 0 }, (float)cam_fov_, CAMERA_PERSPECTIVE };
    BeginMode3D(cam); cv_in_3d = 1;
}
void lich_cv_cube(double x, double y, double z, double s, double angle, uint32_t c) {
    rlPushMatrix(); rlTranslatef((float)x, (float)y, (float)z); rlRotatef((float)angle, 0.3f, 1, 0.1f);
    DrawCube((Vector3){ 0, 0, 0 }, (float)s, (float)s, (float)s, C(c));
    DrawCubeWires((Vector3){ 0, 0, 0 }, (float)s, (float)s, (float)s, Fade(BLACK, 0.25f));
    rlPopMatrix();
}
void lich_cv_sphere(double x, double y, double z, double r, uint32_t c) { DrawSphere((Vector3){ (float)x, (float)y, (float)z }, (float)r, C(c)); }
void lich_cv_line3d(double x1, double y1, double z1, double x2, double y2, double z2, uint32_t c) {
    DrawLine3D((Vector3){ (float)x1, (float)y1, (float)z1 }, (Vector3){ (float)x2, (float)y2, (float)z2 }, C(c));
}
void lich_cv_tri3d(double x1, double y1, double z1, double x2, double y2, double z2, double x3, double y3, double z3, uint32_t c) {
    DrawTriangle3D((Vector3){ (float)x1, (float)y1, (float)z1 }, (Vector3){ (float)x2, (float)y2, (float)z2 }, (Vector3){ (float)x3, (float)y3, (float)z3 }, C(c));
}
void lich_cv_grid(int64_t n, double sp) { DrawGrid((int)(n * 2), (float)sp); }
void lich_cv_end3d(void) { if (cv_in_3d) { EndMode3D(); cv_in_3d = 0; } }

/* ---- mallas 3D de std/gfx (versión raylib: triángulo a triángulo) ----------- */
#include "lich_g3d_common.h"
void lich_g3_light(bool on, double dx, double dy, double dz, uint32_t c, double ambient) { (void)on; (void)dx; (void)dy; (void)dz; (void)c; (void)ambient; }
void lich_g3_fog(bool on, uint32_t c, double start, double end) { (void)on; (void)c; (void)start; (void)end; }
static int g3_wire = 0;
void lich_g3_wireframe(bool on) { g3_wire = on; }
static Vector3 g3_xf(const float* p, double x, double y, double z, double rx, double ry, double rz, double sx, double sy, double sz) {
    double px = p[0] * sx, py = p[1] * sy, pz = p[2] * sz, a, b;
    double cz = cos(rz * DEG2RAD), sn = sin(rz * DEG2RAD); a = px * cz - py * sn; b = px * sn + py * cz; px = a; py = b;
    double cx = cos(rx * DEG2RAD); sn = sin(rx * DEG2RAD); a = py * cx - pz * sn; b = py * sn + pz * cx; py = a; pz = b;
    double cy = cos(ry * DEG2RAD); sn = sin(ry * DEG2RAD); a = px * cy + pz * sn; b = -px * sn + pz * cy; px = a; pz = b;
    return (Vector3){ (float)(px + x), (float)(py + y), (float)(pz + z) };
}
void lich_g3_draw(int64_t id, double x, double y, double z, double rx, double ry, double rz, double sx, double sy, double sz, uint32_t c) {
    g3_mesh* m = g3_get(id);
    if (!m) return;
    for (int64_t i = 0; i < m->tris; i++) {
        const float* v = m->v + i * 9; const float* n = m->n + i * 9;
        double k = 0.55 + 0.45 * fabs(n[1] * 0.8 + n[0] * 0.2);
        Color col = { (unsigned char)(((c >> 24) & 255) * k), (unsigned char)(((c >> 16) & 255) * k), (unsigned char)(((c >> 8) & 255) * k), (unsigned char)(c & 255) };
        Vector3 a = g3_xf(v, x, y, z, rx, ry, rz, sx, sy, sz), b = g3_xf(v + 3, x, y, z, rx, ry, rz, sx, sy, sz), d = g3_xf(v + 6, x, y, z, rx, ry, rz, sx, sy, sz);
        if (g3_wire) { DrawLine3D(a, b, col); DrawLine3D(b, d, col); DrawLine3D(d, a, col); }
        else DrawTriangle3D(a, b, d, col);
    }
}

/* ---- formas comunes (lich_shapes.h) --------------------------------------------- */
static void shape_tri(double x1, double y1, double x2, double y2, double x3, double y3, uint32_t c1, uint32_t c2, uint32_t c3) {
    /* rlgl: un triángulo con un color por vértice (raylib espera sentido antihorario) */
    rlBegin(RL_TRIANGLES);
    rlColor4ub((unsigned char)(c1 >> 24), (unsigned char)(c1 >> 16), (unsigned char)(c1 >> 8), (unsigned char)c1); rlVertex2f((float)x1, (float)y1);
    rlColor4ub((unsigned char)(c3 >> 24), (unsigned char)(c3 >> 16), (unsigned char)(c3 >> 8), (unsigned char)c3); rlVertex2f((float)x3, (float)y3);
    rlColor4ub((unsigned char)(c2 >> 24), (unsigned char)(c2 >> 16), (unsigned char)(c2 >> 8), (unsigned char)c2); rlVertex2f((float)x2, (float)y2);
    rlEnd();
}
static int shape_cull(double x0, double y0, double x1, double y1) { return !lich_cv_visible(x0, y0, x1 - x0, y1 - y0); }
static void tex_size(int64_t id, double* w, double* h) { if (id > 0 && id < ntex_) { *w = tex_[id].width; *h = tex_[id].height; } else *w = *h = 0; }
#include "lich_shapes.h"

/* ---- lienzos, resolución virtual y efectos ------------------------------------ */
int64_t lich_cv_canvas_new(int64_t w, int64_t h) {
    if (w <= 0 || h <= 0 || !cv_open_) return 0;
    RenderTexture2D r = LoadRenderTexture((int)w, (int)h); if (r.id == 0) return 0;
    tex_grow_(); tex_[ntex_] = r.texture; rt_[ntex_] = r; return ntex_++;
}
static int canvas_depth_;
bool lich_cv_canvas_begin(int64_t id) {
    if (id <= 0 || id >= ntex_ || !rt_[id].id) return false;
    BeginTextureMode(rt_[id]); canvas_depth_++; return true;   /* raylib no anida lienzos */
}
void lich_cv_canvas_end(void) { if (canvas_depth_ > 0) { EndTextureMode(); canvas_depth_--; } }
void lich_cv_clear_transparent(void) { ClearBackground((Color){ 0, 0, 0, 0 }); }
static RenderTexture2D scr_rt_; static int pix_n_ = 1;
static uint32_t fade_c_, flash_c_; static double fade_a_, vign_, flash_dur_, flash_t_;
void lich_cv_virtual_size(int64_t w, int64_t h) { virt_w_ = w > 0 ? (int)w : 0; virt_h_ = h > 0 ? (int)h : 0; }
void lich_cv_screen_fade(uint32_t c, double a) { fade_c_ = c; fade_a_ = a < 0 ? 0 : a > 1 ? 1 : a; }
void lich_cv_screen_flash(uint32_t c, double secs) { flash_c_ = c; flash_dur_ = secs > 0 ? secs : 0; flash_t_ = 0; }
void lich_cv_screen_vignette(double s) { vign_ = s < 0 ? 0 : s > 1 ? 1 : s; }
void lich_cv_screen_pixelate(int64_t n) { pix_n_ = n < 1 ? 1 : (int)n; }
static void screen_begin_(void) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    int lw = virt_w_ ? virt_w_ : sw, lh = virt_w_ ? virt_h_ : sh;
    if (virt_w_) {
        double k = (double)(sw / lw < sh / lh ? sw / lw : sh / lh);
        if (k < 1) k = (double)sw / lw < (double)sh / lh ? (double)sw / lw : (double)sh / lh;
        comp_k_ = k; comp_x_ = (int)((sw - lw * k) / 2); comp_y_ = (int)((sh - lh * k) / 2);
    }
    if (virt_w_ || pix_n_ > 1) {
        int tw = lw / pix_n_, th = lh / pix_n_; if (tw < 1) tw = 1; if (th < 1) th = 1;
        if (scr_rt_.texture.width != tw || scr_rt_.texture.height != th) {
            if (scr_rt_.id) UnloadRenderTexture(scr_rt_);
            scr_rt_ = LoadRenderTexture(tw, th);
        }
        BeginTextureMode(scr_rt_);
        rlMatrixMode(RL_PROJECTION); rlLoadIdentity(); rlOrtho(0, lw, lh, 0, 0, 1);   /* dibujar en coordenadas lógicas */
        rlMatrixMode(RL_MODELVIEW); rlLoadIdentity();
    }
}
static void screen_present_(void) {
    while (canvas_depth_ > 0) lich_cv_canvas_end();
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    if (virt_w_ || pix_n_ > 1) {
        EndTextureMode();
        ClearBackground(BLACK);
        Rectangle src = { 0, 0, (float)scr_rt_.texture.width, -(float)scr_rt_.texture.height };
        Rectangle dst = virt_w_ ? (Rectangle){ (float)comp_x_, (float)comp_y_, (float)(virt_w_ * comp_k_), (float)(virt_h_ * comp_k_) }
                                : (Rectangle){ 0, 0, (float)sw, (float)sh };
        DrawTexturePro(scr_rt_.texture, src, dst, (Vector2){ 0, 0 }, 0, WHITE);
    }
    if (vign_ > 0) {
        Color neg = { 0, 0, 0, (unsigned char)(vign_ * 200) }, nada = { 0, 0, 0, 0 };
        int bw = sw / 4, bh = sh / 4;
        DrawRectangleGradientH(0, 0, bw, sh, neg, nada); DrawRectangleGradientH(sw - bw, 0, bw, sh, nada, neg);
        DrawRectangleGradientV(0, 0, sw, bh, neg, nada); DrawRectangleGradientV(0, sh - bh, sw, bh, nada, neg);
    }
    if (fade_a_ > 0) DrawRectangle(0, 0, sw, sh, C((fade_c_ & 0xFFFFFF00u) | (uint32_t)(fade_a_ * (fade_c_ & 255))));
    if (flash_dur_ > 0) {
        double a = 1 - flash_t_ / flash_dur_;
        if (a <= 0) flash_dur_ = 0; else DrawRectangle(0, 0, sw, sh, C((flash_c_ & 0xFFFFFF00u) | (uint32_t)(a * (flash_c_ & 255))));
        flash_t_ += GetFrameTime();
    }
}

/* ---- shaders 2D (mismo código Lich: se adapta a GLSL 330) ------------------------ */
static Shader* shs_; static int nshs_ = 1, cshs_; static char sh_err_[256];
int64_t lich_cv_shader_new(lich_str code) {
    sh_err_[0] = 0;
    const char* head = "#version 330\nin vec2 fragTexCoord; in vec4 fragColor; uniform sampler2D texture0;\n"
                       "uniform float time; uniform vec2 texel; out vec4 finalColor;\n#define texture2D texture\n";
    const char* tail = "\nvoid main() { finalColor = effect(fragColor, texture0, fragTexCoord); }\n";
    size_t n = strlen(head) + (size_t)code.len + strlen(tail) + 1;
    char* fs = (char*)malloc(n); snprintf(fs, n, "%s%.*s%s", head, (int)code.len, code.ptr, tail);
    Shader sh = LoadShaderFromMemory(NULL, fs); free(fs);
    if (sh.id == 0 || sh.id == rlGetShaderIdDefault()) { snprintf(sh_err_, sizeof sh_err_, "el shader no compila (mira la consola de raylib)"); return 0; }
    if (nshs_ >= cshs_) { cshs_ = cshs_ ? cshs_ * 2 : 16; shs_ = (Shader*)realloc(shs_, (size_t)cshs_ * sizeof *shs_); }
    shs_[nshs_] = sh; return nshs_++;
}
lich_str lich_cv_shader_error(void) { return lich_str_from_cstr(sh_err_); }
static int sh_active_;
void lich_cv_shader_use(int64_t id) {
    if (sh_active_) { EndShaderMode(); sh_active_ = 0; }
    if (id <= 0 || id >= nshs_) return;
    float t = (float)g_time_; SetShaderValue(shs_[id], GetShaderLocation(shs_[id], "time"), &t, SHADER_UNIFORM_FLOAT);
    BeginShaderMode(shs_[id]); sh_active_ = 1;
}
void lich_cv_shader_set1(int64_t id, lich_str name, double v) {
    if (id <= 0 || id >= nshs_) return; float f = (float)v;
    SetShaderValue(shs_[id], GetShaderLocation(shs_[id], lich_str_cstr(name)), &f, SHADER_UNIFORM_FLOAT);
}
void lich_cv_shader_set2(int64_t id, lich_str name, double x, double y) {
    if (id <= 0 || id >= nshs_) return; float f[2] = { (float)x, (float)y };
    SetShaderValue(shs_[id], GetShaderLocation(shs_[id], lich_str_cstr(name)), f, SHADER_UNIFORM_VEC2);
}
void lich_cv_shader_set_color(int64_t id, lich_str name, uint32_t c) {
    if (id <= 0 || id >= nshs_) return;
    float f[4] = { ((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f };
    SetShaderValue(shs_[id], GetShaderLocation(shs_[id], lich_str_cstr(name)), f, SHADER_UNIFORM_VEC4);
}

/* ---- texto con formato y fuentes TTF (lich_text.h) ---------------------------------- */
static Font* fonts_; static int nfonts_ = 1, cfonts_;        /* 0 = la fuente de raylib */
static Font font_of_(int fid) { return (fid > 0 && fid < nfonts_) ? fonts_[fid] : GetFontDefault(); }
int64_t lich_cv_font_load(lich_str path, bool sharp) {
    Font f = LoadFontEx(lich_str_cstr(path), 32, NULL, 0);
    if (f.texture.id == 0) return -1;
    SetTextureFilter(f.texture, sharp ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
    if (nfonts_ >= cfonts_) { cfonts_ = cfonts_ ? cfonts_ * 2 : 8; fonts_ = (Font*)realloc(fonts_, (size_t)cfonts_ * sizeof *fonts_); }
    fonts_[nfonts_] = f; return nfonts_++;
}
static double txt_adv(int fid, double size, int cp) {
    Font f = font_of_(fid); int gi = GetGlyphIndex(f, cp); double k = size / f.baseSize;
    double a = f.glyphs[gi].advanceX ? f.glyphs[gi].advanceX : f.recs[gi].width;
    return a * k + (fid == 0 ? size / 10 : 0);
}
static double txt_line_h(int fid, double size) { (void)fid; return size * 1.25; }
static double txt_kern(int fid, double size, int a, int b) { (void)fid; (void)size; (void)a; (void)b; return 0; }   /* raylib no da kerning */
static void txt_glyph(int fid, double size, int cp, double x, double y, uint32_t c) {
    DrawTextCodepoint(font_of_(fid), cp, (Vector2){ (float)x, (float)y }, (float)size, C(c));
}
static int txt_next_cp(const char* s, int64_t n, int64_t* i) {
    int bytes = 0; int cp = GetCodepointNext(s + *i, &bytes); if (bytes <= 0) bytes = 1; (void)n; *i += bytes; return cp;
}
#include "lich_text.h"

/* ---- regiones (pantalla dividida) ---------------------------------------------- */
void lich_cv_region_begin(double x, double y, double w, double h) {
    if (rg_depth_ >= 8) return;
    rlDrawRenderBatchActive();
    BeginScissorMode((int)x, (int)y, (int)w, (int)h);
    rlPushMatrix(); rlTranslatef((float)x, (float)y, 0);
    rg_x_[rg_depth_] = (int)x; rg_y_[rg_depth_] = (int)y; rg_w_[rg_depth_] = (int)w; rg_h_[rg_depth_] = (int)h; rg_depth_++;
}
void lich_cv_region_end(void) {
    if (rg_depth_ <= 0) return;
    rlDrawRenderBatchActive(); rlPopMatrix(); EndScissorMode(); rg_depth_--;
}

/* ---- ratón relativo ---------------------------------------------------------- */
static int mlock_;
void lich_cv_mouse_lock(bool on) { if (on == mlock_) return; mlock_ = on; if (on) DisableCursor(); else EnableCursor(); }
bool lich_cv_mouse_locked(void) { return mlock_; }
/* grabar y repetir la entrada: sólo en Windows por ahora (debug.record/replay devuelven false) */
bool lich_cv_record_start(lich_str path, int64_t seed) { (void)path; (void)seed; return false; }
int64_t lich_cv_replay_start(lich_str path) { (void)path; return -1; }
void lich_cv_record_stop(void) {}
bool lich_cv_recording(void) { return false; }
bool lich_cv_replaying(void) { return false; }
int64_t lich_cv_record_frames(void) { return 0; }
double lich_cv_mouse_dx(void) { return mlock_ ? GetMouseDelta().x : 0; }
double lich_cv_mouse_dy(void) { return mlock_ ? GetMouseDelta().y : 0; }

/* ---- recursos: recarga y carga "en segundo plano" (aquí, al pedirla) ---------------- */
bool lich_cv_texture_replace(int64_t id, lich_str path) {
    if (id <= 0 || id >= ntex_ || rt_[id].id) return false;
    Texture2D t = LoadTexture(lich_str_cstr(path)); if (t.id == 0) return false;
    UnloadTexture(tex_[id]); tex_[id] = t; return true;
}
typedef struct { int64_t result; int state; char* text; int64_t tlen; } rjob_;
static rjob_* rj_; static int64_t nrj_, crj_;
int64_t lich_res_job(lich_str path, int64_t kind) {
    if (nrj_ == crj_) { crj_ = crj_ ? crj_ * 2 : 32; rj_ = (rjob_*)realloc(rj_, (size_t)crj_ * sizeof *rj_); }
    rjob_* j = &rj_[nrj_]; memset(j, 0, sizeof *j);
    if (kind == 0) { j->result = lich_cv_texture_load(path); j->state = j->result > 0 ? 2 : -1; }
    else { lich_str d = lich_fs_read(path); j->text = (char*)malloc((size_t)d.len + 1); memcpy(j->text, d.ptr, (size_t)d.len); j->text[d.len] = 0; j->tlen = d.len; j->state = 1; }
    return ++nrj_;
}
int64_t lich_res_state(int64_t id) { return id > 0 && id <= nrj_ ? rj_[id - 1].state : -1; }
int64_t lich_res_pump(int64_t max) { (void)max; return 0; }
int64_t lich_res_result(int64_t id) { return id > 0 && id <= nrj_ ? rj_[id - 1].result : 0; }
lich_str lich_res_text(int64_t id) {
    if (id <= 0 || id > nrj_ || rj_[id - 1].state != 1) return LICH_S("");
    rjob_* j = &rj_[id - 1]; lich_str r = lich_str_own((lich_str){ j->text, j->tlen, 1 }); free(j->text); j->text = NULL; j->state = 2; return r;
}
