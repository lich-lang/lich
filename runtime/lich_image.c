/* Módulo `image` de Lich: cargar, crear, recortar, escalar, mezclar y guardar
 * imágenes PNG e iconos ICO, sin bibliotecas externas.
 *
 * Píxeles en formato 0xRRGGBBAA (el mismo del decodificador de lich_png.h).
 * El codificador PNG usa deflate con Huffman fijo y búsqueda LZ77 por hash:
 * los archivos salen razonablemente pequeños y la escritura es rápida.
 */
#include "lich_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "lich_png.h"

typedef struct { int w, h; uint32_t* px; } lich_img;

static lich_img* img_alloc(int w, int h) {
    if (w <= 0 || h <= 0 || (int64_t)w * h > 400000000) return NULL;
    lich_img* m = (lich_img*)malloc(sizeof(lich_img));
    m->w = w; m->h = h;
    m->px = (uint32_t*)calloc((size_t)w * h, 4);
    return m;
}

void* lich_img_new(int64_t w, int64_t h, int64_t color) {
    lich_img* m = img_alloc((int)w, (int)h);
    if (!m) return NULL;
    for (int64_t i = 0; i < w * h; i++) m->px[i] = (uint32_t)color;
    return m;
}

void* lich_img_load(lich_str path) {
    FILE* f = fopen(lich_str_cstr(path), "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* d = (uint8_t*)malloc((size_t)n);
    size_t r = fread(d, 1, (size_t)n, f); fclose(f);
    int w = 0, h = 0;
    uint32_t* px = lich_png_decode(d, r, &w, &h);
    free(d);
    if (!px) return NULL;
    lich_img* m = (lich_img*)malloc(sizeof(lich_img));
    m->w = w; m->h = h; m->px = px;
    return m;
}

void lich_img_free(void* p) { lich_img* m = (lich_img*)p; if (m) { free(m->px); free(m); } }
int64_t lich_img_w(void* p) { return p ? ((lich_img*)p)->w : 0; }
int64_t lich_img_h(void* p) { return p ? ((lich_img*)p)->h : 0; }

int64_t lich_img_get(void* p, int64_t x, int64_t y) {
    lich_img* m = (lich_img*)p;
    if (!m || x < 0 || y < 0 || x >= m->w || y >= m->h) return 0;
    return m->px[y * m->w + x];
}

void lich_img_set(void* p, int64_t x, int64_t y, int64_t c) {
    lich_img* m = (lich_img*)p;
    if (!m || x < 0 || y < 0 || x >= m->w || y >= m->h) return;
    m->px[y * m->w + x] = (uint32_t)c;
}

void* lich_img_crop(void* p, int64_t x0, int64_t y0, int64_t w, int64_t h) {
    lich_img* s = (lich_img*)p;
    lich_img* m = s ? img_alloc((int)w, (int)h) : NULL;
    if (!m) return NULL;
    for (int64_t y = 0; y < h; y++)
        for (int64_t x = 0; x < w; x++) {
            int64_t sx = x0 + x, sy = y0 + y;
            m->px[y * w + x] = (sx >= 0 && sy >= 0 && sx < s->w && sy < s->h) ? s->px[sy * s->w + sx] : 0;
        }
    return m;
}

/* Escalado de calidad: promedio por área al reducir (sin dientes de sierra) y
 * bilineal al ampliar. Trabaja con alfa premultiplicado para no ensuciar bordes. */
void* lich_img_resize(void* p, int64_t nw, int64_t nh) {
    lich_img* s = (lich_img*)p;
    lich_img* m = s ? img_alloc((int)nw, (int)nh) : NULL;
    if (!m) return NULL;
    double sx = (double)s->w / nw, sy = (double)s->h / nh;
    for (int64_t y = 0; y < nh; y++)
        for (int64_t x = 0; x < nw; x++) {
            double acc[4] = { 0, 0, 0, 0 }, wsum = 0;
            if (sx > 1.0 || sy > 1.0) {
                double fx0 = x * sx, fx1 = (x + 1) * sx, fy0 = y * sy, fy1 = (y + 1) * sy;
                for (int yy = (int)fy0; yy < (int)ceil(fy1) && yy < s->h; yy++) {
                    double wy = fmin(fy1, yy + 1) - fmax(fy0, yy);
                    for (int xx = (int)fx0; xx < (int)ceil(fx1) && xx < s->w; xx++) {
                        double wgt = wy * (fmin(fx1, xx + 1) - fmax(fx0, xx));
                        uint32_t c = s->px[yy * s->w + xx];
                        double a = (c & 255) / 255.0;
                        acc[0] += ((c >> 24) & 255) * a * wgt; acc[1] += ((c >> 16) & 255) * a * wgt;
                        acc[2] += ((c >> 8) & 255) * a * wgt; acc[3] += a * wgt; wsum += wgt;
                    }
                }
            } else {
                double fx = (x + 0.5) * sx - 0.5, fy = (y + 0.5) * sy - 0.5;
                int x0 = (int)floor(fx), y0 = (int)floor(fy);
                double tx = fx - x0, ty = fy - y0;
                for (int k = 0; k < 4; k++) {
                    int xx = x0 + (k & 1), yy = y0 + (k >> 1);
                    if (xx < 0) xx = 0; if (yy < 0) yy = 0; if (xx >= s->w) xx = s->w - 1; if (yy >= s->h) yy = s->h - 1;
                    double wgt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
                    uint32_t c = s->px[yy * s->w + xx];
                    double a = (c & 255) / 255.0;
                    acc[0] += ((c >> 24) & 255) * a * wgt; acc[1] += ((c >> 16) & 255) * a * wgt;
                    acc[2] += ((c >> 8) & 255) * a * wgt; acc[3] += a * wgt; wsum += wgt;
                }
            }
            uint32_t out = 0;
            if (wsum > 0 && acc[3] > 1e-9) {
                double a = acc[3] / wsum;
                int r = (int)lround(acc[0] / acc[3]), g = (int)lround(acc[1] / acc[3]), b = (int)lround(acc[2] / acc[3]);
                int ai = (int)lround(a * 255);
                out = (uint32_t)(r > 255 ? 255 : r) << 24 | (uint32_t)(g > 255 ? 255 : g) << 16 | (uint32_t)(b > 255 ? 255 : b) << 8 | (uint32_t)(ai > 255 ? 255 : ai);
            }
            m->px[y * nw + x] = out;
        }
    return m;
}

/* Pega src sobre dst en (x, y) mezclando con su transparencia ("source over"). */
void lich_img_draw(void* dp, void* sp, int64_t ox, int64_t oy) {
    lich_img *d = (lich_img*)dp, *s = (lich_img*)sp;
    if (!d || !s) return;
    for (int y = 0; y < s->h; y++) {
        int64_t dy = oy + y; if (dy < 0 || dy >= d->h) continue;
        for (int x = 0; x < s->w; x++) {
            int64_t dx = ox + x; if (dx < 0 || dx >= d->w) continue;
            uint32_t c = s->px[y * s->w + x], b = d->px[dy * d->w + dx];
            double sa = (c & 255) / 255.0, ba = (b & 255) / 255.0, oa = sa + ba * (1 - sa);
            if (oa <= 0) { d->px[dy * d->w + dx] = 0; continue; }
            uint32_t out = 0;
            for (int sh = 24; sh >= 8; sh -= 8) {
                double v = (((c >> sh) & 255) * sa + ((b >> sh) & 255) * ba * (1 - sa)) / oa;
                out |= (uint32_t)lround(v) << sh;
            }
            d->px[dy * d->w + dx] = out | (uint32_t)lround(oa * 255);
        }
    }
}

/* Esquinas redondeadas con borde suavizado (iconos de aplicación). */
void lich_img_round_corners(void* p, double radius) {
    lich_img* m = (lich_img*)p;
    if (!m || radius <= 0) return;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++) {
            double cx = x + 0.5, cy = y + 0.5, dx = 0, dy = 0;
            if (cx < radius) dx = radius - cx; else if (cx > m->w - radius) dx = cx - (m->w - radius);
            if (cy < radius) dy = radius - cy; else if (cy > m->h - radius) dy = cy - (m->h - radius);
            if (dx <= 0 || dy <= 0) continue;
            double cover = radius + 0.5 - sqrt(dx * dx + dy * dy);
            if (cover >= 1) continue;
            uint32_t c = m->px[y * m->w + x];
            double a = (c & 255) * (cover < 0 ? 0 : cover);
            m->px[y * m->w + x] = (c & 0xFFFFFF00u) | (uint32_t)lround(a);
        }
}

