/* lich_g3d_common.h — mallas 3D para std/gfx (común a los backends OpenGL y raylib).
 * Registro de mallas en memoria (triángulos con normales), cargador de .obj y
 * generadores de figuras. Lo incluyen lich_canvas.c y lich_canvas_raylib.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float* v; float* n; int64_t tris, cap; unsigned list; int dirty; } g3_mesh;  /* v,n: 9 floats por triángulo */
static g3_mesh* g3_meshes[1024];
static int g3_count = 1;

static int64_t g3_new(void) {
    if (g3_count >= 1024) return 0;
    g3_mesh* m = (g3_mesh*)calloc(1, sizeof(g3_mesh));
    m->dirty = 1;
    g3_meshes[g3_count] = m;
    return g3_count++;
}
static g3_mesh* g3_get(int64_t id) { return (id > 0 && id < g3_count) ? g3_meshes[id] : NULL; }

static void g3_push(g3_mesh* m, const float* a, const float* b, const float* c, const float* na, const float* nb, const float* nc) {
    if (m->tris == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 64;
        m->v = (float*)realloc(m->v, (size_t)m->cap * 9 * sizeof(float));
        m->n = (float*)realloc(m->n, (size_t)m->cap * 9 * sizeof(float));
    }
    float* v = m->v + m->tris * 9; float* n = m->n + m->tris * 9;
    memcpy(v, a, 12); memcpy(v + 3, b, 12); memcpy(v + 6, c, 12);
    if (na) { memcpy(n, na, 12); memcpy(n + 3, nb, 12); memcpy(n + 6, nc, 12); }
    else {
        float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
        float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l = sqrtf(nx * nx + ny * ny + nz * nz);
        if (l > 0) { nx /= l; ny /= l; nz /= l; }
        for (int k = 0; k < 3; k++) { n[k * 3] = nx; n[k * 3 + 1] = ny; n[k * 3 + 2] = nz; }
    }
    m->tris++; m->dirty = 1;
}

int64_t lich_g3_mesh_new(void) { return g3_new(); }
void lich_g3_mesh_tri(int64_t id, double x1, double y1, double z1, double x2, double y2, double z2, double x3, double y3, double z3) {
    g3_mesh* m = g3_get(id); if (!m) return;
    float a[3] = { (float)x1, (float)y1, (float)z1 }, b[3] = { (float)x2, (float)y2, (float)z2 }, c[3] = { (float)x3, (float)y3, (float)z3 };
    g3_push(m, a, b, c, NULL, NULL, NULL);
}
int64_t lich_g3_mesh_tris(int64_t id) { g3_mesh* m = g3_get(id); return m ? m->tris : 0; }

/* ---- cargador de .obj (v, vn, f con polígonos de N lados; ignora texturas y materiales) */
int64_t lich_g3_load_obj(lich_str path) {
    FILE* f = fopen(lich_str_cstr(path), "rb");
    if (!f) return 0;
    int64_t id = g3_new(); g3_mesh* m = g3_get(id);
    float* pos = NULL; int64_t np = 0, cp = 0; float* nor = NULL; int64_t nn = 0, cn = 0;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'v' && line[1] == ' ') {
            if (np == cp) { cp = cp ? cp * 2 : 256; pos = (float*)realloc(pos, (size_t)cp * 12); }
            sscanf(line + 2, "%f %f %f", &pos[np * 3], &pos[np * 3 + 1], &pos[np * 3 + 2]); np++;
        } else if (line[0] == 'v' && line[1] == 'n') {
            if (nn == cn) { cn = cn ? cn * 2 : 256; nor = (float*)realloc(nor, (size_t)cn * 12); }
            sscanf(line + 3, "%f %f %f", &nor[nn * 3], &nor[nn * 3 + 1], &nor[nn * 3 + 2]); nn++;
        } else if (line[0] == 'f' && line[1] == ' ') {
            int64_t vi[64], ni[64]; int k = 0; char* p = line + 2;
            while (*p && k < 64) {
                while (*p == ' ' || *p == '\t') p++;
                if (!*p || *p == '\n' || *p == '\r') break;
                long a = strtol(p, &p, 10), t = 0, nrm = 0;
                if (*p == '/') { p++; if (*p != '/') t = strtol(p, &p, 10); if (*p == '/') { p++; nrm = strtol(p, &p, 10); } }
                (void)t;
                vi[k] = a < 0 ? np + a : a - 1; ni[k] = nrm < 0 ? nn + nrm : nrm - 1; k++;
                while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
            }
            for (int i = 1; i + 1 < k; i++) {
                int64_t a = vi[0], b = vi[i], c = vi[i + 1];
                if (a < 0 || b < 0 || c < 0 || a >= np || b >= np || c >= np) continue;
                int hasn = ni[0] >= 0 && ni[i] >= 0 && ni[i + 1] >= 0 && ni[0] < nn && ni[i] < nn && ni[i + 1] < nn;
                g3_push(m, pos + a * 3, pos + b * 3, pos + c * 3,
                        hasn ? nor + ni[0] * 3 : NULL, hasn ? nor + ni[i] * 3 : NULL, hasn ? nor + ni[i + 1] * 3 : NULL);
            }
        }
    }
    fclose(f); free(pos); free(nor);
    return id;
}

