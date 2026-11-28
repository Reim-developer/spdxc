/* spdxc easy layer implementation: one-shot evaluation and policy
 * presets. The macros (SPDXC_TRY, SPDXC_ID_LIST) live entirely in
 * include/spdxc/easy.h and need no code here. */
#include "spdxc/easy.h"

#include <stdio.h> /* snprintf */

#include "spdxc/error.h"
#include "spdxc/parse.h"
#include "spdxc/policy.h"

static const spdxc_policy spdxc_preset_osi_only = { .allow_osi = 1 };
static const spdxc_policy spdxc_preset_fsf_libre_only = { .allow_fsf = 1 };
static const spdxc_policy spdxc_preset_osi_and_fsf_libre = {
    .allow_osi = 1, .allow_fsf = 1
};

const spdxc_policy *spdxc_policy_osi_only(void) {
    return &spdxc_preset_osi_only;
}

const spdxc_policy *spdxc_policy_fsf_libre_only(void) {
    return &spdxc_preset_fsf_libre_only;
}

const spdxc_policy *spdxc_policy_osi_and_fsf_libre(void) {
    return &spdxc_preset_osi_and_fsf_libre;
}

spdxc_verdict spdxc_eval(const char *input, const spdxc_policy *policy,
                         const spdxc_allocator *alloc) {
    spdxc_verdict verdict;
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    spdxc_error rc;
    const char *first = NULL;
    size_t n;

    verdict.ok = 0;
    verdict.error = SPDXC_OK;
    verdict.offset = 0;
    verdict.message[0] = '\0';
    verdict.first_violation[0] = '\0';

    if (input == NULL) {
        verdict.error = SPDXC_ERR_INVALID;
        snprintf(verdict.message, sizeof(verdict.message), "%s",
                 spdxc_strerror(SPDXC_ERR_INVALID));
        return verdict;
    }

    rc = spdxc_parse(input, alloc, &expr, &err);
    if (rc != SPDXC_OK) {
        verdict.error = rc;
        verdict.offset = err.offset;
        snprintf(verdict.message, sizeof(verdict.message), "%s",
                 err.message);
        return verdict;
    }
    if (spdxc_policy_eval(expr, policy)) {
        verdict.ok = 1;
    } else {
        /* First violating id, copied before the expression is freed.
         * A collection failure ((size_t)-1) leaves first_violation
         * empty; the violation itself is still reported. */
        n = spdxc_policy_violating_licenses(expr, policy, &first, 1);
        if (n != (size_t)-1 && n > 0 && first != NULL) {
            snprintf(verdict.first_violation,
                     sizeof(verdict.first_violation), "%s", first);
        }
    }
    spdxc_expr_free(expr);
    return verdict;
}
