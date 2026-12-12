/* ==========================================================================
 *  lich_shapes.h — formas 2D compartidas por los dos backends de `game`
 *  (lich_canvas.c en Windows y lich_canvas_raylib.c en el resto).
 *  Cada backend define antes de incluirlo:
 *    shape_tri(x1,y1, x2,y2, x3,y3, c1,c2,c3)  un triángulo con un color por vértice
 *    shape_cull(x0,y0, x1,y1)                  1 si ese rectángulo no se ve
 *    tex_size(id, &w, &h)                      tamaño de una imagen
 *  y las funciones lich_cv_line, lich_cv_circle y lich_cv_image_part.
 * ========================================================================== */
static int shape_segs(double r) { int n = (int)(r * 0.9) + 12; return n > 96 ? 96 : n; }
/* Polígono cualquiera (también cóncavo) por "recorte de orejas": se van quitando
 * vértices cuyo triángulo con sus vecinos está dentro y no contiene otros vértices. */
static double area2(const double* p, int n) { double a = 0; for (int i = 0, j = n - 1; i < n; j = i++) a += (p[j * 2] - p[i * 2]) * (p[j * 2 + 1] + p[i * 2 + 1]); return a; }
static int in_tri(double px, double py, double ax, double ay, double bx, double by, double cx, double cy) {
    double d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by), d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy), d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
    int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}
void lich_cv_polygon(lich_list pts, uint32_t c) {
    int n = (int)(pts.len / 2); if (n < 3) return;
    const double* p = (const double*)pts.data; uint32_t k = c;
    int* idx = (int*)malloc(sizeof(int) * n);
    int ccw = area2(p, n) < 0;                      /* sentido de los vértices */
    for (int i = 0; i < n; i++) idx[i] = ccw ? i : n - 1 - i;
    int m = n, guard = 0;
    while (m > 3 && guard < n * n) {
        int found = 0;
        for (int i = 0; i < m; i++) {
            int a = idx[(i + m - 1) % m], b = idx[i], cc = idx[(i + 1) % m];
            double ax = p[a * 2], ay = p[a * 2 + 1], bx = p[b * 2], by = p[b * 2 + 1], cx = p[cc * 2], cy = p[cc * 2 + 1];
            double cr = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
            if (cr >= 0) continue;                     /* vértice cóncavo: no es oreja */
            int vacio = 1;
            for (int j = 0; j < m && vacio; j++) {
                int q = idx[j]; if (q == a || q == b || q == cc) continue;
                if (in_tri(p[q * 2], p[q * 2 + 1], ax, ay, bx, by, cx, cy)) vacio = 0;
            }
            if (!vacio) continue;
            shape_tri(ax, ay, bx, by, cx, cy, k, k, k);
            for (int j = i; j < m - 1; j++) idx[j] = idx[j + 1];
            m--; found = 1; break;
        }
        if (!found) break;                              /* polígono raro (se cruza): se deja */
        guard++;
    }
    if (m == 3) shape_tri(p[idx[0] * 2], p[idx[0] * 2 + 1], p[idx[1] * 2], p[idx[1] * 2 + 1], p[idx[2] * 2], p[idx[2] * 2 + 1], k, k, k);
    free(idx);
}
/* Línea de varios tramos con grosor; las uniones (y los extremos si se pide) son redondas. */
static void join_round(double x, double y, double r, uint32_t c) { if (r >= 1.0) lich_cv_circle(x, y, r, c); }
void lich_cv_polyline(lich_list pts, double th, uint32_t c, bool closed) {
    int n = (int)(pts.len / 2); if (n < 2) return;
    const double* p = (const double*)pts.data;
    int segs_n = closed ? n : n - 1;
    for (int i = 0; i < segs_n; i++) {
        int j = (i + 1) % n;
        lich_cv_line(p[i * 2], p[i * 2 + 1], p[j * 2], p[j * 2 + 1], th, c);
    }
    for (int i = closed ? 0 : 1; i < (closed ? n : n - 1); i++) join_round(p[i * 2], p[i * 2 + 1], th / 2, c);
}
/* Arco de circunferencia entre dos ángulos (grados, 0 = derecha, sentido horario en
 * pantalla). Grosor 0 = sector relleno (como un trozo de tarta). */
