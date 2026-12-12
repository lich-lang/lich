/* ==========================================================================
 *  lich_text.h — texto con formato, común a los dos backends de `game`.
 *  Ajuste de línea, alineación, contorno, sombra, color por trozo y efecto de
 *  máquina de escribir. Cada backend define antes de incluirlo:
 *    txt_adv(fid, size, cp)            avance de una letra en píxeles
 *    txt_line_h(fid, size)             alto de una línea
 *    txt_glyph(fid, size, cp, x, y, c) dibuja una letra (esquina superior izquierda)
 *    txt_next_cp(s, n, &i)             siguiente carácter UTF-8
 *    txt_kern(fid, size, a, b)         ajuste de espacio entre las letras a y b (kerning)
 *
 *  Marcas de color dentro del texto:  "Tienes [c=FFD166]10 monedas[/c]"
 *  [c=RRGGBB] o [c=RRGGBBAA] cambia el color hasta [/c] (se pueden anidar);
 *  "[[" escribe un corchete.
 * ========================================================================== */
typedef struct { int cp; uint32_t col; double adv; } txt_ch;

static int txt_hex(const char* s, int n, uint32_t* out) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        char c = s[i]; int d;
        if (c >= '0' && c <= '9') d = c - '0'; else if (c >= 'a' && c <= 'f') d = c - 'a' + 10; else if (c >= 'A' && c <= 'F') d = c - 'A' + 10; else return 0;
        v = v * 16 + (uint32_t)d;
    }
    *out = v; return 1;
}

/* Convierte el texto en letras con su color, quitando las marcas. */
static int txt_parse(lich_str s, uint32_t base, int fid, double size, txt_ch** out) {
    int cap = (int)s.len + 1, n = 0;
    txt_ch* v = (txt_ch*)malloc(sizeof(txt_ch) * (size_t)cap);
    uint32_t stack[16]; int sp = 0; uint32_t col = base;
    for (int64_t i = 0; i < s.len;) {
        const char* p = s.ptr + i; int64_t left = s.len - i;
        if (p[0] == '[' && left >= 2 && p[1] == '[') { i += 2; v[n].cp = '['; v[n].col = col; v[n].adv = txt_adv(fid, size, '['); n++; continue; }
        if (p[0] == '[' && left >= 4 && p[1] == '/' && p[2] == 'c' && p[3] == ']') { i += 4; col = sp > 0 ? stack[--sp] : base; continue; }
        if (p[0] == '[' && left >= 10 && p[1] == 'c' && p[2] == '=') {
            int k = 3; while (k < left && k < 12 && p[k] != ']') k++;
            uint32_t c;
            if (k < left && p[k] == ']' && (k - 3 == 6 || k - 3 == 8) && txt_hex(p + 3, k - 3, &c)) {
                if (k - 3 == 6) c = (c << 8) | (base & 255);       /* sin alfa: la del color base */
                if (sp < 16) stack[sp++] = col;
                col = c; i += k + 1; continue;
            }
        }
        int cp = txt_next_cp(s.ptr, s.len, &i);
        v[n].cp = cp; v[n].col = col; v[n].adv = cp == '\n' ? 0 : txt_adv(fid, size, cp);
        if (n > 0 && cp != '\n' && v[n - 1].cp != '\n') v[n - 1].adv += txt_kern(fid, size, v[n - 1].cp, cp);
        n++;
    }
    *out = v; return n;
}

/* Reparte las letras en líneas de como mucho `width` píxeles (0 = sin límite): corta en
 * los espacios y, si una palabra no cabe sola, dentro de la palabra. */
typedef struct { int a, b; double w; } txt_line;
static int txt_lines(txt_ch* v, int n, double width, txt_line** out) {
    int cap = 8, m = 0; txt_line* L = (txt_line*)malloc(sizeof(txt_line) * (size_t)cap);
    int start = 0;
    while (start <= n) {
        int i = start, last_space = -1; double w = 0, w_at_space = 0;
        while (i < n && v[i].cp != '\n') {
            if (width > 0 && w + v[i].adv > width && i > start) {
                if (last_space > start) { i = last_space; w = w_at_space; }
                break;
            }
            if (v[i].cp == ' ') { last_space = i; w_at_space = w; }
            w += v[i].adv; i++;
        }
        if (m == cap) { cap *= 2; L = (txt_line*)realloc(L, sizeof(txt_line) * (size_t)cap); }
        L[m].a = start; L[m].b = i; L[m].w = w; m++;
        if (i >= n) break;
        start = (v[i].cp == '\n' || v[i].cp == ' ') ? i + 1 : i;    /* el salto o el espacio del corte no se dibujan */
    }
    *out = L; return m;
}

