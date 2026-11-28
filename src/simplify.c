/* spdxc boolean simplification and equivalence.
 *
 * SPDX has no NOT, so every expression is a monotone Boolean formula,
 * and the minimal DNF of a monotone function is unique. Simplification
 * converts the tree to DNF over atoms (a leaf license expression),
 * normalises it (sorted atoms, deduped terms, subsumed terms dropped),
 * and rebuilds a new tree from the result. Equivalence simplifies both
 * sides and compares their canonical serialisations.
 *
 * The distribution step is exponential in the worst case on pathological
 * nesting; realistic SPDX expressions are tiny, and the parser already
 * caps nesting depth at 64. */
#include "internal.h"

#include "spdxc/parse.h"
#include "spdxc/simplify.h"

#include <stdlib.h>
#include <string.h>

/* An atom is a leaf license expression: a license id (with optional "+"),
 * a LicenseRef, or such a leaf decorated with one exception (WITH).
 * A parenthesised WITH under another WITH chains through `base`.
 * license_id / exception_id / doc_ref / ref / display are borrowed
 * (tables or the source expression) and are never freed; `base` is
 * owned. Deprecated status is ignored: ids are already canonical at
 * parse time, so "mit" and "MIT" are the same atom. */
typedef struct spdxc_atom {
    spdxc_node_kind kind; /* LICENSE, LICENSEREF, or WITH */
    const char *license_id; /* LICENSE and WITH-base: borrowed canonical id */
    const char *exception_id; /* WITH: borrowed canonical id */
    const char *doc_ref; /* LICENSEREF: borrowed */
    const char *ref; /* LICENSEREF: borrowed */
    const char *display; /* LICENSE/LICENSEREF: borrowed canonical display */
    int or_later; /* LICENSE and WITH-base */
    int deprecated; /* LICENSE and WITH: table flag, for the rebuilt node */
    struct spdxc_atom *base; /* WITH: the decorated atom, owned */
} spdxc_atom;

/* A term is a conjunction: a sorted, deduped list of atoms. */
typedef struct spdxc_term {
    spdxc_atom **atoms;
    size_t count;
    size_t cap;
} spdxc_term;

/* A DNF is a disjunction: a list of terms. */
typedef struct spdxc_dnf {
    spdxc_term **terms;
    size_t count;
    size_t cap;
} spdxc_dnf;

static void spdxc_atom_free(const spdxc_allocator *a, spdxc_atom *atom) {
    if (atom == NULL) {
        return;
    }
    spdxc_atom_free(a, atom->base);
    spdxc_free(a, atom);
}

static spdxc_atom *spdxc_atom_clone(const spdxc_allocator *a,
                                    const spdxc_atom *src) {
    spdxc_atom *copy;
    if (src == NULL) {
        return NULL;
    }
    copy = (spdxc_atom *)spdxc_alloc(a, sizeof(*copy));
    if (copy == NULL) {
        return NULL;
    }
    *copy = *src; /* shallow: borrowed strings shared, base cloned below */
    copy->base = NULL;
    if (src->base != NULL) {
        copy->base = spdxc_atom_clone(a, src->base);
        if (copy->base == NULL) {
            spdxc_free(a, copy);
            return NULL;
        }
    }
    return copy;
}

/* Total order on atoms: kind first, then the fields that identify the
 * leaf (license id and "+" flag; doc-ref and ref; exception id and the
 * decorated atom, recursively). */
static int spdxc_atom_cmp(const spdxc_atom *a, const spdxc_atom *b) {
    int c;
    if (a->kind != b->kind) {
        return a->kind < b->kind ? -1 : 1;
    }
    switch (a->kind) {
    case SPDXC_NODE_LICENSE:
        c = strcmp(a->license_id, b->license_id);
        if (c != 0) {
            return c;
        }
        return (a->or_later > b->or_later) - (a->or_later < b->or_later);
    case SPDXC_NODE_LICENSEREF:
        c = strcmp(a->doc_ref != NULL ? a->doc_ref : "",
                   b->doc_ref != NULL ? b->doc_ref : "");
        if (c != 0) {
            return c;
        }
        return strcmp(a->ref, b->ref);
    case SPDXC_NODE_WITH:
        c = strcmp(a->exception_id, b->exception_id);
        if (c != 0) {
            return c;
        }
        return spdxc_atom_cmp(a->base, b->base);
    default:
        return 0;
    }
}

