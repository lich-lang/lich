/*
 * Escáner externo de la gramática de Lich.
 *
 * Produce los tokens que una gramática libre de contexto no puede describir:
 *   - _newline / _indent / _dedent: Lich delimita los bloques por indentación.
 *     Igual que el compilador: las líneas vacías o de sólo comentario no cuentan,
 *     y una línea que termina en un operador (+, =, ",", and, or...) continúa en
 *     la siguiente (el parser no espera un salto ahí, así que no se emite).
 *   - el contenido de los textos: "...", r"..." (crudo) y """...""" (varias líneas),
 *     cortándolo donde empieza una interpolación {expr}, $nombre o $(expr).
 *     Un "{" sólo interpola si lo que sigue parece una expresión (como en el
 *     compilador), así "{" o "body { color: red }" se escriben tal cual.
 *
 * Basado en la estructura del escáner de tree-sitter-python (MIT).
 */
#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <wctype.h>

enum TokenType {
    NEWLINE,
    INDENT,
    DEDENT,
    STRING_START,
    STRING_CONTENT,
    ESCAPE_INTERPOLATION,
    STRING_END,
    CLOSE_PAREN,
    CLOSE_BRACKET,
    CLOSE_BRACE,
};

#define MAX_DEPTH 256

enum { FLAG_RAW = 1, FLAG_TRIPLE = 2 };

typedef struct {
    uint16_t indents[MAX_DEPTH];
    uint32_t indent_count;
    uint8_t delimiters[MAX_DEPTH];
    uint32_t delimiter_count;
} Scanner;

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }
static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static bool is_ident_start(int32_t c) { return iswalpha(c) || c == '_' || c > 127; }

/* ¿Lo que sigue a "{" parece una expresión?  (mismo criterio que lexer.py) */
static bool starts_interpolation(int32_t c) {
    return iswalnum(c) || c == '_' || c == '(' || c == '[' || c == '-' || c == '\'' || c == '.' || c == '!' || c > 127;
}

/* ¿La interpolación que empieza aquí (justo tras "{") se cierra con "}" en esta línea? */
static bool interpolation_closes(TSLexer *lexer) {
    int depth = 0;
    while (!lexer->eof(lexer) && lexer->lookahead != '\n') {
        int32_t c = lexer->lookahead;
        if (c == '"') {
            advance(lexer);
            while (!lexer->eof(lexer) && lexer->lookahead != '"' && lexer->lookahead != '\n') {
                if (lexer->lookahead == '\\') advance(lexer);
                advance(lexer);
            }
            if (lexer->eof(lexer) || lexer->lookahead == '\n') return false;
        } else if (c == '(' || c == '[' || c == '{') {
            depth++;
        } else if (c == ')' || c == ']' || c == '}') {
            if (depth == 0) return c == '}';
            depth--;
        }
        advance(lexer);
    }
    return false;
}

static bool scan_string(Scanner *s, TSLexer *lexer) {
    uint8_t flags = s->delimiters[s->delimiter_count - 1];
    bool raw = flags & FLAG_RAW, triple = flags & FLAG_TRIPLE;
    bool has_content = false;
    lexer->result_symbol = STRING_CONTENT;
    for (;;) {
        lexer->mark_end(lexer);
        int32_t c = lexer->lookahead;
        if (lexer->eof(lexer)) {
            if (has_content) return true;
            s->delimiter_count--;
            lexer->result_symbol = STRING_END;
            return true;          /* texto sin cerrar: se cierra aquí */
        }
        if (c == '"') {
            if (has_content) return true;
            advance(lexer);
            if (triple) {
                if (lexer->lookahead != '"') { has_content = true; continue; }
                advance(lexer);
                if (lexer->lookahead != '"') { has_content = true; continue; }
                advance(lexer);
            }
            lexer->mark_end(lexer);
            s->delimiter_count--;
            lexer->result_symbol = STRING_END;
            return true;
        }
        if (c == '\n' && !triple) {
            if (has_content) return true;
            s->delimiter_count--;
            lexer->result_symbol = STRING_END;   /* error: el texto no se cerró en su línea */
            return true;
        }
        if (raw) { advance(lexer); has_content = true; continue; }
        if (c == '\\') {
            if (has_content) return true;
            return false;         /* la gramática reconoce la secuencia de escape */
        }
        if (c == '{') {
            advance(lexer);
            if (lexer->lookahead == '{') {          /* {{ = llave literal */
                if (has_content) return true;
                advance(lexer);
                lexer->mark_end(lexer);
                lexer->result_symbol = ESCAPE_INTERPOLATION;
                return true;
            }
            if (lexer->lookahead == '"') {
                /* {"texto"...}: interpola sólo si la llave se cierra en esta línea (como el compilador) */
                if (has_content) return true;
                lexer->mark_end(lexer);                 /* por si es un "{" literal */
                if (interpolation_closes(lexer)) return false;
                lexer->result_symbol = STRING_CONTENT;
                return true;
            }
            if (starts_interpolation(lexer->lookahead)) {
                if (has_content) return true;   /* el contenido acaba justo antes de { */
                return false;                   /* la gramática reconoce la interpolación */
            }
            has_content = true;                 /* "{" literal */
            continue;
        }
        if (c == '}') {
            advance(lexer);
            if (lexer->lookahead == '}') {
                if (has_content) return true;
                advance(lexer);
                lexer->mark_end(lexer);
                lexer->result_symbol = ESCAPE_INTERPOLATION;
                return true;
            }
            has_content = true;
            continue;
        }
        if (c == '$') {
            advance(lexer);
            if (is_ident_start(lexer->lookahead) || lexer->lookahead == '(') {
                if (has_content) return true;
                return false;     /* $nombre o $(expr) */
            }
            has_content = true;   /* "$5", "$ " se quedan tal cual */
            continue;
        }
        advance(lexer);
        has_content = true;
    }
}

