/* spdxc expression nodes: allocation, accessors, freeing, canonical
 * serialisation, diagnostics, and license-table queries. */
#include "internal.h"

#include "spdxc/parse.h"
#include "spdxc/version.h"

#include <stdio.h>
#include <string.h>

struct spdxc_node *spdxc_node_new(const spdxc_allocator *a,
                                  spdxc_node_kind kind) {
    struct spdxc_node *node =
        (struct spdxc_node *)spdxc_alloc(a, sizeof(*node));
    if (node == NULL) {
        return NULL;
    }
    memset(node, 0, sizeof(*node));
    node->kind = kind;
    return node;
}

void spdxc_node_free(const spdxc_allocator *a, struct spdxc_node *node) {
    if (node == NULL) {
        return;
    }
    spdxc_node_free(a, node->left);
    spdxc_node_free(a, node->right);
    spdxc_free(a, (void *)node->doc_ref);
    spdxc_free(a, (void *)node->ref);
    spdxc_free(a, (void *)node->display);
    spdxc_free(a, node);
}

void spdxc_expr_free(spdxc_expr *expr) {
    spdxc_allocator alloc;
    if (expr == NULL) {
        return;
    }
    alloc = expr->alloc;
    spdxc_node_free(&alloc, expr->root);
    spdxc_free(&alloc, expr->diags);
    spdxc_free(&alloc, expr);
}

const spdxc_node *spdxc_expr_root(const spdxc_expr *expr) {
    if (expr == NULL) {
        return NULL;
    }
    return expr->root;
}

spdxc_node_kind spdxc_node_get_kind(const spdxc_node *node) {
    if (node == NULL) {
        return SPDXC_NODE_LICENSE;
    }
    return node->kind;
}

const spdxc_node *spdxc_node_left(const spdxc_node *node) {
    if (node == NULL) {
        return NULL;
    }
    return node->left;
}

const spdxc_node *spdxc_node_right(const spdxc_node *node) {
    if (node == NULL) {
        return NULL;
    }
    return node->right;
}

const char *spdxc_node_license_id(const spdxc_node *node) {
    if (node == NULL || node->kind != SPDXC_NODE_LICENSE) {
        return NULL;
    }
    return node->license_id;
}

int spdxc_node_or_later(const spdxc_node *node) {
    if (node == NULL || node->kind != SPDXC_NODE_LICENSE) {
        return 0;
    }
    return node->or_later;
}

const char *spdxc_node_exception_id(const spdxc_node *node) {
    if (node == NULL || node->kind != SPDXC_NODE_WITH) {
        return NULL;
    }
    return node->exception_id;
}

const char *spdxc_node_doc_ref(const spdxc_node *node) {
    if (node == NULL || node->kind != SPDXC_NODE_LICENSEREF) {
        return NULL;
    }
    return node->doc_ref;
}

const char *spdxc_node_ref(const spdxc_node *node) {
    if (node == NULL || node->kind != SPDXC_NODE_LICENSEREF) {
        return NULL;
    }
    return node->ref;
}

const char *spdxc_node_display(const spdxc_node *node) {
    if (node == NULL) {
        return NULL;
    }
    if (node->kind != SPDXC_NODE_LICENSE &&
        node->kind != SPDXC_NODE_LICENSEREF) {
        return NULL;
    }
    return node->display;
}

size_t spdxc_expr_diag_count(const spdxc_expr *expr) {
    if (expr == NULL) {
        return 0;
    }
    return expr->diag_count;
}

const spdxc_diag *spdxc_expr_diag(const spdxc_expr *expr, size_t index) {
    if (expr == NULL || index >= expr->diag_count) {
        return NULL;
    }
    return &expr->diags[index];
}

int spdxc_expr_add_diag(spdxc_expr *expr, spdxc_diag_kind kind,
                        size_t offset, const char *id) {
    spdxc_diag *d;
    if (expr == NULL) {
        return -1;
    }
    if (expr->diag_count == expr->diag_cap) {
        size_t ncap = expr->diag_cap == 0 ? 4 : expr->diag_cap * 2;
        spdxc_diag *nd = (spdxc_diag *)spdxc_realloc(
            &expr->alloc, expr->diags, ncap * sizeof(*nd));
        if (nd == NULL) {
            return -1;
        }
        expr->diags = nd;
        expr->diag_cap = ncap;
    }
    d = &expr->diags[expr->diag_count];
    d->kind = kind;
    d->offset = offset;
    switch (kind) {
    case SPDXC_DIAG_DEPRECATED_LICENSE:
        snprintf(d->message, sizeof(d->message),
                 "deprecated license id '%.32s'", id != NULL ? id : "");
        break;
    case SPDXC_DIAG_DEPRECATED_EXCEPTION:
        snprintf(d->message, sizeof(d->message),
                 "deprecated exception id '%.32s'", id != NULL ? id : "");
        break;
    case SPDXC_DIAG_DEPRECATED_PLUS:
        snprintf(d->message, sizeof(d->message),
                 "deprecated '+' (or-later) suffix on '%.32s'",
                 id != NULL ? id : "");
        break;
    default:
        snprintf(d->message, sizeof(d->message), "warning");
        break;
    }
    expr->diag_count++;
    return 0;
}

/* Canonical serialisation. */

typedef struct spdxc_buf {
    char *data;
    size_t len;
    size_t cap;
    const spdxc_allocator *alloc;
    int oom;
} spdxc_buf;