/* ---------------------------------------------------------------- codificador PNG */
typedef struct { uint8_t* d; size_t n, cap; uint32_t bitbuf; int bitcnt; } obuf;
static void ob_byte(obuf* o, uint8_t b) {
    if (o->n == o->cap) { o->cap = o->cap ? o->cap * 2 : 65536; o->d = (uint8_t*)realloc(o->d, o->cap); }
    o->d[o->n++] = b;
}
static void ob_bits(obuf* o, uint32_t v, int n) {   /* LSB primero, como pide deflate */
    o->bitbuf |= v << o->bitcnt; o->bitcnt += n;
    while (o->bitcnt >= 8) { ob_byte(o, (uint8_t)o->bitbuf); o->bitbuf >>= 8; o->bitcnt -= 8; }
}
static void ob_flush(obuf* o) { if (o->bitcnt > 0) ob_byte(o, (uint8_t)o->bitbuf); o->bitbuf = 0; o->bitcnt = 0; }
static uint32_t rev_bits(uint32_t v, int n) { uint32_t r = 0; for (int i = 0; i < n; i++) { r = (r << 1) | (v & 1); v >>= 1; } return r; }
static void fixed_lit(obuf* o, int lit) {
    if (lit < 144) ob_bits(o, rev_bits(0x30 + lit, 8), 8);
    else if (lit < 256) ob_bits(o, rev_bits(0x190 + lit - 144, 9), 9);
    else if (lit < 280) ob_bits(o, rev_bits(lit - 256, 7), 7);
    else ob_bits(o, rev_bits(0xC0 + lit - 280, 8), 8);
}
/* LBASE, LEXT, DBASE y DEXT vienen de lich_png.h (las mismas tablas de deflate) */

