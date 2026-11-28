/* spdxc policy evaluation: does an expression satisfy an allow/deny
 * license policy? */
#ifndef SPDXC_POLICY_H
#define SPDXC_POLICY_H

#include "spdxc/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Evaluate whether expr satisfies policy. Returns 1 when it satisfies,
 * 0 when it does not. expr must be non-NULL (NULL returns 0); a NULL
 * policy is treated as "allow all", including LicenseRef nodes.
 *
 * Semantics (see docs/api.md for the full rules):
 * - LICENSE node: satisfies when its id is on the allowlist (or there is
 *   no allowlist) and not on the denylist. A "+" (or-later) node is
 *   evaluated on its base id. The property predicates further restrict
 *   the allow side (allow_osi: must be OSI-approved; allow_fsf: must be
 *   FSF-libre — FSF-UNKNOWN does not match) and the deny side
 *   (deny_osi: OSI-approved nodes fail; deny_fsf: FSF-libre nodes
 *   fail). LicenseRef nodes are unaffected by the property predicates.
 * - LICENSEREF node: satisfies only when policy->allow_licenseref is
 *   nonzero.
 * - WITH node: satisfies exactly when its license side satisfies; the
 *   exception itself does not affect the verdict.
 * - AND node: both sides must satisfy. OR node: at least one side must
 *   satisfy. */
int spdxc_policy_eval(const spdxc_expr *expr, const spdxc_policy *policy);

/* Collect the distinct license ids (and LicenseRef display strings) in
 * expr that do NOT satisfy policy, in first-seen order. out is filled
 * with borrowed pointers (valid until expr is freed); cap is the capacity
 * of out. Returns the total number of violating ids, which may exceed cap
 * (call with out == NULL and cap == 0 to count). Returns 0 when the
 * expression satisfies the policy, and (size_t)-1 on allocation failure. */
size_t spdxc_policy_violating_licenses(const spdxc_expr *expr,
                                       const spdxc_policy *policy,
                                       const char **out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_POLICY_H */