/* ---- figuras: 1 plano · 2 caja · 3 esfera · 4 cilindro · 5 cono · 6 toro */
static void g3_quad(g3_mesh* m, float* a, float* b, float* c, float* d) { g3_push(m, a, b, c, NULL, NULL, NULL); g3_push(m, a, c, d, NULL, NULL, NULL); }
int64_t lich_g3_shape(int64_t kind, double p1, double p2, double p3, int64_t segs) {
    int64_t id = g3_new(); g3_mesh* m = g3_get(id); if (!m) return 0;
    const double PI = 3.141592653589793;
    if (segs < 3) segs = 24;
    if (kind == 1) {                                   /* plano XZ de p1 x p2 */
        float w = (float)p1 / 2, d = (float)p2 / 2;
        float a[3] = { -w, 0, -d }, b[3] = { -w, 0, d }, c[3] = { w, 0, d }, e[3] = { w, 0, -d };
        g3_quad(m, a, b, c, e);
    } else if (kind == 2) {                            /* caja p1 x p2 x p3 */
        float x = (float)p1 / 2, y = (float)p2 / 2, z = (float)p3 / 2;
        float v[8][3] = { {-x,-y,-z},{x,-y,-z},{x,y,-z},{-x,y,-z},{-x,-y,z},{x,-y,z},{x,y,z},{-x,y,z} };
        int f[6][4] = { {4,5,6,7},{1,0,3,2},{0,4,7,3},{5,1,2,6},{3,7,6,2},{0,1,5,4} };
        for (int i = 0; i < 6; i++) g3_quad(m, v[f[i][0]], v[f[i][1]], v[f[i][2]], v[f[i][3]]);
    } else if (kind == 3) {                            /* esfera de radio p1 (normales suaves) */
        int st = (int)(segs / 2 < 4 ? 4 : segs / 2), sl = (int)segs; float r = (float)p1;
        for (int i = 0; i < st; i++) for (int j = 0; j < sl; j++) {
            double a0 = PI * ((double)i / st - 0.5), a1 = PI * ((double)(i + 1) / st - 0.5), b0 = 2 * PI * j / sl, b1 = 2 * PI * (j + 1) / sl;
            float n00[3] = { (float)(cos(a0) * cos(b0)), (float)sin(a0), (float)(cos(a0) * sin(b0)) }, n01[3] = { (float)(cos(a0) * cos(b1)), (float)sin(a0), (float)(cos(a0) * sin(b1)) };
            float n10[3] = { (float)(cos(a1) * cos(b0)), (float)sin(a1), (float)(cos(a1) * sin(b0)) }, n11[3] = { (float)(cos(a1) * cos(b1)), (float)sin(a1), (float)(cos(a1) * sin(b1)) };
            float p00[3], p01[3], p10[3], p11[3];
            for (int k = 0; k < 3; k++) { p00[k] = n00[k] * r; p01[k] = n01[k] * r; p10[k] = n10[k] * r; p11[k] = n11[k] * r; }
            g3_push(m, p00, p11, p01, n00, n11, n01); g3_push(m, p00, p10, p11, n00, n10, n11);
        }
    } else if (kind == 4 || kind == 5) {               /* cilindro / cono: radio p1, altura p2 */
        float r = (float)p1, h = (float)p2 / 2, rt = kind == 4 ? r : 0;
        for (int j = 0; j < segs; j++) {
            double b0 = 2 * PI * j / segs, b1 = 2 * PI * (j + 1) / segs;
            float a0[3] = { (float)cos(b0) * r, -h, (float)sin(b0) * r }, a1[3] = { (float)cos(b1) * r, -h, (float)sin(b1) * r };
            float t0[3] = { (float)cos(b0) * rt, h, (float)sin(b0) * rt }, t1[3] = { (float)cos(b1) * rt, h, (float)sin(b1) * rt };
            g3_push(m, a0, t1, a1, NULL, NULL, NULL);
            if (kind == 4) g3_push(m, a0, t0, t1, NULL, NULL, NULL);
            float cb[3] = { 0, -h, 0 }, ct[3] = { 0, h, 0 };
            g3_push(m, cb, a0, a1, NULL, NULL, NULL);
            if (kind == 4) g3_push(m, ct, t1, t0, NULL, NULL, NULL);
        }
    } else if (kind == 6) {                            /* toro: radio mayor p1, menor p2 */
        int rs = (int)segs, ts = (int)(segs / 2 < 6 ? 6 : segs / 2); float R = (float)p1, rr = (float)p2;
        for (int i = 0; i < rs; i++) for (int j = 0; j < ts; j++) {
            float P[4][3], Nn[4][3];
            for (int q = 0; q < 4; q++) {
                int ii = i + (q == 1 || q == 2), jj = j + (q >= 2);
                double u = 2 * PI * ii / rs, v = 2 * PI * jj / ts;
                Nn[q][0] = (float)(cos(v) * cos(u)); Nn[q][1] = (float)sin(v); Nn[q][2] = (float)(cos(v) * sin(u));
                P[q][0] = (float)((R + rr * cos(v)) * cos(u)); P[q][1] = (float)(rr * sin(v)); P[q][2] = (float)((R + rr * cos(v)) * sin(u));
            }
            g3_push(m, P[0], P[2], P[1], Nn[0], Nn[2], Nn[1]); g3_push(m, P[0], P[3], P[2], Nn[0], Nn[3], Nn[2]);
        }
    }
    return id;
}