static int spdxc_atom_ptr_cmp(const void *pa, const void *pb) {
    const spdxc_atom *a = *(spdxc_atom *const *)pa;
    const spdxc_atom *b = *(spdxc_atom *const *)pb;
    return spdxc_atom_cmp(a, b);
}

static spdxc_atom *spdxc_atom_from_leaf(const spdxc_allocator *a,
                                        const struct spdxc_node *node) {
    spdxc_atom *atom = (spdxc_atom *)spdxc_alloc(a, sizeof(*atom));
    if (atom == NULL) {
        return NULL;
    }
    memset(atom, 0, sizeof(*atom));
    atom->kind = node->kind;
    if (node->kind == SPDXC_NODE_LICENSE) {
        atom->license_id = node->license_id;
        atom->or_later = node->or_later;
        atom->deprecated = node->deprecated;
        atom->display = node->display;
    } else { /* LICENSEREF */
        atom->doc_ref = node->doc_ref;
        atom->ref = node->ref;
        atom->display = node->display;
    }
    return atom;
}

/* Wrap an atom in a WITH: the exception decorates the whole atom. The
 * input atom is borrowed; the result owns a clone of it. */
static spdxc_atom *spdxc_atom_with(const spdxc_allocator *a,
                                   const spdxc_atom *atom,
                                   const char *exception_id) {
    spdxc_atom *w = (spdxc_atom *)spdxc_alloc(a, sizeof(*w));
    const spdxc_table_entry *e;
    if (w == NULL) {
        return NULL;
    }
    memset(w, 0, sizeof(*w));
    w->kind = SPDXC_NODE_WITH;
    w->exception_id = exception_id;
    e = spdxc_table_find_exception(exception_id);
    w->deprecated = e != NULL && (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
    w->base = spdxc_atom_clone(a, atom);
    if (w->base == NULL) {
        spdxc_free(a, w);
        return NULL;
    }
    return w;
}

static spdxc_term *spdxc_term_new(const spdxc_allocator *a) {
    spdxc_term *t = (spdxc_term *)spdxc_alloc(a, sizeof(*t));
    if (t == NULL) {
        return NULL;
    }
    t->atoms = NULL;
    t->count = 0;
    t->cap = 0;
    return t;
}

static void spdxc_term_free(const spdxc_allocator *a, spdxc_term *t) {
    size_t i;
    if (t == NULL) {
        return;
    }
    for (i = 0; i < t->count; i++) {
        spdxc_atom_free(a, t->atoms[i]);
    }
    spdxc_free(a, t->atoms);
    spdxc_free(a, t);
}

static int spdxc_term_push(const spdxc_allocator *a, spdxc_term *t,
                           spdxc_atom *atom) {
    if (t->count == t->cap) {
        size_t ncap = t->cap == 0 ? 4 : t->cap * 2;
        spdxc_atom **na =
            (spdxc_atom **)spdxc_realloc(a, t->atoms, ncap * sizeof(*na));
        if (na == NULL) {
            return -1;
        }
        t->atoms = na;
        t->cap = ncap;
    }
    t->atoms[t->count++] = atom;
    return 0;
}

/* Sort a term's atoms and drop duplicates (idempotence). */
static void spdxc_term_sort_dedupe(const spdxc_allocator *a,
                                   spdxc_term *t) {
    size_t w;
    size_t r;
    if (t->count < 2) {
        return;
    }
    qsort(t->atoms, t->count, sizeof(*t->atoms), spdxc_atom_ptr_cmp);
    w = 1;
    for (r = 1; r < t->count; r++) {
        if (spdxc_atom_cmp(t->atoms[r], t->atoms[w - 1]) == 0) {
            spdxc_atom_free(a, t->atoms[r]);
        } else {
            t->atoms[w++] = t->atoms[r];
        }
    }
    t->count = w;
}

static int spdxc_term_contains(const spdxc_term *t, const spdxc_atom *atom) {
    size_t i;
    for (i = 0; i < t->count; i++) {
        if (spdxc_atom_cmp(t->atoms[i], atom) == 0) {
            return 1;
        }
    }
    return 0;
}

/* Whether every atom of `sub` is also in `super`. */
static int spdxc_term_is_subset(const spdxc_term *sub,
                                const spdxc_term *super) {
    size_t i;
    if (sub->count > super->count) {
        return 0;
    }
    for (i = 0; i < sub->count; i++) {
        if (!spdxc_term_contains(super, sub->atoms[i])) {
            return 0;
        }
    }
    return 1;
}

/* Lexicographic order on sorted atom lists, shorter first on a prefix. */
static int spdxc_term_cmp(const spdxc_term *a, const spdxc_term *b) {
    size_t i;
    size_t n = a->count < b->count ? a->count : b->count;
    int c;
    for (i = 0; i < n; i++) {
        c = spdxc_atom_cmp(a->atoms[i], b->atoms[i]);
        if (c != 0) {
            return c;
        }
    }
    if (a->count == b->count) {
        return 0;
    }
    return a->count < b->count ? -1 : 1;
}

static int spdxc_term_ptr_cmp(const void *pa, const void *pb) {
    const spdxc_term *a = *(spdxc_term *const *)pa;
    const spdxc_term *b = *(spdxc_term *const *)pb;
    return spdxc_term_cmp(a, b);
}

/* Merge two terms (conjunction): the union of their atoms, sorted and
 * deduped. The inputs are borrowed; the result owns clones. */
static spdxc_term *spdxc_term_merge(const spdxc_allocator *a,
                                    const spdxc_term *x,
                                    const spdxc_term *y) {
    spdxc_term *m = spdxc_term_new(a);
    size_t i;
    if (m == NULL) {
        return NULL;
    }
    for (i = 0; i < x->count; i++) {
        spdxc_atom *c = spdxc_atom_clone(a, x->atoms[i]);
        if (c == NULL) {
            spdxc_term_free(a, m);
            return NULL;
        }
        if (spdxc_term_push(a, m, c) != 0) {
            spdxc_atom_free(a, c);
            spdxc_term_free(a, m);
            return NULL;
        }
    }
    for (i = 0; i < y->count; i++) {
        spdxc_atom *c = spdxc_atom_clone(a, y->atoms[i]);
        if (c == NULL) {
            spdxc_term_free(a, m);
            return NULL;
        }
        if (spdxc_term_push(a, m, c) != 0) {
            spdxc_atom_free(a, c);
            spdxc_term_free(a, m);
            return NULL;
        }
    }
    spdxc_term_sort_dedupe(a, m);
    return m;
}

static int spdxc_dnf_push_term(const spdxc_allocator *a, spdxc_dnf *d,
                               spdxc_term *t) {
    if (d->count == d->cap) {
        size_t ncap = d->cap == 0 ? 4 : d->cap * 2;
        spdxc_term **nt =
            (spdxc_term **)spdxc_realloc(a, d->terms, ncap * sizeof(*nt));
        if (nt == NULL) {
            return -1;
        }
        d->terms = nt;
        d->cap = ncap;
    }
    d->terms[d->count++] = t;
    return 0;
}

static void spdxc_dnf_free(const spdxc_allocator *a, spdxc_dnf *d) {
    size_t i;
    for (i = 0; i < d->count; i++) {
        spdxc_term_free(a, d->terms[i]);
    }
    spdxc_free(a, d->terms);
    d->terms = NULL;
    d->count = 0;
    d->cap = 0;
}

/* Convert a tree to DNF. On failure returns -1 and frees its own
 * temporaries; terms already appended to `out` stay owned by `out`, and
 * the caller frees `out`. */
static int spdxc_dnf_of(const spdxc_allocator *a,
                        const struct spdxc_node *node, spdxc_dnf *out) {
    switch (node->kind) {
    case SPDXC_NODE_LICENSE:
    case SPDXC_NODE_LICENSEREF: {
        spdxc_term *t = spdxc_term_new(a);
        spdxc_atom *atom;
        if (t == NULL) {
            return -1;
        }
        atom = spdxc_atom_from_leaf(a, node);
        if (atom == NULL) {
            spdxc_term_free(a, t);
            return -1;
        }
        if (spdxc_term_push(a, t, atom) != 0) {
            spdxc_atom_free(a, atom);
            spdxc_term_free(a, t);
            return -1;
        }
        if (spdxc_dnf_push_term(a, out, t) != 0) {
            spdxc_term_free(a, t);
            return -1;
        }
        return 0;
    }
    case SPDXC_NODE_WITH: {
        /* WITH distributes over AND and OR: decorate every atom of the
         * left operand's DNF with the exception. A WITH over a leaf is
         * one atom; a WITH over a compound is the distribution. */
        spdxc_dnf inner;
        size_t i;
        size_t j;
        inner.terms = NULL;
        inner.count = 0;
        inner.cap = 0;
        if (spdxc_dnf_of(a, node->left, &inner) != 0) {
            return -1;
        }
        for (i = 0; i < inner.count; i++) {
            for (j = 0; j < inner.terms[i]->count; j++) {
                spdxc_atom *w = spdxc_atom_with(
                    a, inner.terms[i]->atoms[j], node->exception_id);
                if (w == NULL) {
                    spdxc_dnf_free(a, &inner);
                    return -1;
                }
                spdxc_atom_free(a, inner.terms[i]->atoms[j]);
                inner.terms[i]->atoms[j] = w;
            }
        }
        for (i = 0; i < inner.count; i++) {
            if (spdxc_dnf_push_term(a, out, inner.terms[i]) != 0) {
                size_t k;
                for (k = i; k < inner.count; k++) {
                    spdxc_term_free(a, inner.terms[k]);
                }
                spdxc_free(a, inner.terms);
                return -1;
            }
        }
        spdxc_free(a, inner.terms);
        return 0;
    }
    case SPDXC_NODE_AND: {
        /* Cross product of the two DNFs: every pair of terms merges. */
        spdxc_dnf left;
        spdxc_dnf right;
        spdxc_dnf result;
        size_t i;
        size_t j;
        left.terms = NULL;
        left.count = 0;
        left.cap = 0;
        right.terms = NULL;
        right.count = 0;
        right.cap = 0;
        result.terms = NULL;
        result.count = 0;
        result.cap = 0;
        if (spdxc_dnf_of(a, node->left, &left) != 0) {
            return -1;
        }
        if (spdxc_dnf_of(a, node->right, &right) != 0) {
            spdxc_dnf_free(a, &left);
            return -1;
        }
        for (i = 0; i < left.count; i++) {
            for (j = 0; j < right.count; j++) {
                spdxc_term *m =
                    spdxc_term_merge(a, left.terms[i], right.terms[j]);
                if (m == NULL) {
                    spdxc_dnf_free(a, &left);
                    spdxc_dnf_free(a, &right);
                    spdxc_dnf_free(a, &result);
                    return -1;
                }
                if (spdxc_dnf_push_term(a, &result, m) != 0) {
                    spdxc_term_free(a, m);
                    spdxc_dnf_free(a, &left);
                    spdxc_dnf_free(a, &right);
                    spdxc_dnf_free(a, &result);
                    return -1;
                }
            }
        }
        spdxc_dnf_free(a, &left);
        spdxc_dnf_free(a, &right);
        for (i = 0; i < result.count; i++) {
            if (spdxc_dnf_push_term(a, out, result.terms[i]) != 0) {
                size_t k;
                for (k = i; k < result.count; k++) {
                    spdxc_term_free(a, result.terms[k]);
                }
                spdxc_free(a, result.terms);
                return -1;
            }
        }
        spdxc_free(a, result.terms);
        return 0;
    }
    case SPDXC_NODE_OR:
        /* Union: the left terms, then the right terms. */
        if (spdxc_dnf_of(a, node->left, out) != 0) {
            return -1;
        }
        if (spdxc_dnf_of(a, node->right, out) != 0) {
            return -1;
        }
        return 0;
    default:
        return -1;
    }
}

/* Normalise a DNF: sorted, deduped atoms in every term; sorted, deduped
 * terms; any term subsumed by another dropped. The result is the unique
 * minimal DNF of the formula. */
static void spdxc_dnf_normalize(const spdxc_allocator *a, spdxc_dnf *d) {
    size_t i;
    size_t j;
    size_t w;
    int changed;
    for (i = 0; i < d->count; i++) {
        spdxc_term_sort_dedupe(a, d->terms[i]);
    }
    if (d->count > 1) {
        qsort(d->terms, d->count, sizeof(*d->terms), spdxc_term_ptr_cmp);
        w = 1;
        for (j = 1; j < d->count; j++) {
            if (spdxc_term_cmp(d->terms[j], d->terms[w - 1]) == 0) {
                spdxc_term_free(a, d->terms[j]);
            } else {
                d->terms[w++] = d->terms[j];
            }
        }
        d->count = w;
    }
    /* Absorption, generalised: a term that contains another term is
     * implied by it (S OR T == S when S is a subset of T), so drop it.
     * Repeat until no term subsumes another; the swap disturbs term
     * order, so sort again at the end. */
    changed = 1;
    while (changed) {
        changed = 0;
        for (i = 0; i < d->count && !changed; i++) {
            for (j = 0; j < d->count; j++) {
                if (i == j) {
                    continue;
                }
                if (spdxc_term_is_subset(d->terms[i], d->terms[j])) {
                    spdxc_term_free(a, d->terms[j]);
                    d->terms[j] = d->terms[d->count - 1];
                    d->count--;
                    changed = 1;
                    break;
                }
            }
        }
    }
    if (d->count > 1) {
        qsort(d->terms, d->count, sizeof(*d->terms), spdxc_term_ptr_cmp);
    }
}

/* Rebuild a tree node from an atom. The display string is copied from
 * the source leaf, so rebuilt leaves render exactly as parsed ones. */
static struct spdxc_node *spdxc_atom_to_node(const spdxc_allocator *a,
                                            const spdxc_atom *atom) {
    struct spdxc_node *node;
    switch (atom->kind) {
    case SPDXC_NODE_LICENSE:
        node = spdxc_node_new(a, SPDXC_NODE_LICENSE);
        if (node == NULL) {
            return NULL;
        }
        node->license_id = atom->license_id;
        node->or_later = atom->or_later;
        node->deprecated = atom->deprecated;
        node->display =
            spdxc_alloc_copy(a, atom->display, strlen(atom->display));
        if (node->display == NULL) {
            spdxc_node_free(a, node);
            return NULL;
        }
        return node;
    case SPDXC_NODE_LICENSEREF:
        node = spdxc_node_new(a, SPDXC_NODE_LICENSEREF);
        if (node == NULL) {
            return NULL;
        }
        if (atom->doc_ref != NULL) {
            node->doc_ref =
                spdxc_alloc_copy(a, atom->doc_ref, strlen(atom->doc_ref));
            if (node->doc_ref == NULL) {
                spdxc_node_free(a, node);
                return NULL;
            }
        }
        node->ref = spdxc_alloc_copy(a, atom->ref, strlen(atom->ref));
        if (node->ref == NULL) {
            spdxc_node_free(a, node);
            return NULL;
        }
        node->display =
            spdxc_alloc_copy(a, atom->display, strlen(atom->display));
        if (node->display == NULL) {
            spdxc_node_free(a, node);
            return NULL;
        }
        return node;
    case SPDXC_NODE_WITH: {
        struct spdxc_node *left;
        node = spdxc_node_new(a, SPDXC_NODE_WITH);
        if (node == NULL) {
            return NULL;
        }
        left = spdxc_atom_to_node(a, atom->base);
        if (left == NULL) {
            spdxc_node_free(a, node);
            return NULL;
        }
        node->left = left;
        node->exception_id = atom->exception_id;
        node->deprecated = atom->deprecated;
        return node;
    }
    default:
        return NULL;
    }
}

/* Rebuild a term as a left-nested AND chain (one atom: the atom alone). */
static struct spdxc_node *spdxc_term_to_node(const spdxc_allocator *a,
                                            const spdxc_term *t) {
    struct spdxc_node *left = NULL;
    size_t i;
    for (i = 0; i < t->count; i++) {
        struct spdxc_node *atom_node = spdxc_atom_to_node(a, t->atoms[i]);
        struct spdxc_node *and_node;
        if (atom_node == NULL) {
            spdxc_node_free(a, left);
            return NULL;
        }
        if (left == NULL) {
            left = atom_node;
            continue;
        }
        and_node = spdxc_node_new(a, SPDXC_NODE_AND);
        if (and_node == NULL) {
            spdxc_node_free(a, atom_node);
            spdxc_node_free(a, left);
            return NULL;
        }
        and_node->left = left;
        and_node->right = atom_node;
        left = and_node;
    }
    return left;
}

/* Rebuild a DNF as a left-nested OR chain of its terms. */
static struct spdxc_node *spdxc_dnf_to_node(const spdxc_allocator *a,
                                           const spdxc_dnf *d) {
    struct spdxc_node *left = NULL;
    size_t i;
    for (i = 0; i < d->count; i++) {
        struct spdxc_node *term_node = spdxc_term_to_node(a, d->terms[i]);
        struct spdxc_node *or_node;
        if (term_node == NULL) {
            spdxc_node_free(a, left);
            return NULL;
        }
        if (left == NULL) {
            left = term_node;
            continue;
        }
        or_node = spdxc_node_new(a, SPDXC_NODE_OR);
        if (or_node == NULL) {
            spdxc_node_free(a, term_node);
            spdxc_node_free(a, left);
            return NULL;
        }
        or_node->left = left;
        or_node->right = term_node;
        left = or_node;
    }
    return left;
}

spdxc_expr *spdxc_expr_simplify(const spdxc_expr *expr,
                                const spdxc_allocator *alloc) {
    spdxc_allocator a;
    spdxc_dnf dnf;
    struct spdxc_node *root;
    spdxc_expr *out;
    if (expr == NULL || expr->root == NULL) {
        return NULL;
    }
    if (spdxc_alloc_init(&a, alloc) != 0) {
        return NULL;
    }
    dnf.terms = NULL;
    dnf.count = 0;
    dnf.cap = 0;
    if (spdxc_dnf_of(&a, expr->root, &dnf) != 0) {
        spdxc_dnf_free(&a, &dnf);
        return NULL;
    }
    spdxc_dnf_normalize(&a, &dnf);
    root = spdxc_dnf_to_node(&a, &dnf);
    spdxc_dnf_free(&a, &dnf);
    if (root == NULL) {
        return NULL;
    }
    out = (spdxc_expr *)spdxc_alloc(&a, sizeof(*out));
    if (out == NULL) {
        spdxc_node_free(&a, root);
        return NULL;
    }
    out->root = root;
    out->alloc = a;
    out->diags = NULL;
    out->diag_count = 0;
    out->diag_cap = 0;
    return out;
}

int spdxc_expr_equivalent(const spdxc_expr *a, const spdxc_expr *b) {
    spdxc_expr *sa;
    spdxc_expr *sb;
    char *stra;
    char *strb;
    int eq;
    if (a == NULL || b == NULL) {
        return 0;
    }
    sa = spdxc_expr_simplify(a, NULL);
    if (sa == NULL) {
        return 0;
    }
    sb = spdxc_expr_simplify(b, NULL);
    if (sb == NULL) {
        spdxc_expr_free(sa);
        return 0;
    }
    stra = spdxc_expr_to_string(sa, NULL);
    strb = spdxc_expr_to_string(sb, NULL);
    eq = stra != NULL && strb != NULL && strcmp(stra, strb) == 0;
    free(stra);
    free(strb);
    spdxc_expr_free(sa);
    spdxc_expr_free(sb);
    return eq;
}
