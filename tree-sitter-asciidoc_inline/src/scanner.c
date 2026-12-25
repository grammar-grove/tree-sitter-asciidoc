#include "include/base_types.h"
#include "tree_sitter/parser.h"

typedef enum TokenType {
    TOKEN_TYPE_EOF,
    TOKEN_HARD_WRAP_PLUS,
    TOKEN_EMPHASIS_BEGIN,
    TOKEN_ITALIC_BEGIN,
    TOKEN_MONOSPACE_BEGIN,
    TOKEN_HIGHLIGHT_BEGIN,
    TOKEN_TYPOGRAPHIC_DOUBLE_BEGIN,
    TOKEN_TYPOGRAPHIC_SINGLE_BEGIN,
    TOKEN_MACRO_COLON,
    TOKEN_SUPERSCRIPT_BEGIN,
    TOKEN_SUBSCRIPT_BEGIN,
    TOKEN_DOUBLE_EMPHASIS_BEGIN,
    TOKEN_DOUBLE_ITALIC_BEGIN,
    TOKEN_DOUBLE_MONOSPACE_BEGIN,
    TOKEN_DOUBLE_HIGHLIGHT_BEGIN,
    TOKEN_DOUBLE_PLUS_BEGIN,
} TokenType;

// How far to look for the `[` of a macro, which keeps lines full of colons linear.
#define MACRO_LOOKAHEAD 1024
// How far to look for the closing pair of an unconstrained span.
#define PAIR_LOOKAHEAD 4096

static bool is_space(int32_t c) {
    return c == ' ' || c == '\t';
}

static bool is_word_char(int32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9');
}

// The rest of an unconstrained opener, with the lexer on its second `d`. It
// counts only when another pair of `d` follows.
static bool scan_pair_close(TSLexer *lexer, int32_t d, TokenType symbol) {
    lexer->advance(lexer, false);
    lexer->mark_end(lexer);
    bool after_d = false;
    for (unsigned i = 0; i < PAIR_LOOKAHEAD && !lexer->eof(lexer); i++) {
        if (lexer->lookahead == d && after_d) {
            lexer->result_symbol = symbol;
            return true;
        }
        after_d = lexer->lookahead == d;
        lexer->advance(lexer, false);
    }
    return false;
}

// Scan a constrained opening delimiter `d` (the lexer is positioned after it).
//
// AsciiDoc constrained formatting only applies when the span is balanced.
// Emit the opening delimiter token only when:
//   - the opener is immediately followed by a non-space, non-delimiter char,
//   - and a valid closing `d` exists later on the same line: not escaped,
//     preceded by a non-space, and followed by a word boundary.
// Otherwise return false so the delimiter falls back to plain punctuation
// instead of error-recovering into a formatting node with a missing close.
static bool scan_constrained_begin(TSLexer *lexer, int32_t d,
                                   TokenType symbol) {
    int32_t after = lexer->lookahead;
    if (lexer->eof(lexer) || after == d || is_space(after) || after == '\n' ||
        after == '\r') {
        return false;
    }
    // The emitted token is exactly the opening delimiter.
    lexer->mark_end(lexer);

    // Look ahead for a valid close on the same line.
    int32_t prev = after;
    lexer->advance(lexer, false);
    while (!lexer->eof(lexer) && lexer->lookahead != '\n' &&
           lexer->lookahead != '\r') {
        int32_t c = lexer->lookahead;
        if (c == d && prev != '\\' && !is_space(prev)) {
            lexer->advance(lexer, false);
            int32_t next = lexer->lookahead;
            // A doubled delimiter is the unconstrained form, not a close.
            if (next != d && (lexer->eof(lexer) || !is_word_char(next))) {
                lexer->result_symbol = symbol;
                return true;
            }
            prev = c;
            continue;
        }
        prev = c;
        lexer->advance(lexer, false);
    }
    return false;
}

// A constrained or unconstrained opener `d`, whichever the text allows.
static bool scan_delimiter(TSLexer *lexer, const bool *valid_symbols, int32_t d, TokenType single,
                           TokenType pair) {
    lexer->advance(lexer, false);
    if (lexer->lookahead == d) {
        return valid_symbols[pair] && scan_pair_close(lexer, d, pair);
    }
    return valid_symbols[single] && scan_constrained_begin(lexer, d, single);
}

