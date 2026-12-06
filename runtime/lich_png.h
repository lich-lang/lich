/* ==========================================================================
 *  lich_png.h — decodificador PNG + inflate (zlib) mínimo, sin dependencias.
 *  Admite PNG de 8/16 bits: gris, gris+alfa, RGB, RGBA y paleta (no entrelazados).
 *  Uso: uint32_t* px = lich_png_decode(datos, n, &w, &h);  (0xRRGGBBAA, free())
 * ========================================================================== */
#ifndef LICH_PNG_H
#define LICH_PNG_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t* p; size_t n, pos; uint32_t bitbuf; int bitcnt; } png_bits;
typedef struct { uint16_t counts[16], symbols[320]; } png_huff;

static int pb_bit(png_bits* b, int need) {
    while (b->bitcnt < need) { if (b->pos >= b->n) return -1; b->bitbuf |= (uint32_t)b->p[b->pos++] << b->bitcnt; b->bitcnt += 8; }
    int v = (int)(b->bitbuf & ((1u << need) - 1)); b->bitbuf >>= need; b->bitcnt -= need; return v;
}
static void ph_build(png_huff* h, const uint8_t* lens, int n) {
    uint16_t offs[16]; memset(h->counts, 0, sizeof h->counts);
    for (int i = 0; i < n; i++) h->counts[lens[i]]++;
    h->counts[0] = 0; offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->counts[i];
    for (int i = 0; i < n; i++) if (lens[i]) h->symbols[offs[lens[i]]++] = (uint16_t)i;
}
static int ph_decode(png_bits* b, const png_huff* h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        int bit = pb_bit(b, 1); if (bit < 0) return -1;
        code |= bit; int count = h->counts[len];
        if (code - count < first) return h->symbols[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    return -1;
}
static const uint16_t LBASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const uint8_t LEXT[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const uint16_t DBASE[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const uint8_t DEXT[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

/* zlib -> datos; devuelve bytes escritos o -1 */
static long png_inflate(const uint8_t* src, size_t n, uint8_t** out_p) {
    if (n < 2) return -1;
    png_bits b = { src + 2, n - 2, 0, 0, 0 };
    size_t cap = n * 4 + 1024, len = 0; uint8_t* out = (uint8_t*)malloc(cap);
    int final;
    do {
        final = pb_bit(&b, 1); int type = pb_bit(&b, 2);
        if (final < 0 || type < 0) goto fail;
        if (type == 0) {
            b.bitbuf = 0; b.bitcnt = 0;
            if (b.pos + 4 > b.n) goto fail;
            unsigned ln = b.p[b.pos] | b.p[b.pos + 1] << 8; b.pos += 4;
            if (b.pos + ln > b.n) goto fail;
            while (len + ln > cap) { cap *= 2; out = (uint8_t*)realloc(out, cap); }
            memcpy(out + len, b.p + b.pos, ln); len += ln; b.pos += ln;
            continue;
        }
        png_huff lit, dist; uint8_t lens[320];
        if (type == 1) {
            int i = 0; for (; i < 144; i++) lens[i] = 8; for (; i < 256; i++) lens[i] = 9; for (; i < 280; i++) lens[i] = 7; for (; i < 288; i++) lens[i] = 8;
            ph_build(&lit, lens, 288); for (i = 0; i < 30; i++) lens[i] = 5; ph_build(&dist, lens, 30);
        } else if (type == 2) {
            int hlit = pb_bit(&b, 5) + 257, hdist = pb_bit(&b, 5) + 1, hclen = pb_bit(&b, 4) + 4;
            static const uint8_t ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            uint8_t cl[19] = {0}; for (int i = 0; i < hclen; i++) cl[ord[i]] = (uint8_t)pb_bit(&b, 3);
            png_huff clh; ph_build(&clh, cl, 19);
            int i = 0;
            while (i < hlit + hdist) {
                int sym = ph_decode(&b, &clh); if (sym < 0) goto fail;
                if (sym < 16) lens[i++] = (uint8_t)sym;
                else { int rep = 0; uint8_t val = 0;
                    if (sym == 16) { if (!i) goto fail; val = lens[i - 1]; rep = 3 + pb_bit(&b, 2); }
                    else if (sym == 17) rep = 3 + pb_bit(&b, 3); else rep = 11 + pb_bit(&b, 7);
                    while (rep-- && i < hlit + hdist) lens[i++] = val; }
            }
            ph_build(&lit, lens, hlit); ph_build(&dist, lens + hlit, hdist);
        } else goto fail;
        for (;;) {
            int sym = ph_decode(&b, &lit); if (sym < 0) goto fail;
            if (sym < 256) { if (len + 1 > cap) { cap *= 2; out = (uint8_t*)realloc(out, cap); } out[len++] = (uint8_t)sym; }
            else if (sym == 256) break;
            else {
                sym -= 257; if (sym >= 29) goto fail;
                int l = LBASE[sym] + pb_bit(&b, LEXT[sym]); int ds = ph_decode(&b, &dist); if (ds < 0 || ds >= 30) goto fail;
                size_t d = DBASE[ds] + pb_bit(&b, DEXT[ds]); if (d > len) goto fail;
                while (len + l > cap) { cap *= 2; out = (uint8_t*)realloc(out, cap); }
                for (int k = 0; k < l; k++) { out[len] = out[len - d]; len++; }
            }
        }
    } while (!final);
    *out_p = out; return (long)len;
fail:
    free(out); return -1;
}

static uint32_t png_be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int png_paeth(int a, int b, int c) { int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c); return pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }

static uint32_t* lich_png_decode(const uint8_t* d, size_t n, int* ow, int* oh) {
    static const uint8_t sig[8] = {137,80,78,71,13,10,26,10};
    if (n < 8 || memcmp(d, sig, 8)) return NULL;
    size_t pos = 8; int w = 0, h = 0, depth = 0, ctype = 0, inter = 0;
    uint8_t pal[256 * 4]; int npal = 0; memset(pal, 255, sizeof pal);
    uint8_t* idat = NULL; size_t ilen = 0;
    while (pos + 8 <= n) {
        uint32_t len = png_be32(d + pos); const uint8_t* type = d + pos + 4; const uint8_t* data = d + pos + 8;
        if (pos + 12 + len > n) break;
        if (!memcmp(type, "IHDR", 4)) { w = (int)png_be32(data); h = (int)png_be32(data + 4); depth = data[8]; ctype = data[9]; inter = data[12]; }
        else if (!memcmp(type, "PLTE", 4)) { npal = (int)len / 3; for (int i = 0; i < npal; i++) { pal[i*4] = data[i*3]; pal[i*4+1] = data[i*3+1]; pal[i*4+2] = data[i*3+2]; } }
        else if (!memcmp(type, "tRNS", 4) && ctype == 3) { for (uint32_t i = 0; i < len && i < 256; i++) pal[i*4+3] = data[i]; }
        else if (!memcmp(type, "IDAT", 4)) { idat = (uint8_t*)realloc(idat, ilen + len); memcpy(idat + ilen, data, len); ilen += len; }
        else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + len;
    }
    if (!idat || w <= 0 || h <= 0 || inter || (depth != 8 && depth != 16 && !(ctype == 3 && depth < 8))) { free(idat); return NULL; }
    uint8_t* raw = NULL; long rl = png_inflate(idat, ilen, &raw); free(idat);
    if (rl < 0) return NULL;
    int ch = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : 4;
    int bpp_bits = ch * depth, bpp = (bpp_bits + 7) / 8; size_t stride = ((size_t)w * bpp_bits + 7) / 8;
    if ((size_t)rl < (stride + 1) * h) { free(raw); return NULL; }
    uint8_t* prev = (uint8_t*)calloc(stride, 1); uint8_t* cur;
    uint32_t* px = (uint32_t*)malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        uint8_t ft = raw[y * (stride + 1)]; cur = raw + y * (stride + 1) + 1;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= (size_t)bpp ? cur[x - bpp] : 0, b = prev[x], c = x >= (size_t)bpp ? prev[x - bpp] : 0;
            switch (ft) { case 1: cur[x] += a; break; case 2: cur[x] += b; break; case 3: cur[x] += (a + b) / 2; break; case 4: cur[x] += png_paeth(a, b, c); break; }
        }
        for (int x = 0; x < w; x++) {
            uint8_t r, g, bb, al = 255; int step = depth == 16 ? 2 : 1;
            if (ctype == 3) {
                int idx; if (depth == 8) idx = cur[x]; else { int per = 8 / depth, sh = (per - 1 - x % per) * depth; idx = (cur[x / per] >> sh) & ((1 << depth) - 1); }
                r = pal[idx*4]; g = pal[idx*4+1]; bb = pal[idx*4+2]; al = pal[idx*4+3];
            } else {
                const uint8_t* s = cur + (size_t)x * ch * step;
                if (ch == 1 || ch == 2) { r = g = bb = s[0]; if (ch == 2) al = s[step]; }
                else { r = s[0]; g = s[step]; bb = s[2 * step]; if (ch == 4) al = s[3 * step]; }
            }
            px[(size_t)y * w + x] = (uint32_t)r << 24 | (uint32_t)g << 16 | (uint32_t)bb << 8 | al;
        }
        memcpy(prev, cur, stride);
    }
    free(prev); free(raw); *ow = w; *oh = h; return px;
}
#endif
