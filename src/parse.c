/* spdxc parser: tokenizer + recursive-descent parser for SPDX license
 * expressions (SPDX spec Annex D, v2.3.1).
 *
 * Precedence, tightest first: "+" suffix, WITH, AND, OR. Operators
 * AND/OR/WITH are case-sensitive (uppercase only). License and exception
 * ids are matched case-insensitively and stored in canonical case.
 *
 * Deliberate deviation from a strict reading of the spec ABNF: WITH binds
 * to the preceding simple expression OR a parenthesised expression, so
 * "(MIT) WITH Classpath-exception-2.0" parses. The ABNF only allows WITH
 * after a simple-expression, but parentheses are grouping, and the de
 * facto reference parsers accept the parenthesised form. */
#include "internal.h"

#include "spdxc/parse.h"

#include <stdio.h>
#include <string.h>

typedef enum spdxc_tok_kind {
    TOK_EOF,
    TOK_IDENT, /* [A-Za-z0-9.-]+ */
    TOK_PLUS,  /* '+' */
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_COLON,
    TOK_ERROR /* unexpected character */
} spdxc_tok_kind;

typedef struct spdxc_token {
    spdxc_tok_kind kind;
    const char *text; /* IDENT: start in the input */
    size_t len;       /* IDENT: length; other tokens: 1 (EOF: 0) */
    size_t offset;    /* byte offset of the token */
    int space_before; /* nonzero when whitespace preceded the token */
} spdxc_token;

typedef struct spdxc_parser {
    const char *input;
    size_t len;
    size_t pos;
    spdxc_token cur;
    spdxc_allocator alloc;
    spdxc_expr *expr;
    spdxc_parse_error *err;
    spdxc_error err_code;
    int failed;
    int depth;
} spdxc_parser;

static int spdxc_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void spdxc_parser_fail(spdxc_parser *p, spdxc_error code,
                              size_t offset, const char *msg) {
    if (p->failed) {
        return; /* keep the first error */
    }
    p->failed = 1;
    p->err_code = code;
    if (p->err != NULL) {
        p->err->code = code;
        p->err->offset = offset;
        snprintf(p->err->message, sizeof(p->err->message), "%s", msg);
    }
}

/* Fail with "prefix 'id...'" where id is a non-NUL-terminated slice. */
static void spdxc_parser_fail_id(spdxc_parser *p, spdxc_error code,
                                 size_t offset, const char *prefix,
                                 const char *id, size_t id_len) {
    char buf[160];
    size_t n = id_len > 32 ? 32 : id_len;
    snprintf(buf, sizeof(buf), "%s '%.*s'%s", prefix, (int)n, id,
             id_len > 32 ? "..." : "");
    spdxc_parser_fail(p, code, offset, buf);
}

static void spdxc_next_token(spdxc_parser *p) {
    size_t start;
    int space = 0;
    char c;
    while (p->pos < p->len && spdxc_is_space(p->input[p->pos])) {
        p->pos++;
        space = 1;
    }
    start = p->pos;
    p->cur.offset = start;
    p->cur.space_before = space;
    p->cur.text = p->input + start;
    p->cur.len = 0;
    if (p->pos >= p->len) {
        p->cur.kind = TOK_EOF;
        return;
    }
    c = p->input[p->pos];
    if (spdxc_ascii_is_id_char((unsigned char)c)) {
        while (p->pos < p->len &&
               spdxc_ascii_is_id_char((unsigned char)p->input[p->pos])) {
            p->pos++;
        }
        p->cur.kind = TOK_IDENT;
        p->cur.len = p->pos - start;
        return;
    }
    p->cur.len = 1;
    switch (c) {
    case '+':
        p->cur.kind = TOK_PLUS;
        break;
    case '(':
        p->cur.kind = TOK_LPAREN;
        break;
    case ')':
        p->cur.kind = TOK_RPAREN;
        break;
    case ':':
        p->cur.kind = TOK_COLON;
        break;
    default:
        p->cur.kind = TOK_ERROR;
        break;
    }
    p->pos++;
}