void lich_cv_arc(double x, double y, double r, double from, double to, double th, uint32_t c) {
    if (shape_cull(x - r, y - r, x + r, y + r)) return;
    double a0 = from * 3.141592653589793 / 180, a1 = to * 3.141592653589793 / 180;
    int n = (int)(shape_segs(r) * fabs(a1 - a0) / 6.283185307179586) + 2; if (n > 192) n = 192;
    uint32_t k = c; double ri = th > 0 ? r - th : 0;
    for (int i = 0; i < n; i++) {
        double t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        double c0 = cos(t0), s0 = sin(t0), c1 = cos(t1), s1 = sin(t1);
        if (ri <= 0) shape_tri(x, y, x + c0 * r, y + s0 * r, x + c1 * r, y + s1 * r, k, k, k);
        else {
            shape_tri(x + c0 * r, y + s0 * r, x + c1 * r, y + s1 * r, x + c1 * ri, y + s1 * ri, k, k, k);
            shape_tri(x + c0 * r, y + s0 * r, x + c1 * ri, y + s1 * ri, x + c0 * ri, y + s0 * ri, k, k, k);
        }
    }
}
/* Curva de Bézier cúbica de (x1,y1) a (x2,y2) con dos puntos de control. */
void lich_cv_bezier(double x1, double y1, double cx1, double cy1, double cx2, double cy2, double x2, double y2, double th, uint32_t c) {
    double largo = hypot(cx1 - x1, cy1 - y1) + hypot(cx2 - cx1, cy2 - cy1) + hypot(x2 - cx2, y2 - cy2);
    int n = (int)(largo / 6) + 4; if (n > 256) n = 256;
    double* pts = (double*)malloc(sizeof(double) * 2 * (n + 1));
    for (int i = 0; i <= n; i++) {
        double t = (double)i / n, u = 1 - t;
        pts[i * 2] = u * u * u * x1 + 3 * u * u * t * cx1 + 3 * u * t * t * cx2 + t * t * t * x2;
        pts[i * 2 + 1] = u * u * u * y1 + 3 * u * u * t * cy1 + 3 * u * t * t * cy2 + t * t * t * y2;
    }
    lich_list l; memset(&l, 0, sizeof l); l.data = pts; l.len = (n + 1) * 2;
    lich_cv_polyline(l, th, c, false);
    free(pts);
}
/* Rectángulo con degradado entre dos colores (de arriba abajo o de izquierda a derecha). */
void lich_cv_gradient(double x, double y, double w, double h, uint32_t c1, uint32_t c2, bool vertical) {
    if (shape_cull(x, y, x + w, y + h)) return;
    uint32_t a = c1, b = c2;
    uint32_t tl = a, tr = vertical ? a : b, br = b, bl = vertical ? b : a;
    shape_tri(x, y, x + w, y, x + w, y + h, tl, tr, br);
    shape_tri(x, y, x + w, y + h, x, y + h, tl, br, bl);
}

/* 9-slice: las esquinas (de `b` píxeles) no se estiran, los bordes se estiran en una
 * dirección y el centro en las dos. Para paneles y botones de cualquier tamaño. */
void lich_cv_image_9slice(int64_t id, double x, double y, double w, double h, double b, uint32_t tint) {
    double sw, sh; tex_size(id, &sw, &sh); if (sw <= 0) return;
    if (b * 2 > sw) b = sw / 2; if (b * 2 > sh) b = sh / 2;
    double db = b; if (db * 2 > w) db = w / 2; if (db * 2 > h) db = h / 2;
    double sx[4] = {0, b, sw - b, sw}, sy[4] = {0, b, sh - b, sh};
    double dx[4] = {x, x + db, x + w - db, x + w}, dy[4] = {y, y + db, y + h - db, y + h};
    for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) {
        if (sx[i + 1] <= sx[i] || sy[j + 1] <= sy[j] || dx[i + 1] <= dx[i] || dy[j + 1] <= dy[j]) continue;
        lich_cv_image_part(id, sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j], dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j], tint);
    }
}
/* Degradado circular: `c_in` en el centro y `c_out` en el borde (luces, brillos, sombras suaves). */
void lich_cv_radial(double x, double y, double r, uint32_t c_in, uint32_t c_out) {
    if (r <= 0 || shape_cull(x - r, y - r, x + r, y + r)) return;
    int n = shape_segs(r) + 8; if (n > 128) n = 128;
    double px = x + r, py = y;
    for (int i = 1; i <= n; i++) {
        double a = i * 6.283185307179586 / n, qx = x + cos(a) * r, qy = y + sin(a) * r;
        shape_tri(x, y, px, py, qx, qy, c_in, c_out, c_out);
        px = qx; py = qy;
    }
}