static void deflate_fixed(obuf* o, const uint8_t* in, size_t n) {
    enum { HBITS = 15, WIN = 32768, MAXCHAIN = 32 };
    int32_t* head = (int32_t*)malloc(sizeof(int32_t) << HBITS);
    int32_t* prev = (int32_t*)malloc(sizeof(int32_t) * WIN);
    for (int i = 0; i < (1 << HBITS); i++) head[i] = -1;
    ob_bits(o, 1, 1); ob_bits(o, 1, 2);                 /* último bloque, Huffman fijo */
    size_t i = 0;
    while (i < n) {
        int best = 0, bdist = 0;
        if (i + 3 <= n) {
            uint32_t h = ((in[i] << 10) ^ (in[i + 1] << 5) ^ in[i + 2]) & ((1 << HBITS) - 1);
            int32_t cand = head[h]; int chain = 0;
            while (cand >= 0 && i - (size_t)cand <= WIN - 1 && chain++ < MAXCHAIN) {
                int l = 0;
                while (l < 258 && i + l < n && in[cand + l] == in[i + l]) l++;
                if (l > best) { best = l; bdist = (int)(i - cand); if (l == 258) break; }
                cand = prev[cand & (WIN - 1)];
            }
            prev[i & (WIN - 1)] = head[h]; head[h] = (int32_t)i;
        }
        if (best >= 3) {
            int li = 0; while (li < 28 && LBASE[li + 1] <= best) li++;
            fixed_lit(o, 257 + li); if (LEXT[li]) ob_bits(o, best - LBASE[li], LEXT[li]);
            int di = 0; while (di < 29 && DBASE[di + 1] <= bdist) di++;
            ob_bits(o, rev_bits(di, 5), 5); if (DEXT[di]) ob_bits(o, bdist - DBASE[di], DEXT[di]);
            for (int k = 1; k < best && i + k + 3 <= n; k++) {   /* indexar las posiciones copiadas */
                size_t j = i + k;
                uint32_t h = ((in[j] << 10) ^ (in[j + 1] << 5) ^ in[j + 2]) & ((1 << HBITS) - 1);
                prev[j & (WIN - 1)] = head[h]; head[h] = (int32_t)j;
            }
            i += best;
        } else { fixed_lit(o, in[i]); i++; }
    }
    fixed_lit(o, 256);
    ob_flush(o);
    free(head); free(prev);
}

