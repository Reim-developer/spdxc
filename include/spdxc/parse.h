/* spdxc parsing: expression strings to expression trees, tree accessors,
 * canonical serialisation, diagnostics, and license-table queries. */
#ifndef SPDXC_PARSE_H
#define SPDXC_PARSE_H

#include "spdxc/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Parse an SPDX license expression (SPDX spec Annex D, v2.3.1) into an
 * expression tree.
 *
 * input must be a NUL-terminated string. alloc may be NULL for the heap
 * default. On success returns SPDXC_OK and sets *out to a new expression
 * owned by the caller (free with spdxc_expr_free()). On failure returns
 * the error code, sets *out to NULL, and fills err when err is non-NULL
 * (code, byte offset, message).
 *
 * Deprecated license ids, deprecated exception ids and the "+" suffix are
 * warnings, not errors: parsing succeeds and the warnings are available
 * via spdxc_expr_diag_count()/spdxc_expr_diag().
 *
 * Grammar (precedence, tightest first): "+" suffix, WITH, AND, OR.
 * Operators AND/OR/WITH are case-sensitive (uppercase only). License ids
 * and exception ids are matched case-insensitively and stored in canonical
 * case. A WITH left operand is a simple expression (a license id with
 * optional "+", a LicenseRef, or a parenthesised expression). */
spdxc_error spdxc_parse(const char *input, const spdxc_allocator *alloc,
                        spdxc_expr **out, spdxc_parse_error *err);

/* Free an expression parsed by spdxc_parse(), including its tree and
 * diagnostics. NULL is a no-op. */
void spdxc_expr_free(spdxc_expr *expr);

/* Root node of the tree. The returned node is borrowed from expr and is
 * valid until expr is freed. Never NULL for a parsed expression. */
const spdxc_node *spdxc_expr_root(const spdxc_expr *expr);

/* Node accessors. Each returns NULL when the node is of a kind that does
 * not carry the queried value (or the argument is NULL). */
spdxc_node_kind spdxc_node_get_kind(const spdxc_node *node);
const spdxc_node *spdxc_node_left(const spdxc_node *node);
const spdxc_node *spdxc_node_right(const spdxc_node *node);
/* LICENSE: canonical license id, e.g. "MIT". */
const char *spdxc_node_license_id(const spdxc_node *node);
/* LICENSE: nonzero when the deprecated "+" (or-later) suffix was used. */
int spdxc_node_or_later(const spdxc_node *node);
/* WITH: canonical exception id, e.g. "Classpath-exception-2.0". */
const char *spdxc_node_exception_id(const spdxc_node *node);
/* LICENSEREF: DocumentRef idstring, or NULL when there is none. */
const char *spdxc_node_doc_ref(const spdxc_node *node);
/* LICENSEREF: the idstring after "LicenseRef-". */
const char *spdxc_node_ref(const spdxc_node *node);
/* Canonical display string of a leaf node (LICENSE or LICENSEREF), e.g.
 * "MIT", "GPL-2.0+", "LicenseRef-Proprietary",
 * "DocumentRef-doc:LicenseRef-X". Borrowed from the node; NULL for
 * WITH/AND/OR nodes. */
const char *spdxc_node_display(const spdxc_node *node);

/* Render the expression in canonical form: canonical ids, minimal
 * parentheses (AND binds tighter than OR, WITH tightest), "+" preserved.
 * Returns a NUL-terminated string allocated with alloc (NULL for the heap
 * default); free it with alloc->free (or free() for the default).
 * Returns NULL on allocation failure. */
char *spdxc_expr_to_string(const spdxc_expr *expr,
                           const spdxc_allocator *alloc);

/* Diagnostics (warnings) attached to the parsed expression, in source
 * order. spdxc_expr_diag() returns NULL for an out-of-range index. */
size_t spdxc_expr_diag_count(const spdxc_expr *expr);
const spdxc_diag *spdxc_expr_diag(const spdxc_expr *expr, size_t index);

/* License-table queries. id is matched case-insensitively against the
 * canonical SPDX ids. All return 1 for yes, 0 for no (including NULL). */
int spdxc_is_license(const char *id);
int spdxc_is_deprecated_license(const char *id);
int spdxc_is_exception(const char *id);
int spdxc_is_deprecated_exception(const char *id);

/* Table enumeration. spdxc_license_id_at() and spdxc_exception_id_at()
 * return NULL for an out-of-range index. Ids are in canonical case,
 * sorted case-insensitively. */
size_t spdxc_license_count(void);
const char *spdxc_license_id_at(size_t index);
size_t spdxc_exception_count(void);
const char *spdxc_exception_id_at(size_t index);

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_PARSE_H */