bool tree_sitter_lich_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid) {
    Scanner *s = (Scanner *)payload;
    bool error_recovery = valid[STRING_CONTENT] && valid[INDENT];
    bool within_brackets = valid[CLOSE_BRACE] || valid[CLOSE_PAREN] || valid[CLOSE_BRACKET];

    if (valid[STRING_CONTENT] && s->delimiter_count > 0 && !error_recovery) return scan_string(s, lexer);

    lexer->mark_end(lexer);

    bool found_eol = false;
    uint32_t indent = 0;
    int32_t first_comment_indent = -1;
    for (;;) {
        int32_t c = lexer->lookahead;
        if (c == '\n') { found_eol = true; indent = 0; skip(lexer); }
        else if (c == ' ') { indent++; skip(lexer); }
        else if (c == '\t') { indent += 4; skip(lexer); }
        else if (c == '\r' || c == '\f' || c == 0xFEFF) { skip(lexer); }
        else if (c == '#' || c == '/') {
            if (c == '/') {
                skip(lexer);
                if (lexer->lookahead != '/') return false;   /* una división, no un comentario */
            }
            /* comentario tras código: el salto lo decide la siguiente llamada */
            if (!found_eol) return false;
            if (first_comment_indent == -1) first_comment_indent = (int32_t)indent;
            while (lexer->lookahead && lexer->lookahead != '\n' && !lexer->eof(lexer)) skip(lexer);
            indent = 0;
        }
        else if (c == '\\') {
            skip(lexer);
            if (lexer->lookahead == '\r') skip(lexer);
            if (lexer->lookahead == '\n' || lexer->eof(lexer)) skip(lexer);
            else return false;
        }
        else if (lexer->eof(lexer)) { indent = 0; found_eol = true; break; }
        else break;
    }

    if (found_eol && lexer->lookahead == '.' && valid[NEWLINE]) {
        /* ¿«.nombre(»? entonces la línea continúa una cadena de métodos: no hay salto */
        advance(lexer);
        if (is_ident_start(lexer->lookahead)) {
            while (iswalnum(lexer->lookahead) || lexer->lookahead == '_' || lexer->lookahead > 127) advance(lexer);
            if (lexer->lookahead == '(') return false;
        }
        lexer->result_symbol = NEWLINE;   /* no era una cadena: salto normal (sin INDENT) */
        return true;
    }
    if (found_eol) {
        if (s->indent_count > 0) {
            uint16_t current = s->indents[s->indent_count - 1];
            if (valid[INDENT] && indent > current && s->indent_count < MAX_DEPTH) {
                s->indents[s->indent_count++] = (uint16_t)indent;
                lexer->result_symbol = INDENT;
                return true;
            }
            if ((valid[DEDENT] || (!valid[NEWLINE] && !within_brackets)) && indent < current &&
                first_comment_indent < (int32_t)current) {
                s->indent_count--;
                lexer->result_symbol = DEDENT;
                return true;
            }
        }
        if (valid[NEWLINE] && !error_recovery) {
            lexer->result_symbol = NEWLINE;
            return true;
        }
    }

    /* comienzo de un texto: "  r"  """ */
    if (valid[STRING_START] && !error_recovery) {
        uint8_t flags = 0;
        if (lexer->lookahead == 'r') { flags |= FLAG_RAW; advance(lexer); }
        if (lexer->lookahead != '"') return false;
        advance(lexer);
        lexer->mark_end(lexer);
        if (lexer->lookahead == '"') {
            advance(lexer);
            if (lexer->lookahead == '"') {
                advance(lexer);
                lexer->mark_end(lexer);
                flags |= FLAG_TRIPLE;
            }
            /* si no: es "" (texto vacío); el token acaba en la primera comilla */
        }
        if (s->delimiter_count >= MAX_DEPTH) return false;
        s->delimiters[s->delimiter_count++] = flags;
        lexer->result_symbol = STRING_START;
        return true;
    }
    return false;
}

void *tree_sitter_lich_external_scanner_create(void) {
    Scanner *s = (Scanner *)calloc(1, sizeof(Scanner));
    s->indents[0] = 0;
    s->indent_count = 1;
    return s;
}

void tree_sitter_lich_external_scanner_destroy(void *payload) { free(payload); }

unsigned tree_sitter_lich_external_scanner_serialize(void *payload, char *buffer) {
    Scanner *s = (Scanner *)payload;
    unsigned size = 0;
    uint32_t dc = s->delimiter_count < 255 ? s->delimiter_count : 255;
    buffer[size++] = (char)dc;
    memcpy(&buffer[size], s->delimiters, dc);
    size += dc;
    for (uint32_t i = 1; i < s->indent_count && size + 2 <= TREE_SITTER_SERIALIZATION_BUFFER_SIZE; i++) {
        buffer[size++] = (char)(s->indents[i] & 0xFF);
        buffer[size++] = (char)(s->indents[i] >> 8);
    }
    return size;
}

void tree_sitter_lich_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    Scanner *s = (Scanner *)payload;
    s->delimiter_count = 0;
    s->indent_count = 1;
    s->indents[0] = 0;
    if (length == 0) return;
    unsigned size = 0;
    uint32_t dc = (uint8_t)buffer[size++];
    memcpy(s->delimiters, &buffer[size], dc);
    s->delimiter_count = dc;
    size += dc;
    while (size + 1 < length && s->indent_count < MAX_DEPTH) {
        uint16_t v = (uint8_t)buffer[size] | ((uint16_t)(uint8_t)buffer[size + 1] << 8);
        s->indents[s->indent_count++] = v;
        size += 2;
    }
}