static int spdxc_tok_is_op(spdxc_parser *p, const char *op) {
    size_t n = strlen(op);
    return p->cur.kind == TOK_IDENT && p->cur.len == n &&
           memcmp(p->cur.text, op, n) == 0;
}

static int spdxc_tok_has_prefix_ci(spdxc_parser *p, const char *prefix) {
    size_t n = strlen(prefix);
    return p->cur.kind == TOK_IDENT && p->cur.len >= n &&
           spdxc_ascii_strncasecmp(p->cur.text, prefix, n) == 0;
}

static struct spdxc_node *spdxc_parse_or(spdxc_parser *p);
static struct spdxc_node *spdxc_parse_and(spdxc_parser *p);
static struct spdxc_node *spdxc_parse_with(spdxc_parser *p);
static struct spdxc_node *spdxc_parse_simple(spdxc_parser *p);

static struct spdxc_node *spdxc_make_license(spdxc_parser *p,
                                             const spdxc_table_entry *e,
                                             size_t offset, int or_later,
                                             size_t plus_offset) {
    struct spdxc_node *node;
    char *display;
    size_t id_len;
    size_t dlen;
    node = spdxc_node_new(&p->alloc, SPDXC_NODE_LICENSE);
    if (node == NULL) {
        spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, offset, "out of memory");
        return NULL;
    }
    node->license_id = e->id;
    node->or_later = or_later;
    node->deprecated = (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
    id_len = strlen(e->id);
    dlen = id_len + (size_t)(or_later ? 1 : 0);
    display = (char *)spdxc_alloc(&p->alloc, dlen + 1);
    if (display == NULL) {
        spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, offset, "out of memory");
        spdxc_node_free(&p->alloc, node);
        return NULL;
    }
    memcpy(display, e->id, id_len);
    if (or_later) {
        display[id_len] = '+';
    }
    display[dlen] = '\0';
    node->display = display;
    if (node->deprecated) {
        spdxc_expr_add_diag(p->expr, SPDXC_DIAG_DEPRECATED_LICENSE, offset,
                            e->id);
    }
    if (or_later) {
        spdxc_expr_add_diag(p->expr, SPDXC_DIAG_DEPRECATED_PLUS,
                            plus_offset, e->id);
    }
    return node;
}

static struct spdxc_node *spdxc_make_licenseref(spdxc_parser *p,
                                                const char *doc,
                                                size_t doc_len,
                                                const char *ref,
                                                size_t ref_len) {
    struct spdxc_node *node;
    char *display;
    size_t dlen;
    node = spdxc_node_new(&p->alloc, SPDXC_NODE_LICENSEREF);
    if (node == NULL) {
        spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, p->cur.offset,
                          "out of memory");
        return NULL;
    }
    if (doc != NULL) {
        node->doc_ref = spdxc_alloc_copy(&p->alloc, doc, doc_len);
        if (node->doc_ref == NULL) {
            spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, p->cur.offset,
                              "out of memory");
            spdxc_node_free(&p->alloc, node);
            return NULL;
        }
    }
    node->ref = spdxc_alloc_copy(&p->alloc, ref, ref_len);
    if (node->ref == NULL) {
        spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, p->cur.offset,
                          "out of memory");
        spdxc_node_free(&p->alloc, node);
        return NULL;
    }
    /* Display: "LicenseRef-<ref>" or "DocumentRef-<doc>:LicenseRef-<ref>". */
    dlen = 11 + ref_len; /* "LicenseRef-" */
    if (doc != NULL) {
        dlen += 12 + doc_len + 1; /* "DocumentRef-" + doc + ":" */
    }
    display = (char *)spdxc_alloc(&p->alloc, dlen + 1);
    if (display == NULL) {
        spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, p->cur.offset,
                          "out of memory");
        spdxc_node_free(&p->alloc, node);
        return NULL;
    }
    display[0] = '\0';
    if (doc != NULL) {
        memcpy(display, "DocumentRef-", 12);
        memcpy(display + 12, doc, doc_len);
        display[12 + doc_len] = ':';
        display[12 + doc_len + 1] = '\0';
    }
    {
        size_t at = strlen(display);
        memcpy(display + at, "LicenseRef-", 11);
        memcpy(display + at + 11, ref, ref_len);
        display[at + 11 + ref_len] = '\0';
    }
    node->display = display;
    return node;
}