static int spdxc_buf_reserve(spdxc_buf *b, size_t extra) {
    size_t ncap;
    char *nd;
    if (b->oom) {
        return -1;
    }
    if (b->len + extra + 1 <= b->cap) {
        return 0;
    }
    ncap = b->cap == 0 ? 64 : b->cap;
    while (ncap < b->len + extra + 1) {
        ncap *= 2;
    }
    nd = (char *)spdxc_realloc(b->alloc, b->data, ncap);
    if (nd == NULL) {
        b->oom = 1;
        return -1;
    }
    b->data = nd;
    b->cap = ncap;
    return 0;
}

static int spdxc_buf_putc(spdxc_buf *b, char c) {
    if (spdxc_buf_reserve(b, 1) != 0) {
        return -1;
    }
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
    return 0;
}

static int spdxc_buf_puts(spdxc_buf *b, const char *s) {
    size_t n;
    if (s == NULL) {
        return 0;
    }
    n = strlen(s);
    if (spdxc_buf_reserve(b, n) != 0) {
        return -1;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 0;
}

static int spdxc_node_prec(spdxc_node_kind kind) {
    switch (kind) {
    case SPDXC_NODE_OR:
        return 1;
    case SPDXC_NODE_AND:
        return 2;
    case SPDXC_NODE_WITH:
        return 3;
    case SPDXC_NODE_LICENSE:
    case SPDXC_NODE_LICENSEREF:
    default:
        return 4;
    }
}

static int spdxc_render(const struct spdxc_node *node, int ctx_prec,
                        spdxc_buf *b) {
    int prec;
    int need_parens;
    if (node == NULL) {
        return 0;
    }
    prec = spdxc_node_prec(node->kind);
    need_parens = prec < ctx_prec;
    if (need_parens && spdxc_buf_putc(b, '(') != 0) {
        return -1;
    }
    switch (node->kind) {
    case SPDXC_NODE_LICENSE:
        if (spdxc_buf_puts(b, node->license_id) != 0) {
            return -1;
        }
        if (node->or_later && spdxc_buf_putc(b, '+') != 0) {
            return -1;
        }
        break;
    case SPDXC_NODE_LICENSEREF:
        if (spdxc_buf_puts(b, node->display) != 0) {
            return -1;
        }
        break;
    case SPDXC_NODE_WITH:
        if (spdxc_render(node->left, 3, b) != 0) {
            return -1;
        }
        if (spdxc_buf_puts(b, " WITH ") != 0) {
            return -1;
        }
        if (spdxc_buf_puts(b, node->exception_id) != 0) {
            return -1;
        }
        break;
    case SPDXC_NODE_AND:
        if (spdxc_render(node->left, 2, b) != 0) {
            return -1;
        }
        if (spdxc_buf_puts(b, " AND ") != 0) {
            return -1;
        }
        if (spdxc_render(node->right, 2, b) != 0) {
            return -1;
        }
        break;
    case SPDXC_NODE_OR:
        if (spdxc_render(node->left, 1, b) != 0) {
            return -1;
        }
        if (spdxc_buf_puts(b, " OR ") != 0) {
            return -1;
        }
        if (spdxc_render(node->right, 1, b) != 0) {
            return -1;
        }
        break;
    default:
        break;
    }
    if (need_parens && spdxc_buf_putc(b, ')') != 0) {
        return -1;
    }
    return 0;
}

char *spdxc_expr_to_string(const spdxc_expr *expr,
                           const spdxc_allocator *alloc) {
    spdxc_allocator a;
    spdxc_buf b;
    if (expr == NULL || expr->root == NULL) {
        return NULL;
    }
    if (spdxc_alloc_init(&a, alloc) != 0) {
        return NULL;
    }
    b.data = NULL;
    b.len = 0;
    b.cap = 0;
    b.alloc = &a;
    b.oom = 0;
    if (spdxc_buf_putc(&b, '\0') != 0) {
        spdxc_free(&a, b.data);
        return NULL;
    }
    b.len = 0;
    if (spdxc_render(expr->root, 0, &b) != 0) {
        spdxc_free(&a, b.data);
        return NULL;
    }
    return b.data;
}

/* Table queries. */

const char *spdxc_license_list_version(void) {
    return spdxc_license_list_version_text;
}

int spdxc_is_license(const char *id) {
    return spdxc_table_find_license(id) != NULL;
}

int spdxc_is_deprecated_license(const char *id) {
    const spdxc_table_entry *e = spdxc_table_find_license(id);
    if (e == NULL) {
        return 0;
    }
    return (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
}

int spdxc_is_exception(const char *id) {
    return spdxc_table_find_exception(id) != NULL;
}

int spdxc_is_deprecated_exception(const char *id) {
    const spdxc_table_entry *e = spdxc_table_find_exception(id);
    if (e == NULL) {
        return 0;
    }
    return (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
}

size_t spdxc_license_count(void) {
    return spdxc_license_table_count;
}

const char *spdxc_license_id_at(size_t index) {
    if (index >= spdxc_license_table_count) {
        return NULL;
    }
    return spdxc_license_table[index].id;
}

size_t spdxc_exception_count(void) {
    return spdxc_exception_table_count;
}

const char *spdxc_exception_id_at(size_t index) {
    if (index >= spdxc_exception_table_count) {
        return NULL;
    }
    return spdxc_exception_table[index].id;
}
