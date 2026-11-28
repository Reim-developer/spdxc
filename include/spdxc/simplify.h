/* spdxc boolean simplification and equivalence: minimal DNF over atoms. */
#ifndef SPDXC_SIMPLIFY_H
#define SPDXC_SIMPLIFY_H

#include "spdxc/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Simplify an expression to its minimal disjunctive normal form (DNF).
 *
 * SPDX has no NOT, so every expression is a monotone Boolean formula, and
 * the minimal DNF of a monotone function is unique. The simplified form
 * therefore is canonical: two expressions are equivalent exactly when
 * their simplified forms are identical.
 *
 * expr must be a parsed expression; alloc may be NULL for the heap
 * default. Returns a NEW expression owned by the caller (free with
 * spdxc_expr_free()); the input is untouched. Returns NULL on allocation
 * failure, on a NULL input, or on an invalid allocator.
 *
 * Diagnostics are NOT carried over: the simplified expression has no
 * warnings attached (a deprecated id in the input stays a deprecated id
 * in the output, it is simply not re-reported). Use the diagnostics of
 * the parsed input.
 *
 * Simplification laws applied: flattening of nested AND/OR
 * (associativity), canonical child order (commutativity), dedupe of
 * identical children (idempotence), absorption (A OR (A AND B) -> A,
 * A AND (A OR B) -> A), distribution of AND over OR to reach DNF, and
 * removal of any term subsumed by another term.
 *
 * The distribution step is exponential in the worst case on pathological
 * nesting (each AND of two n-term DNFs yields up to n^2 terms); realistic
 * SPDX expressions are tiny, and the parser already caps nesting depth at
 * 64. There is no size cap in v0.2.0 beyond allocation failure, which
 * returns NULL. */
spdxc_expr *spdxc_expr_simplify(const spdxc_expr *expr,
                                const spdxc_allocator *alloc);

/* Whether two expressions denote the same Boolean function: 1 when
 * equivalent, 0 otherwise. Implemented by simplifying both sides and
 * comparing their canonical forms, so it covers every law above
 * (commutativity, associativity, idempotence, absorption,
 * distributivity). A NULL argument returns 0, as does an allocation
 * failure while simplifying. */
int spdxc_expr_equivalent(const spdxc_expr *a, const spdxc_expr *b);

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_SIMPLIFY_H */