static struct spdxc_node *spdxc_parse_license(spdxc_parser *p) {
    const spdxc_table_entry *e;
    char *tmp;
    size_t offset = p->cur.offset;
    struct spdxc_node *node;
    int or_later = 0;
    size_t plus_offset = 0;
    tmp = spdxc_alloc_copy(&p->alloc, p->cur.text, p->cur.len);
    if (tmp == NULL) {
        spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, offset, "out of memory");
        return NULL;
    }
    e = spdxc_table_find_license(tmp);
    if (e == NULL) {
        spdxc_parser_fail_id(p, SPDXC_ERR_UNKNOWN_LICENSE, offset,
                             "unknown license id", p->cur.text, p->cur.len);
        spdxc_free(&p->alloc, tmp);
        return NULL;
    }
    spdxc_free(&p->alloc, tmp);
    spdxc_next_token(p);
    if (p->cur.kind == TOK_PLUS) {
        if (p->cur.space_before) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "whitespace before '+'");
            return NULL;
        }
        or_later = 1;
        plus_offset = p->cur.offset;
        spdxc_next_token(p);
    }
    node = spdxc_make_license(p, e, offset, or_later, plus_offset);
    return node;
}

static struct spdxc_node *spdxc_parse_simple(spdxc_parser *p) {
    char opbuf[160];
    if (p->failed) {
        return NULL;
    }
    if (p->cur.kind == TOK_LPAREN) {
        size_t open_off = p->cur.offset;
        struct spdxc_node *node;
        spdxc_next_token(p);
        if (p->depth >= SPDXC_MAX_DEPTH) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, open_off,
                              "maximum nesting depth exceeded");
            return NULL;
        }
        p->depth++;
        node = spdxc_parse_or(p);
        p->depth--;
        if (p->failed) {
            return NULL;
        }
        if (p->cur.kind != TOK_RPAREN) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "expected ')'");
            spdxc_node_free(&p->alloc, node);
            return NULL;
        }
        spdxc_next_token(p);
        return node;
    }
    if (p->cur.kind != TOK_IDENT) {
        if (p->cur.kind == TOK_ERROR) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "unexpected character");
        } else if (p->cur.kind == TOK_EOF) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "expected a license id, LicenseRef, or '('");
        } else {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "expected a license id, LicenseRef, or '('");
        }
        return NULL;
    }
    /* Operator words in operand position. */
    if (spdxc_tok_is_op(p, "AND") || spdxc_tok_is_op(p, "OR") ||
        spdxc_tok_is_op(p, "WITH")) {
        snprintf(opbuf, sizeof(opbuf), "unexpected operator '%.*s'",
                 (int)p->cur.len, p->cur.text);
        spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset, opbuf);
        return NULL;
    }
    if (spdxc_tok_has_prefix_ci(p, "LicenseRef-")) {
        const char *ref = p->cur.text + 11;
        size_t ref_len = p->cur.len - 11;
        struct spdxc_node *node;
        if (ref_len == 0) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "empty LicenseRef id");
            return NULL;
        }
        node = spdxc_make_licenseref(p, NULL, 0, ref, ref_len);
        if (!p->failed) {
            spdxc_next_token(p);
        }
        return node;
    }
    if (spdxc_tok_has_prefix_ci(p, "DocumentRef-")) {
        const char *doc = p->cur.text + 12;
        size_t doc_len = p->cur.len - 12;
        struct spdxc_node *node;
        if (doc_len == 0) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "empty DocumentRef id");
            return NULL;
        }
        spdxc_next_token(p);
        if (p->cur.kind != TOK_COLON) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "expected ':' after DocumentRef id");
            return NULL;
        }
        spdxc_next_token(p);
        if (p->cur.kind != TOK_IDENT ||
            !spdxc_tok_has_prefix_ci(p, "LicenseRef-")) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "expected LicenseRef after DocumentRef");
            return NULL;
        }
        if (p->cur.len - 11 == 0) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "empty LicenseRef id");
            return NULL;
        }
        node = spdxc_make_licenseref(p, doc, doc_len, p->cur.text + 11,
                                     p->cur.len - 11);
        if (!p->failed) {
            spdxc_next_token(p);
        }
        return node;
    }
    return spdxc_parse_license(p);
}