static uint32_t crc_table[256];
static void crc_init(void) {
    if (crc_table[1]) return;
    for (uint32_t n = 0; n < 256; n++) { uint32_t c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_table[n] = c; }
}
static uint32_t crc32_of(const uint8_t* d, size_t n, uint32_t c) { c = ~c; for (size_t i = 0; i < n; i++) c = crc_table[(c ^ d[i]) & 255] ^ (c >> 8); return ~c; }
static void be32(obuf* o, uint32_t v) { ob_byte(o, v >> 24); ob_byte(o, (v >> 16) & 255); ob_byte(o, (v >> 8) & 255); ob_byte(o, v & 255); }
static void chunk(obuf* o, const char* type, const uint8_t* d, size_t n) {
    be32(o, (uint32_t)n);
    size_t start = o->n;
    for (int i = 0; i < 4; i++) ob_byte(o, (uint8_t)type[i]);
    for (size_t i = 0; i < n; i++) ob_byte(o, d[i]);
    be32(o, crc32_of(o->d + start, o->n - start, 0));
}

static obuf png_encode(lich_img* m) {
    crc_init();
    size_t stride = (size_t)m->w * 4 + 1;
    uint8_t* raw = (uint8_t*)malloc(stride * m->h);
    for (int y = 0; y < m->h; y++) {          /* filtro "Sub": comprime mucho mejor que sin filtro */
        uint8_t* row = raw + y * stride; row[0] = 1;
        for (int x = 0; x < m->w; x++) {
            uint32_t c = m->px[y * m->w + x], l = x ? m->px[y * m->w + x - 1] : 0;
            for (int k = 0; k < 4; k++) row[1 + x * 4 + k] = (uint8_t)((c >> (24 - 8 * k)) - (x ? (l >> (24 - 8 * k)) : 0));
        }
    }
    obuf z = { 0 };
    ob_byte(&z, 0x78); ob_byte(&z, 0x01);
    deflate_fixed(&z, raw, stride * m->h);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < stride * m->h; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be32(&z, (b << 16) | a);
    free(raw);
    obuf o = { 0 };
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    for (int i = 0; i < 8; i++) ob_byte(&o, sig[i]);
    uint8_t ihdr[13] = { 0 };
    ihdr[0] = m->w >> 24; ihdr[1] = (m->w >> 16) & 255; ihdr[2] = (m->w >> 8) & 255; ihdr[3] = m->w & 255;
    ihdr[4] = m->h >> 24; ihdr[5] = (m->h >> 16) & 255; ihdr[6] = (m->h >> 8) & 255; ihdr[7] = m->h & 255;
    ihdr[8] = 8; ihdr[9] = 6;                 /* 8 bits, RGBA */
    chunk(&o, "IHDR", ihdr, 13);
    chunk(&o, "IDAT", z.d, z.n);
    chunk(&o, "IEND", NULL, 0);
    free(z.d);
    return o;
}

bool lich_img_save_png(void* p, lich_str path) {
    lich_img* m = (lich_img*)p;
    if (!m) return false;
    obuf o = png_encode(m);
    FILE* f = fopen(lich_str_cstr(path), "wb");
    bool ok = f && fwrite(o.d, 1, o.n, f) == o.n;
    if (f) fclose(f);
    free(o.d);
    return ok;
}

/* Icono de Windows con varios tamaños (cada uno guardado como PNG, válido desde Vista). */
bool lich_img_save_ico(void* p, lich_str path) {
    lich_img* m = (lich_img*)p;
    if (!m) return false;
    static const int sizes[] = { 16, 20, 24, 32, 40, 48, 64, 128, 256 };
    enum { N = sizeof sizes / sizeof sizes[0] };
    obuf parts[N];
    for (int i = 0; i < N; i++) {
        lich_img* r = (lich_img*)lich_img_resize(m, sizes[i], sizes[i]);
        parts[i] = png_encode(r);
        lich_img_free(r);
    }
    FILE* f = fopen(lich_str_cstr(path), "wb");
    if (!f) { for (int i = 0; i < N; i++) free(parts[i].d); return false; }
    uint8_t hdr[6] = { 0, 0, 1, 0, N, 0 };
    fwrite(hdr, 1, 6, f);
    uint32_t off = 6 + 16 * N;
    for (int i = 0; i < N; i++) {
        uint8_t e[16] = { 0 };
        e[0] = sizes[i] >= 256 ? 0 : (uint8_t)sizes[i]; e[1] = e[0];
        e[4] = 1; e[6] = 32;
        uint32_t n = (uint32_t)parts[i].n;
        memcpy(e + 8, &n, 4); memcpy(e + 12, &off, 4);   /* little-endian en Windows y ARM */
        fwrite(e, 1, 16, f);
        off += n;
    }
    for (int i = 0; i < N; i++) { fwrite(parts[i].d, 1, parts[i].n, f); free(parts[i].d); }
    fclose(f);
    return true;
}