/* Dibuja (draw = 1) o sólo mide el texto. Devuelve el alto total en píxeles.
 * align: 0 izquierda, 1 centro, 2 derecha. Con width > 0 se alinea dentro de la caja
 * [x, x + width]; con width = 0, x es el borde izquierdo, el centro o el borde derecho.
 * visible: cuántas letras se ven (-1 = todas), para el efecto de máquina de escribir. */
static double txt_layout(lich_str s, double x, double y, int fid, double size, uint32_t color, int align, double width,
                         double outline, uint32_t outline_col, double shadow, uint32_t shadow_col, int64_t visible, int draw) {
    txt_ch* v; int n = txt_parse(s, color, fid, size, &v);
    txt_line* L; int m = txt_lines(v, n, width, &L);
    double lh = txt_line_h(fid, size);
    if (draw) {
        /* capas: sombra, contorno (8 direcciones) y la letra encima */
        double offs[10][2]; uint32_t kind[10]; int np = 0;
        if (shadow > 0) { offs[np][0] = shadow; offs[np][1] = shadow; kind[np++] = 1; }
        if (outline > 0) {
            static const int d8[8][2] = { {-1,-1}, {0,-1}, {1,-1}, {-1,0}, {1,0}, {-1,1}, {0,1}, {1,1} };
            for (int k = 0; k < 8; k++) { offs[np][0] = d8[k][0] * outline; offs[np][1] = d8[k][1] * outline; kind[np++] = 2; }
        }
        offs[np][0] = 0; offs[np][1] = 0; kind[np++] = 0;
        for (int p = 0; p < np; p++) {
            int64_t shown = 0;
            for (int li = 0; li < m; li++) {
                double lx = x;
                if (align == 1) lx = width > 0 ? x + (width - L[li].w) / 2 : x - L[li].w / 2;
                else if (align == 2) lx = width > 0 ? x + width - L[li].w : x - L[li].w;
                double pen = lx, ly = y + li * lh;
                for (int i = L[li].a; i < L[li].b; i++) {
                    if (visible >= 0 && shown >= visible) break;
                    uint32_t c = v[i].col;
                    if (kind[p] == 1) c = (shadow_col & 0xFFFFFF00u) | (uint32_t)((shadow_col & 255) * (c & 255) / 255);
                    else if (kind[p] == 2) c = (outline_col & 0xFFFFFF00u) | (uint32_t)((outline_col & 255) * (c & 255) / 255);
                    if (v[i].cp != '\n') txt_glyph(fid, size, v[i].cp, pen + offs[p][0], ly + offs[p][1], c);
                    pen += v[i].adv; shown++;
                }
            }
        }
    }
    double h = m * lh;
    free(v); free(L);
    return h;
}
double lich_cv_text_ex(lich_str s, double x, double y, int64_t fid, double size, uint32_t color, int64_t align, double width,
                       double outline, uint32_t outline_col, double shadow, uint32_t shadow_col, int64_t visible) {
    return txt_layout(s, x, y, (int)fid, size, color, (int)align, width, outline, outline_col, shadow, shadow_col, visible, 1);
}
/* Alto que ocuparía el texto (con el mismo ajuste de línea), sin dibujarlo. */
double lich_cv_text_ex_height(lich_str s, int64_t fid, double size, double width) {
    return txt_layout(s, 0, 0, (int)fid, size, 0xFFFFFFFFu, 0, width, 0, 0, 0, 0, -1, 0);
}
/* Ancho de la línea más larga (con el ajuste de línea dado). */
double lich_cv_text_ex_width(lich_str s, int64_t fid, double size, double width) {
    txt_ch* v; int n = txt_parse(s, 0xFFFFFFFFu, (int)fid, size, &v);
    txt_line* L; int m = txt_lines(v, n, width, &L);
    double w = 0; for (int i = 0; i < m; i++) if (L[i].w > w) w = L[i].w;
    free(v); free(L); return w;
}