static struct spdxc_node *spdxc_parse_with(spdxc_parser *p) {
    struct spdxc_node *left = spdxc_parse_simple(p);
    if (p->failed) {
        return NULL;
    }
    if (spdxc_tok_is_op(p, "WITH")) {
        size_t exc_off;
        const spdxc_table_entry *e;
        char *tmp;
        struct spdxc_node *node;
        spdxc_next_token(p);
        if (p->cur.kind != TOK_IDENT || spdxc_tok_is_op(p, "AND") ||
            spdxc_tok_is_op(p, "OR") || spdxc_tok_is_op(p, "WITH")) {
            spdxc_parser_fail(p, SPDXC_ERR_SYNTAX, p->cur.offset,
                              "expected an exception id after 'WITH'");
            spdxc_node_free(&p->alloc, left);
            return NULL;
        }
        exc_off = p->cur.offset;
        tmp = spdxc_alloc_copy(&p->alloc, p->cur.text, p->cur.len);
        if (tmp == NULL) {
            spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, exc_off,
                              "out of memory");
            spdxc_node_free(&p->alloc, left);
            return NULL;
        }
        e = spdxc_table_find_exception(tmp);
        if (e == NULL) {
            spdxc_parser_fail_id(p, SPDXC_ERR_UNKNOWN_EXCEPTION, exc_off,
                                 "unknown exception id", p->cur.text,
                                 p->cur.len);
            spdxc_free(&p->alloc, tmp);
            spdxc_node_free(&p->alloc, left);
            return NULL;
        }
        spdxc_free(&p->alloc, tmp);
        node = spdxc_node_new(&p->alloc, SPDXC_NODE_WITH);
        if (node == NULL) {
            spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, exc_off,
                              "out of memory");
            spdxc_node_free(&p->alloc, left);
            return NULL;
        }
        node->left = left;
        node->exception_id = e->id;
        node->deprecated = (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
        if (node->deprecated) {
            spdxc_expr_add_diag(p->expr, SPDXC_DIAG_DEPRECATED_EXCEPTION,
                                exc_off, e->id);
        }
        spdxc_next_token(p);
        return node;
    }
    return left;
}

static struct spdxc_node *spdxc_parse_and(spdxc_parser *p) {
    struct spdxc_node *left = spdxc_parse_with(p);
    if (p->failed) {
        return NULL;
    }
    while (spdxc_tok_is_op(p, "AND")) {
        struct spdxc_node *right;
        struct spdxc_node *node;
        spdxc_next_token(p);
        right = spdxc_parse_with(p);
        if (p->failed) {
            spdxc_node_free(&p->alloc, left);
            return NULL;
        }
        node = spdxc_node_new(&p->alloc, SPDXC_NODE_AND);
        if (node == NULL) {
            spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, p->cur.offset,
                              "out of memory");
            spdxc_node_free(&p->alloc, left);
            spdxc_node_free(&p->alloc, right);
            return NULL;
        }
        node->left = left;
        node->right = right;
        left = node;
    }
    return left;
}