// The rest of a `++` opener, with the lexer on its second `+`. `+++` is the raw
// passthrough, which the grammar lexes itself.
static bool scan_double_plus(TSLexer *lexer) {
    if (lexer->lookahead != '+') {
        return false;
    }
    lexer->advance(lexer, false);
    if (lexer->lookahead == '+') {
        return false;
    }
    lexer->mark_end(lexer);
    bool after_plus = false;
    for (unsigned i = 0; i < PAIR_LOOKAHEAD && !lexer->eof(lexer); i++) {
        if (lexer->lookahead == '+' && after_plus) {
            lexer->result_symbol = TOKEN_DOUBLE_PLUS_BEGIN;
            return true;
        }
        after_plus = lexer->lookahead == '+';
        lexer->advance(lexer, false);
    }
    return false;
}

// Scan a typographic-quote opener: a quote char (`"` for double, `'` for
// single) immediately followed by a backtick.  The emitted token is the
// 2-char opener.  Emit it only when the content starts immediately (no
// space) and the first unescaped backtick after it is followed by the same
// quote char -- i.e. a valid `<backtick><quote>` close on the same line.
// Otherwise return false so the quote falls back to plain punctuation.
static bool scan_typographic_begin(TSLexer *lexer, int32_t quote,
                                   TokenType symbol) {
    lexer->advance(lexer, false); // consume the quote char
    if (lexer->lookahead != '`') {
        return false;
    }
    lexer->advance(lexer, false); // consume the backtick
    int32_t after = lexer->lookahead;
    if (lexer->eof(lexer) || is_space(after) || after == '\n' ||
        after == '\r' || after == '`') {
        return false;
    }
    lexer->mark_end(lexer); // token is exactly the 2-char opener

    int32_t prev = after;
    lexer->advance(lexer, false);
    while (!lexer->eof(lexer) && lexer->lookahead != '\n' &&
           lexer->lookahead != '\r') {
        if (lexer->lookahead == '`' && prev != '\\') {
            lexer->advance(lexer, false);
            if (lexer->lookahead == quote) {
                lexer->result_symbol = symbol;
                return true;
            }
            // First backtick is not a close; the content rule stops here, so
            // there is no valid typographic quote.
            return false;
        }
        prev = lexer->lookahead;
        lexer->advance(lexer, false);
    }
    return false;
}

// The `:` of a macro: its target does not start with a space, and a `[` follows on the line.
static bool scan_macro_colon(TSLexer *lexer) {
    lexer->advance(lexer, false);
    lexer->mark_end(lexer);
    if (is_space(lexer->lookahead)) {
        return false;
    }
    for (unsigned i = 0; i < MACRO_LOOKAHEAD && !lexer->eof(lexer) && lexer->lookahead != '\n' &&
                         lexer->lookahead != '\r';
         i++) {
        if (lexer->lookahead == '[') {
            lexer->result_symbol = TOKEN_MACRO_COLON;
            return true;
        }
        lexer->advance(lexer, false);
    }
    return false;
}

// A superscript or subscript opener `d`: one run without spaces, then an unescaped `d`.
static bool scan_script_begin(TSLexer *lexer, int32_t d, TokenType symbol) {
    lexer->advance(lexer, false);
    lexer->mark_end(lexer);
    int32_t prev = 0;
    while (!lexer->eof(lexer) && !is_space(lexer->lookahead) && lexer->lookahead != '\n' && lexer->lookahead != '\r') {
        int32_t c = lexer->lookahead;
        if (c == d && prev != '\\') {
            lexer->result_symbol = symbol;
            return prev != 0;
        }
        prev = c;
        lexer->advance(lexer, false);
    }
    return false;
}

void *tree_sitter_asciidoc_inline_external_scanner_create() {
    return NULL;
}

void tree_sitter_asciidoc_inline_external_scanner_destroy(void *payload) {
    // ...
}

unsigned tree_sitter_asciidoc_inline_external_scanner_serialize(void *payload,
                                                                char *buffer) {
    return 0;
}

void tree_sitter_asciidoc_inline_external_scanner_deserialize(
    void *payload, const char *buffer, unsigned length) {
    // ...
}

