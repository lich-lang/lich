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

static int cv_open_ = 0, cv_in_frame = 0, cv_in_3d = 0;
static long long frame_no_ = 0, max_frames_ = -1;
static int chars_[64]; static int nchars_ = 0;
static Camera2D cam2d = { {0, 0}, {0, 0}, 0, 1 };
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
    cv_open_ = 1; return true;
}
void lich_cv_vsync(bool on) { if (on) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT); }
void lich_cv_title(lich_str t) { SetWindowTitle(lich_str_cstr(t)); }
bool lich_cv_running(void) {
    if (!cv_open_) return false;
    if (cv_in_frame) { EndDrawing(); cv_in_frame = 0; }
    nchars_ = 0; int ch;
    while ((ch = GetCharPressed()) > 0 && nchars_ < 64) chars_[nchars_++] = ch;
    if (max_frames_ >= 0 && frame_no_ >= max_frames_) return false;
    if (WindowShouldClose()) return false;
    BeginDrawing(); cv_in_frame = 1;
    return true;
}
void lich_cv_present(void) {
    if (!cv_in_frame) return;
    frame_no_++;
    const char* shot = getenv("LICH_SCREENSHOT");
    if (shot && max_frames_ >= 0 && frame_no_ == max_frames_) TakeScreenshot(shot);
    EndDrawing(); cv_in_frame = 0;
}
void lich_cv_close(void) { if (cv_open_) { if (cv_in_frame) EndDrawing(); CloseWindow(); cv_open_ = 0; } }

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
static Texture2D tex_[1024]; static int ntex_ = 1;
int64_t lich_cv_texture_load(lich_str path) {
    if (ntex_ >= 1024) return 0;
    Texture2D t = LoadTexture(lich_str_cstr(path)); if (t.id == 0) return 0;
    tex_[ntex_] = t; return ntex_++;
}
int64_t lich_cv_texture_pixels(int64_t w, int64_t h, const uint32_t* px) {
    if (ntex_ >= 1024 || w <= 0 || h <= 0) return 0;
    unsigned char* buf = (unsigned char*)malloc((size_t)(w * h * 4));
    for (int64_t i = 0; i < w * h; i++) { buf[i*4] = px[i] >> 24; buf[i*4+1] = px[i] >> 16; buf[i*4+2] = px[i] >> 8; buf[i*4+3] = px[i]; }
    Image img = { buf, (int)w, (int)h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    tex_[ntex_] = LoadTextureFromImage(img); free(buf);
    return ntex_++;
}
int64_t lich_cv_texture_w(int64_t id) { return id > 0 && id < ntex_ ? tex_[id].width : 0; }
int64_t lich_cv_texture_h(int64_t id) { return id > 0 && id < ntex_ ? tex_[id].height : 0; }
void lich_cv_texture_filter(int64_t id, bool smooth) { if (id > 0 && id < ntex_) SetTextureFilter(tex_[id], smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT); }
void lich_cv_image_part(int64_t id, double sx, double sy, double sw, double sh, double x, double y, double w, double h, uint32_t tint) {
    if (id <= 0 || id >= ntex_) return;
    DrawTexturePro(tex_[id], (Rectangle){ (float)sx, (float)sy, (float)sw, (float)sh }, (Rectangle){ (float)x, (float)y, (float)w, (float)h }, (Vector2){ 0, 0 }, 0, C(tint));
}
void lich_cv_image(int64_t id, double x, double y, double w, double h, uint32_t tint) {
    if (id > 0 && id < ntex_) lich_cv_image_part(id, 0, 0, tex_[id].width, tex_[id].height, x, y, w, h, tint);
}
void lich_cv_image_ex(int64_t id, double sx, double sy, double sw, double sh, double cx, double cy, double w, double h,
                     double rot, bool fx, bool fy, uint32_t tint) {
    if (id <= 0 || id >= ntex_) return;
    Rectangle src = { (float)sx, (float)sy, (float)(fx ? -sw : sw), (float)(fy ? -sh : sh) };
    DrawTexturePro(tex_[id], src, (Rectangle){ (float)cx, (float)cy, (float)w, (float)h }, (Vector2){ (float)(w / 2), (float)(h / 2) }, (float)rot, C(tint));
}

/* ---- cámara 2D y ventana -------------------------------------------------- */
void lich_cv_camera2d_begin(double x, double y, double zoom, double rot) {
    cam2d = (Camera2D){ { GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f }, { (float)x, (float)y }, (float)rot, (float)zoom };
    BeginMode2D(cam2d);
}
void lich_cv_camera2d_end(void) { EndMode2D(); }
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
double lich_cv_mouse_x(void) { return GetMouseX(); }
double lich_cv_mouse_y(void) { return GetMouseY(); }
bool lich_cv_mouse_down(int64_t b) { return IsMouseButtonDown((int)b); }
bool lich_cv_mouse_pressed(int64_t b) { return IsMouseButtonPressed((int)b); }
bool lich_cv_mouse_released(int64_t b) { return IsMouseButtonReleased((int)b); }
double lich_cv_wheel(void) { return GetMouseWheelMove(); }
int64_t lich_cv_char_count(void) { return nchars_; }
int64_t lich_cv_char_at(int64_t i) { return i >= 0 && i < nchars_ ? chars_[i] : 0; }
double lich_cv_dt(void) { double d = GetFrameTime(); return d > 0.25 ? 0.25 : d; }
double lich_cv_time(void) { return GetTime(); }
int64_t lich_cv_fps(void) { return GetFPS(); }
int64_t lich_cv_width(void) { return GetScreenWidth(); }
int64_t lich_cv_height(void) { return GetScreenHeight(); }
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