static struct spdxc_node *spdxc_parse_or(spdxc_parser *p) {
    struct spdxc_node *left = spdxc_parse_and(p);
    if (p->failed) {
        return NULL;
    }
    while (spdxc_tok_is_op(p, "OR")) {
        struct spdxc_node *right;
        struct spdxc_node *node;
        spdxc_next_token(p);
        right = spdxc_parse_and(p);
        if (p->failed) {
            spdxc_node_free(&p->alloc, left);
            return NULL;
        }
        node = spdxc_node_new(&p->alloc, SPDXC_NODE_OR);
        if (node == NULL) {
            spdxc_parser_fail(p, SPDXC_ERR_NOSPACE, p->cur.offset,
                              "out of memory");
            spdxc_node_free(&p->alloc, left);
            spdxc_node_free(&p->alloc, right);
            return NULL;
        }
        node->left = left;
        node->right = right;
        left = node;
    }
    return left;
}

spdxc_error spdxc_parse(const char *input, const spdxc_allocator *alloc,
                        spdxc_expr **out, spdxc_parse_error *err) {
    spdxc_allocator a;
    spdxc_expr *expr;
    spdxc_parser p;
    struct spdxc_node *root;
    const char *s;
    int all_ws = 1;

    if (input == NULL || out == NULL) {
        if (err != NULL) {
            err->code = SPDXC_ERR_INVALID;
            err->offset = 0;
            snprintf(err->message, sizeof(err->message),
                     "NULL input or output");
        }
        return SPDXC_ERR_INVALID;
    }
    *out = NULL;
    if (spdxc_alloc_init(&a, alloc) != 0) {
        if (err != NULL) {
            err->code = SPDXC_ERR_INVALID;
            err->offset = 0;
            snprintf(err->message, sizeof(err->message),
                     "invalid allocator: NULL function pointer");
        }
        return SPDXC_ERR_INVALID;
    }
    for (s = input; *s != '\0'; s++) {
        if (!spdxc_is_space(*s)) {
            all_ws = 0;
            break;
        }
    }
    if (all_ws) {
        if (err != NULL) {
            err->code = SPDXC_ERR_EMPTY;
            err->offset = 0;
            snprintf(err->message, sizeof(err->message),
                     "empty expression");
        }
        return SPDXC_ERR_EMPTY;
    }
    expr = (spdxc_expr *)spdxc_alloc(&a, sizeof(*expr));
    if (expr == NULL) {
        if (err != NULL) {
            err->code = SPDXC_ERR_NOSPACE;
            err->offset = 0;
            snprintf(err->message, sizeof(err->message), "out of memory");
        }
        return SPDXC_ERR_NOSPACE;
    }
    memset(expr, 0, sizeof(*expr));
    expr->alloc = a;

    p.input = input;
    p.len = strlen(input);
    p.pos = 0;
    p.alloc = a;
    p.expr = expr;
    p.err = err;
    p.err_code = SPDXC_OK;
    p.failed = 0;
    p.depth = 0;
    spdxc_next_token(&p);
    root = spdxc_parse_or(&p);
    if (!p.failed && p.cur.kind != TOK_EOF) {
        spdxc_parser_fail(&p, SPDXC_ERR_SYNTAX, p.cur.offset,
                          "unexpected trailing input");
    }
    if (p.failed) {
        /* The root is only attached to expr on success, so a failure
         * after a complete parse (trailing input) must free it here;
         * on a mid-parse failure root is NULL and the free is a
         * no-op. */
        spdxc_node_free(&p.alloc, root);
        spdxc_expr_free(expr);
        return p.err_code;
    }
    expr->root = root;
    *out = expr;
    if (err != NULL) {
        err->code = SPDXC_OK;
        err->offset = 0;
        err->message[0] = '\0';
    }
    return SPDXC_OK;
}
