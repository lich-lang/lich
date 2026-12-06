/* Módulo `regex` de Lich: expresiones regulares sin bibliotecas externas.
 *
 * Motor de vuelta atrás sobre un grafo de nodos, con conciencia de UTF-8 (`.` y
 * las clases consumen un carácter completo, no un byte). Admite:
 *   literales, .  [abc] [^a-z] [á-ú]  \d \w \s \D \W \S \b \B  ^ $
 *   ( )  (?: )  (?<nombre> )  |   * + ? {n} {n,} {n,m} y sus versiones perezosas (*? +? ??)
 *   (?= ) (?! )  (?<= ) (?<! ) (retrospección de anchura fija)
 *   \1..\9 (referencias), escapes \n \t \r \. \\ ...
 * Banderas: i (sin distinguir mayúsculas), m (^ y $ por línea), s (. incluye \n).
 */
#include "lich_rt.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

enum { N_END, N_CHAR, N_ANY, N_CLASS, N_BOL, N_EOL, N_WORDB, N_NWORDB, N_OPEN, N_CLOSE,
       N_ALT, N_REP, N_REPCONT, N_LOOK, N_BACKREF, N_JUMP };

typedef struct { uint32_t lo, hi; } rrange;
typedef struct rnode rnode;
struct rnode {
    int type;
    rnode* next;
    uint32_t ch;                 /* N_CHAR, N_BACKREF (grupo) */
    rrange* ranges; int nranges; /* N_CLASS */
    int negate;
    int group;                   /* N_OPEN/N_CLOSE */
    rnode** alts; int nalts;     /* N_ALT */
    rnode* body;                 /* N_REP, N_LOOK */
    int min, max, greedy, id;    /* N_REP */
    int ahead, neg, width;       /* N_LOOK */
    rnode* rep;                  /* N_REPCONT */
};

#define MAXGROUPS 32
#define MAXREPS 64

typedef struct {
    rnode* start;
    int ngroups, nreps;
    int icase, multiline, dotall;
    char names[MAXGROUPS][32];
    /* estado de búsqueda */
    const char* s; int64_t n;
    int64_t caps[MAXGROUPS * 2];
    int rep_count[MAXREPS]; int64_t rep_last[MAXREPS];
    int64_t match_end;
    long steps;
    /* memoria de nodos */
    rnode** pool; int npool, cappool;
} lich_regex;

static char re_err[160];

static rnode* nn(lich_regex* r, int type) {
    rnode* x = (rnode*)calloc(1, sizeof(rnode));
    x->type = type;
    if (r->npool == r->cappool) { r->cappool = r->cappool ? r->cappool * 2 : 64; r->pool = (rnode**)realloc(r->pool, sizeof(rnode*) * r->cappool); }
    r->pool[r->npool++] = x;
    return x;
}