bool tree_sitter_asciidoc_inline_external_scanner_scan(
    void *payload, TSLexer *lexer, const bool *valid_symbols) {
    // Skip leading inline whitespace, kept out of any emitted token (the
    // `skip' flag), remembering whether we saw any -- a hard wrap needs a
    // preceding space.  Falling through (rather than bailing on spaces)
    // lets a constrained delimiter after a space still be recognized.
    // Spaces only count toward a hard wrap when they follow text on the
    // line; leading indentation (column 0) does not, so "    +" stays
    // punctuation while "text +" is a hard wrap.
    // Before the whitespace below is skipped: the colon is part of the macro name.
    if (valid_symbols[TOKEN_MACRO_COLON] && lexer->lookahead == ':') {
        return scan_macro_colon(lexer);
    }

    bool had_space = false;
    bool crossed_newline = false;
    unsigned spaces = 0;
    for (;;) {
        if (lexer->lookahead == ' ' || lexer->lookahead == '\t') {
            had_space = !crossed_newline;
            spaces++;
            lexer->advance(lexer, true);
        } else if (lexer->lookahead == '\n' || lexer->lookahead == '\r') {
            // A newline ends the run of spaces relevant to a hard wrap.
            had_space = false;
            crossed_newline = true;
            lexer->advance(lexer, true);
        } else {
            break;
        }
    }
    // The column costs as much as the line is long, so it is read only where a
    // hard wrap is possible.
    if (had_space && lexer->lookahead == '+' && lexer->get_column(lexer) == spaces) {
        had_space = false;
    }

    // Hard wrap: a trailing " +" at the end of a line.
    if (valid_symbols[TOKEN_HARD_WRAP_PLUS] && had_space &&
        lexer->lookahead == '+') {
        lexer->advance(lexer, false);
        if (lexer->eof(lexer) || lexer->lookahead == '\n' ||
            lexer->lookahead == '\r') {
            lexer->mark_end(lexer);
            lexer->result_symbol = TOKEN_HARD_WRAP_PLUS;
            return true;
        }
        return valid_symbols[TOKEN_DOUBLE_PLUS_BEGIN] && scan_double_plus(lexer);
    }

    int32_t la = lexer->lookahead;
    if (valid_symbols[TOKEN_SUPERSCRIPT_BEGIN] && la == '^') {
        return scan_script_begin(lexer, '^', TOKEN_SUPERSCRIPT_BEGIN);
    }
    if (valid_symbols[TOKEN_SUBSCRIPT_BEGIN] && la == '~') {
        return scan_script_begin(lexer, '~', TOKEN_SUBSCRIPT_BEGIN);
    }
    if (la == '*' && (valid_symbols[TOKEN_EMPHASIS_BEGIN] || valid_symbols[TOKEN_DOUBLE_EMPHASIS_BEGIN])) {
        return scan_delimiter(lexer, valid_symbols, '*', TOKEN_EMPHASIS_BEGIN, TOKEN_DOUBLE_EMPHASIS_BEGIN);
    }
    if (la == '_' && (valid_symbols[TOKEN_ITALIC_BEGIN] || valid_symbols[TOKEN_DOUBLE_ITALIC_BEGIN])) {
        return scan_delimiter(lexer, valid_symbols, '_', TOKEN_ITALIC_BEGIN, TOKEN_DOUBLE_ITALIC_BEGIN);
    }
    if (la == '`' && (valid_symbols[TOKEN_MONOSPACE_BEGIN] || valid_symbols[TOKEN_DOUBLE_MONOSPACE_BEGIN])) {
        return scan_delimiter(lexer, valid_symbols, '`', TOKEN_MONOSPACE_BEGIN, TOKEN_DOUBLE_MONOSPACE_BEGIN);
    }
    if (la == '#' && (valid_symbols[TOKEN_HIGHLIGHT_BEGIN] || valid_symbols[TOKEN_DOUBLE_HIGHLIGHT_BEGIN])) {
        return scan_delimiter(lexer, valid_symbols, '#', TOKEN_HIGHLIGHT_BEGIN, TOKEN_DOUBLE_HIGHLIGHT_BEGIN);
    }
    if (la == '+' && valid_symbols[TOKEN_DOUBLE_PLUS_BEGIN]) {
        lexer->advance(lexer, false);
        return scan_double_plus(lexer);
    }
    if (valid_symbols[TOKEN_TYPOGRAPHIC_DOUBLE_BEGIN] && la == '"') {
        return scan_typographic_begin(lexer, '"',
                                      TOKEN_TYPOGRAPHIC_DOUBLE_BEGIN);
    }
    if (valid_symbols[TOKEN_TYPOGRAPHIC_SINGLE_BEGIN] && la == '\'') {
        return scan_typographic_begin(lexer, '\'',
                                      TOKEN_TYPOGRAPHIC_SINGLE_BEGIN);
    }

    if (lexer->eof(lexer)) {
        if (valid_symbols[TOKEN_TYPE_EOF]) {
            lexer->result_symbol = TOKEN_TYPE_EOF;
            return true;
        }
    }

    return false;
}