/* ---------------------------------------------------------------- UTF-8 */
static uint32_t utf8_at(const char* s, int64_t n, int64_t i, int* len) {
    const unsigned char* u = (const unsigned char*)s + i;
    if (i >= n) { *len = 0; return 0; }
    if (u[0] < 0x80) { *len = 1; return u[0]; }
    if ((u[0] & 0xE0) == 0xC0 && i + 1 < n) { *len = 2; return ((u[0] & 0x1F) << 6) | (u[1] & 0x3F); }
    if ((u[0] & 0xF0) == 0xE0 && i + 2 < n) { *len = 3; return ((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F); }
    if ((u[0] & 0xF8) == 0xF0 && i + 3 < n) { *len = 4; return ((u[0] & 0x07) << 18) | ((u[1] & 0x3F) << 12) | ((u[2] & 0x3F) << 6) | (u[3] & 0x3F); }
    *len = 1; return u[0];
}

static uint32_t lower(uint32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;      /* Latin-1: À-Þ */
    return c;
}

static int is_word(uint32_t c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= 0xC0 && c != 0xD7 && c != 0xF7 && c < 0x2000); }
static int is_digit(uint32_t c) { return c >= '0' && c <= '9'; }
static int is_space(uint32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v' || c == 0xA0; }

/* ---------------------------------------------------------------- análisis del patrón */
typedef struct { const char* p; int64_t n, i; lich_regex* r; int err; } rparser;

static rnode* parse_alt(rparser* ps, rnode** tail);

static int pat_char(rparser* ps, uint32_t* out) {
    int len; *out = utf8_at(ps->p, ps->n, ps->i, &len); ps->i += len; return len;
}

static void add_range(rnode* c, uint32_t lo, uint32_t hi) {
    c->ranges = (rrange*)realloc(c->ranges, sizeof(rrange) * (c->nranges + 1));
    c->ranges[c->nranges].lo = lo; c->ranges[c->nranges].hi = hi; c->nranges++;
}

/* \d \w \s se guardan como rangos especiales (lo = 0xFFFFFF00 + tipo, hi = negado) */
enum { CL_DIGIT = 1, CL_WORD, CL_SPACE };
static void add_special(rnode* c, int kind, int neg) { add_range(c, 0xFFFFFF00u + kind, (uint32_t)neg); }

static int class_has(lich_regex* r, rnode* c, uint32_t ch) {
    int in = 0;
    for (int k = 0; k < c->nranges && !in; k++) {
        rrange g = c->ranges[k];
        if (g.lo >= 0xFFFFFF00u) {
            int kind = g.lo - 0xFFFFFF00u, v = kind == CL_DIGIT ? is_digit(ch) : kind == CL_WORD ? is_word(ch) : is_space(ch);
            in = g.hi ? !v : v;
        } else if (ch >= g.lo && ch <= g.hi) in = 1;
        else if (r->icase) {
            uint32_t l = lower(ch);
            for (uint32_t x = g.lo; x <= g.hi && x - g.lo < 512; x++) if (lower(x) == l) { in = 1; break; }
        }
    }
    return c->negate ? !in : in;
}

static int parse_escape(rparser* ps, rnode** out) {
    uint32_t c; pat_char(ps, &c);
    lich_regex* r = ps->r;
    rnode* x;
    switch (c) {
    case 'd': case 'w': case 's': case 'D': case 'W': case 'S':
        x = nn(r, N_CLASS);
        add_special(x, (c | 32) == 'd' ? CL_DIGIT : (c | 32) == 'w' ? CL_WORD : CL_SPACE, c < 'a');
        *out = x; return 1;
    case 'b': *out = nn(r, N_WORDB); return 1;
    case 'B': *out = nn(r, N_NWORDB); return 1;
    case 'n': c = '\n'; break;
    case 't': c = '\t'; break;
    case 'r': c = '\r'; break;
    case 'f': c = '\f'; break;
    case '0': c = 0; break;
    default:
        if (c >= '1' && c <= '9') { x = nn(r, N_BACKREF); x->ch = c - '0'; *out = x; return 1; }
    }
    x = nn(r, N_CHAR); x->ch = c; *out = x; return 1;
}

static rnode* parse_class(rparser* ps) {
    rnode* c = nn(ps->r, N_CLASS);
    if (ps->i < ps->n && ps->p[ps->i] == '^') { c->negate = 1; ps->i++; }
    int first = 1;
    while (ps->i < ps->n && (ps->p[ps->i] != ']' || first)) {
        first = 0;
        uint32_t lo;
        if (ps->p[ps->i] == '\\') {
            ps->i++;
            char e = ps->p[ps->i];
            if (strchr("dwsDWS", e) && e) { ps->i++; add_special(c, (e | 32) == 'd' ? CL_DIGIT : (e | 32) == 'w' ? CL_WORD : CL_SPACE, e < 'a'); continue; }
            pat_char(ps, &lo);
            if (lo == 'n') lo = '\n'; else if (lo == 't') lo = '\t'; else if (lo == 'r') lo = '\r';
        } else pat_char(ps, &lo);
        uint32_t hi = lo;
        if (ps->i + 1 < ps->n && ps->p[ps->i] == '-' && ps->p[ps->i + 1] != ']') {
            ps->i++;
            if (ps->p[ps->i] == '\\') ps->i++;
            pat_char(ps, &hi);
        }
        add_range(c, lo, hi);
    }
    if (ps->i >= ps->n) { snprintf(re_err, sizeof re_err, "falta ']' para cerrar la clase de caracteres"); ps->err = 1; return c; }
    ps->i++;
    return c;
}

/* fija el "siguiente" de una cadena de nodos (y de las ramas que terminan en ella) */
static void set_next(rnode* tail, rnode* to) { if (tail) tail->next = to; }

static int node_width(rnode* n, rnode* stop) {
    int w = 0;
    for (; n && n != stop; n = n->next) {
        if (n->type == N_CHAR || n->type == N_ANY || n->type == N_CLASS) w++;
        else if (n->type == N_OPEN || n->type == N_CLOSE || n->type == N_WORDB || n->type == N_NWORDB || n->type == N_BOL || n->type == N_EOL) {}
        else return -1;
    }
    return w;
}

/* átomo + cuantificador; devuelve la cabeza y deja en *tail el último nodo */
static rnode* parse_piece(rparser* ps, rnode** tail) {
    lich_regex* r = ps->r;
    rnode *head = NULL, *last = NULL;
    char c = ps->p[ps->i];
    if (c == '(') {
        ps->i++;
        int group = -1, look = 0, ahead = 1, neg = 0;
        if (ps->i + 1 < ps->n && ps->p[ps->i] == '?') {
            char k = ps->p[ps->i + 1];
            if (k == ':') ps->i += 2;
            else if (k == '=' || k == '!') { look = 1; neg = k == '!'; ps->i += 2; }
            else if (k == '<' && ps->i + 2 < ps->n && (ps->p[ps->i + 2] == '=' || ps->p[ps->i + 2] == '!')) { look = 1; ahead = 0; neg = ps->p[ps->i + 2] == '!'; ps->i += 3; }
            else if (k == '<' || k == 'P') {
                ps->i += k == 'P' ? 3 : 2;
                int64_t s0 = ps->i; while (ps->i < ps->n && ps->p[ps->i] != '>') ps->i++;
                group = ++r->ngroups;
                if (group < MAXGROUPS) { int64_t l = ps->i - s0; if (l > 31) l = 31; memcpy(r->names[group], ps->p + s0, (size_t)l); r->names[group][l] = 0; }
                ps->i++;
            }
            else { snprintf(re_err, sizeof re_err, "grupo '(?%c' no admitido", k); ps->err = 1; return NULL; }
        } else group = ++r->ngroups;
        if (group >= MAXGROUPS) { snprintf(re_err, sizeof re_err, "demasiados grupos (máximo %d)", MAXGROUPS - 1); ps->err = 1; return NULL; }
        rnode* itail = NULL;
        rnode* inner = parse_alt(ps, &itail);
        if (ps->err) return NULL;
        if (ps->i >= ps->n || ps->p[ps->i] != ')') { snprintf(re_err, sizeof re_err, "falta ')' para cerrar el grupo"); ps->err = 1; return NULL; }
        ps->i++;
        if (look) {
            rnode* lk = nn(r, N_LOOK); lk->ahead = ahead; lk->neg = neg;
            rnode* end = nn(r, N_END); set_next(itail, end);
            lk->body = inner ? inner : end;
            if (!ahead) { lk->width = node_width(lk->body, end); if (lk->width < 0) { snprintf(re_err, sizeof re_err, "la retrospección (?<= ) debe tener anchura fija"); ps->err = 1; return NULL; } }
            head = last = lk;
        } else if (group > 0) {
            rnode* o = nn(r, N_OPEN); o->group = group;
            rnode* cl = nn(r, N_CLOSE); cl->group = group;
            if (inner) { o->next = inner; set_next(itail, cl); } else o->next = cl;
            head = o; last = cl;
        } else {
            if (!inner) { inner = nn(r, N_JUMP); itail = inner; }
            head = inner; last = itail;
        }
    } else if (c == '[') { ps->i++; head = last = parse_class(ps); }
    else if (c == '.') { ps->i++; head = last = nn(r, N_ANY); }
    else if (c == '^') { ps->i++; head = last = nn(r, N_BOL); }
    else if (c == '$') { ps->i++; head = last = nn(r, N_EOL); }
    else if (c == '\\') { ps->i++; parse_escape(ps, &head); last = head; }
    else { uint32_t ch; pat_char(ps, &ch); head = last = nn(r, N_CHAR); head->ch = ch; }
    if (ps->err) return NULL;

    /* cuantificador */
    if (ps->i < ps->n && strchr("*+?{", ps->p[ps->i])) {
        int mn = 0, mx = -1;
        char q = ps->p[ps->i];
        if (q == '{') {
            int64_t save = ps->i; ps->i++;
            if (ps->i < ps->n && ps->p[ps->i] >= '0' && ps->p[ps->i] <= '9') {
                mn = 0; while (ps->i < ps->n && ps->p[ps->i] >= '0' && ps->p[ps->i] <= '9') mn = mn * 10 + (ps->p[ps->i++] - '0');
                mx = mn;
                if (ps->i < ps->n && ps->p[ps->i] == ',') {
                    ps->i++; mx = -1;
                    if (ps->i < ps->n && ps->p[ps->i] >= '0' && ps->p[ps->i] <= '9') { mx = 0; while (ps->i < ps->n && ps->p[ps->i] >= '0' && ps->p[ps->i] <= '9') mx = mx * 10 + (ps->p[ps->i++] - '0'); }
                }
                if (ps->i < ps->n && ps->p[ps->i] == '}') ps->i++;
                else { ps->i = save; *tail = last; return head; }
            } else { ps->i = save; *tail = last; return head; }   /* "{" literal */
        } else {
            ps->i++;
            if (q == '*') { mn = 0; mx = -1; } else if (q == '+') { mn = 1; mx = -1; } else { mn = 0; mx = 1; }
        }
        int greedy = 1;
        if (ps->i < ps->n && ps->p[ps->i] == '?') { greedy = 0; ps->i++; }
        rnode* rep = nn(r, N_REP);
        rep->min = mn; rep->max = mx; rep->greedy = greedy;
        rep->id = r->nreps++;
        if (rep->id >= MAXREPS) { snprintf(re_err, sizeof re_err, "patrón demasiado complejo (más de %d repeticiones)", MAXREPS); ps->err = 1; return NULL; }
        rnode* cont = nn(r, N_REPCONT); cont->rep = rep;
        rep->body = head; set_next(last, cont);
        head = last = rep;
    }
    *tail = last;
    return head;
}

static rnode* parse_seq(rparser* ps, rnode** tail) {
    rnode *head = NULL, *last = NULL;
    while (ps->i < ps->n && ps->p[ps->i] != '|' && ps->p[ps->i] != ')') {
        rnode* t = NULL;
        rnode* h = parse_piece(ps, &t);
        if (ps->err) return NULL;
        if (!head) head = h; else set_next(last, h);
        last = t;
    }
    *tail = last;
    return head;
}

static rnode* parse_alt(rparser* ps, rnode** tail) {
    rnode* t1 = NULL;
    rnode* first = parse_seq(ps, &t1);
    if (ps->err || ps->i >= ps->n || ps->p[ps->i] != '|') { *tail = t1; return first; }
    lich_regex* r = ps->r;
    rnode* alt = nn(r, N_ALT);
    rnode* join = nn(r, N_JUMP);
    rnode* h = first ? first : join; if (first) set_next(t1, join);
    alt->alts = (rnode**)malloc(sizeof(rnode*)); alt->alts[0] = h; alt->nalts = 1;
    while (ps->i < ps->n && ps->p[ps->i] == '|') {
        ps->i++;
        rnode* t = NULL;
        rnode* b = parse_seq(ps, &t);
        if (ps->err) return NULL;
        if (b) set_next(t, join); else b = join;
        alt->alts = (rnode**)realloc(alt->alts, sizeof(rnode*) * (alt->nalts + 1));
        alt->alts[alt->nalts++] = b;
    }
    *tail = join;
    return alt;
}

/* ---------------------------------------------------------------- búsqueda */
static int m(lich_regex* r, rnode* n, int64_t pos);

static int rep_iter(lich_regex* r, rnode* rep, int64_t pos) {
    int id = rep->id, c = r->rep_count[id];
    int64_t last = r->rep_last[id];
    int can_more = (rep->max < 0 || c < rep->max) && !(c >= rep->min && pos == last);
    if (rep->greedy) {
        if (can_more) {
            r->rep_count[id] = c + 1; r->rep_last[id] = pos;
            if (m(r, rep->body, pos)) return 1;
            r->rep_count[id] = c; r->rep_last[id] = last;
        }
        return c >= rep->min && m(r, rep->next, pos);
    }
    if (c >= rep->min && m(r, rep->next, pos)) return 1;
    if (can_more) {
        r->rep_count[id] = c + 1; r->rep_last[id] = pos;
        if (m(r, rep->body, pos)) return 1;
        r->rep_count[id] = c; r->rep_last[id] = last;
    }
    return 0;
}

static int single(lich_regex* r, rnode* n, int64_t pos, int* len) {
    if (pos >= r->n) return 0;
    uint32_t c = utf8_at(r->s, r->n, pos, len);
    if (n->type == N_ANY) return r->dotall || c != '\n';
    if (n->type == N_CHAR) return c == n->ch || (r->icase && lower(c) == lower(n->ch));
    return class_has(r, n, c);
}

static int m(lich_regex* r, rnode* n, int64_t pos) {
    for (;;) {
        if (++r->steps > 20000000) return 0;   /* protección contra patrones catastróficos */
        if (!n) { r->match_end = pos; return 1; }
        int len;
        switch (n->type) {
        case N_END: r->match_end = pos; return 1;
        case N_JUMP: n = n->next; continue;
        case N_CHAR: case N_ANY: case N_CLASS:
            if (!single(r, n, pos, &len)) return 0;
            pos += len; n = n->next; continue;
        case N_BOL:
            if (!(pos == 0 || (r->multiline && r->s[pos - 1] == '\n'))) return 0;
            n = n->next; continue;
        case N_EOL:
            if (!(pos == r->n || (r->multiline && r->s[pos] == '\n'))) return 0;
            n = n->next; continue;
        case N_WORDB: case N_NWORDB: {
            int la, lb = 0;
            int a = pos < r->n && is_word(utf8_at(r->s, r->n, pos, &la));
            int64_t p = pos; while (p > 0 && ((unsigned char)r->s[p - 1] & 0xC0) == 0x80) p--;
            int b = pos > 0 && is_word(utf8_at(r->s, r->n, p > 0 ? p - 1 : 0, &lb));
            if (pos > 0) { int64_t q = pos - 1; while (q > 0 && ((unsigned char)r->s[q] & 0xC0) == 0x80) q--; b = is_word(utf8_at(r->s, r->n, q, &lb)); }
            if ((a != b) != (n->type == N_WORDB)) return 0;
            n = n->next; continue;
        }
        case N_OPEN: {
            int64_t old = r->caps[n->group * 2];
            r->caps[n->group * 2] = pos;
            if (m(r, n->next, pos)) return 1;
            r->caps[n->group * 2] = old; return 0;
        }
        case N_CLOSE: {
            int64_t old = r->caps[n->group * 2 + 1];
            r->caps[n->group * 2 + 1] = pos;
            if (m(r, n->next, pos)) return 1;
            r->caps[n->group * 2 + 1] = old; return 0;
        }
        case N_BACKREF: {
            int g = (int)n->ch;
            int64_t a = r->caps[g * 2], b = r->caps[g * 2 + 1];
            if (a < 0 || b < 0) { n = n->next; continue; }
            int64_t l = b - a;
            if (pos + l > r->n) return 0;
            for (int64_t k = 0; k < l; k++) {
                char x = r->s[a + k], y = r->s[pos + k];
                if (x != y && !(r->icase && lower((unsigned char)x) == lower((unsigned char)y))) return 0;
            }
            pos += l; n = n->next; continue;
        }
        case N_ALT:
            for (int k = 0; k < n->nalts; k++) if (m(r, n->alts[k], pos)) return 1;
            return 0;
        case N_LOOK: {
            int64_t save_end = r->match_end, ok;
            if (n->ahead) ok = m(r, n->body, pos);
            else {
                /* retrospección de anchura fija (en caracteres): retroceder n caracteres */
                int64_t p = pos; int w = n->width;
                while (w > 0 && p > 0) { p--; while (p > 0 && ((unsigned char)r->s[p] & 0xC0) == 0x80) p--; w--; }
                ok = w == 0 && m(r, n->body, p) && r->match_end == pos;
            }
            r->match_end = save_end;
            if (ok == n->neg) return 0;
            n = n->next; continue;
        }
        case N_REP: {
            rnode* b = n->body;
            /* camino rápido: repetición de un solo carácter sin grupos (.* [a-z]+ \d{2,4}) */
            if ((b->type == N_CHAR || b->type == N_ANY || b->type == N_CLASS) && b->next && b->next->type == N_REPCONT) {
                int64_t posv[64]; int64_t* ps = posv; int cap = 64, cnt = 0;
                int64_t p = pos;
                ps[0] = p;
                while ((n->max < 0 || cnt < n->max) && single(r, b, p, &len)) {
                    p += len; cnt++;
                    if (cnt >= cap) { int64_t* nw = (int64_t*)malloc(sizeof(int64_t) * cap * 2); memcpy(nw, ps, sizeof(int64_t) * cap); if (ps != posv) free(ps); ps = nw; cap *= 2; }
                    ps[cnt] = p;
                    if (!n->greedy && cnt >= n->min) break;
                }
                int res = 0;
                if (n->greedy) {
                    for (int k = cnt; k >= n->min; k--) if (m(r, n->next, ps[k])) { res = 1; break; }
                } else {
                    /* perezoso: probar de menos a más */
                    int64_t q = pos; int k = 0;
                    while (k < n->min) { if (!single(r, b, q, &len)) { if (ps != posv) free(ps); return 0; } q += len; k++; }
                    for (;;) {
                        if (m(r, n->next, q)) { res = 1; break; }
                        if (n->max >= 0 && k >= n->max) break;
                        if (!single(r, b, q, &len)) break;
                        q += len; k++;
                    }
                }
                if (ps != posv) free(ps);
                return res;
            }
            int id = n->id, sc = r->rep_count[id]; int64_t sl = r->rep_last[id];
            r->rep_count[id] = 0; r->rep_last[id] = -1;
            int res = rep_iter(r, n, pos);
            if (!res) { r->rep_count[id] = sc; r->rep_last[id] = sl; }
            return res;
        }
        case N_REPCONT:
            return rep_iter(r, n->rep, pos);
        }
        return 0;
    }
}

/* ---------------------------------------------------------------- API para Lich */
void* lich_re_compile(lich_str pat, lich_str flags) {
    re_err[0] = 0;
    lich_regex* r = (lich_regex*)calloc(1, sizeof(lich_regex));
    for (int64_t k = 0; k < flags.len; k++) {
        if (flags.ptr[k] == 'i') r->icase = 1; else if (flags.ptr[k] == 'm') r->multiline = 1; else if (flags.ptr[k] == 's') r->dotall = 1;
    }
    rparser ps = { pat.ptr, pat.len, 0, r, 0 };
    rnode* tail = NULL;
    rnode* head = parse_alt(&ps, &tail);
    if (!ps.err && ps.i < ps.n) { snprintf(re_err, sizeof re_err, "')' sin '(' en la posición %lld", (long long)ps.i); ps.err = 1; }
    if (ps.err) {
        for (int k = 0; k < r->npool; k++) { free(r->pool[k]->ranges); free(r->pool[k]->alts); free(r->pool[k]); }
        free(r->pool); free(r);
        return NULL;
    }
    rnode* end = nn(r, N_END);
    if (head) set_next(tail, end); else head = end;
    r->start = head;
    return r;
}

lich_str lich_re_error(void) { return lich_str_from_cstr(re_err); }

void lich_re_free(void* p) {
    lich_regex* r = (lich_regex*)p;
    if (!r) return;
    for (int k = 0; k < r->npool; k++) { free(r->pool[k]->ranges); free(r->pool[k]->alts); free(r->pool[k]); }
    free(r->pool); free(r);
}

/* Busca desde `from` (bytes). Devuelve true y deja los grupos listos para group_*(). */
bool lich_re_search(void* p, lich_str s, int64_t from) {
    lich_regex* r = (lich_regex*)p;
    if (!r) return false;
    r->s = s.ptr; r->n = s.len; r->steps = 0;
    for (int64_t start = from < 0 ? 0 : from; start <= s.len; start++) {
        if (start > 0 && start < s.len && ((unsigned char)s.ptr[start] & 0xC0) == 0x80) continue;   /* no empezar a mitad de un carácter */
        for (int k = 0; k < MAXGROUPS * 2; k++) r->caps[k] = -1;
        if (m(r, r->start, start)) { r->caps[0] = start; r->caps[1] = r->match_end; return true; }
        if (r->steps > 20000000) break;
    }
    return false;
}

bool lich_re_fullmatch(void* p, lich_str s) {
    lich_regex* r = (lich_regex*)p;
    if (!r) return false;
    r->s = s.ptr; r->n = s.len; r->steps = 0;
    for (int k = 0; k < MAXGROUPS * 2; k++) r->caps[k] = -1;
    if (m(r, r->start, 0) && r->match_end == s.len) { r->caps[0] = 0; r->caps[1] = s.len; return true; }
    return false;
}

int64_t lich_re_groups(void* p) { return p ? ((lich_regex*)p)->ngroups : 0; }
int64_t lich_re_start(void* p, int64_t g) { lich_regex* r = (lich_regex*)p; return (r && g >= 0 && g < MAXGROUPS) ? r->caps[g * 2] : -1; }
int64_t lich_re_end(void* p, int64_t g) { lich_regex* r = (lich_regex*)p; return (r && g >= 0 && g < MAXGROUPS) ? r->caps[g * 2 + 1] : -1; }

int64_t lich_re_group_index(void* p, lich_str name) {
    lich_regex* r = (lich_regex*)p;
    if (!r) return -1;
    for (int g = 1; g <= r->ngroups && g < MAXGROUPS; g++)
        if ((int64_t)strlen(r->names[g]) == name.len && memcmp(r->names[g], name.ptr, (size_t)name.len) == 0) return g;
    return -1;
}

lich_str lich_re_group_name(void* p, int64_t g) {
    lich_regex* r = (lich_regex*)p;
    if (!r || g <= 0 || g >= MAXGROUPS) return lich_str_from_cstr("");
    return lich_str_from_cstr(r->names[g]);
}
