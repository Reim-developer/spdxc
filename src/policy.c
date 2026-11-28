/* spdxc policy evaluation. */
#include "internal.h"

#include "spdxc/policy.h"

#include <string.h>

static const spdxc_policy spdxc_policy_allow_all = {
    .allow = NULL,
    .deny = NULL,
    .allow_licenseref = 1,
    .allow_osi = 0,
    .allow_fsf = 0,
    .deny_osi = 0,
    .deny_fsf = 0
};

static int spdxc_list_contains(const char *const *list, const char *id) {
    size_t i;
    if (list == NULL || id == NULL) {
        return 0;
    }
    for (i = 0; list[i] != NULL; i++) {
        if (spdxc_ascii_strcasecmp(list[i], id) == 0) {
            return 1;
        }
    }
    return 0;
}

static int spdxc_leaf_satisfies(const struct spdxc_node *node,
                                const spdxc_policy *policy) {
    if (node->kind == SPDXC_NODE_LICENSE) {
        const char *id = node->license_id;
        const spdxc_table_entry *e;
        if (policy->allow != NULL &&
            !spdxc_list_contains(policy->allow, id)) {
            return 0;
        }
        if (policy->deny != NULL &&
            spdxc_list_contains(policy->deny, id)) {
            return 0;
        }
        /* Property predicates (allow side ANDs with the allowlist, deny
         * side ORs with the denylist). The id comes from a parsed node,
         * so it is always in the table; a missing entry is treated as
         * not OSI-approved and FSF-unknown, which can only fail a
         * property rule, never pass one. */
        e = spdxc_table_find_license(id);
        if (policy->allow_osi &&
            (e == NULL ||
             (e->flags & SPDXC_TABLE_OSI_APPROVED) == 0)) {
            return 0;
        }
        if (policy->allow_fsf &&
            (e == NULL || e->fsf != SPDXC_FSF_LIBRE)) {
            return 0;
        }
        if (policy->deny_osi && e != NULL &&
            (e->flags & SPDXC_TABLE_OSI_APPROVED) != 0) {
            return 0;
        }
        if (policy->deny_fsf && e != NULL &&
            e->fsf == SPDXC_FSF_LIBRE) {
            return 0;
        }
        return 1;
    }
    if (node->kind == SPDXC_NODE_LICENSEREF) {
        return policy->allow_licenseref != 0;
    }
    return 0;
}

static int spdxc_eval_node(const struct spdxc_node *node,
                           const spdxc_policy *policy) {
    switch (node->kind) {
    case SPDXC_NODE_LICENSE:
    case SPDXC_NODE_LICENSEREF:
        return spdxc_leaf_satisfies(node, policy);
    case SPDXC_NODE_WITH:
        return spdxc_eval_node(node->left, policy);
    case SPDXC_NODE_AND:
        return spdxc_eval_node(node->left, policy) &&
               spdxc_eval_node(node->right, policy);
    case SPDXC_NODE_OR:
        return spdxc_eval_node(node->left, policy) ||
               spdxc_eval_node(node->right, policy);
    default:
        return 0;
    }
}

int spdxc_policy_eval(const spdxc_expr *expr, const spdxc_policy *policy) {
    if (expr == NULL || expr->root == NULL) {
        return 0;
    }
    if (policy == NULL) {
        policy = &spdxc_policy_allow_all;
    }
    return spdxc_eval_node(expr->root, policy);
}

/* Distinct-string set used to dedupe the violating list. */

typedef struct spdxc_strset {
    const char **items;
    size_t count;
    size_t cap;
    const spdxc_allocator *alloc;
    int oom;
} spdxc_strset;

static int spdxc_strset_add(spdxc_strset *set, const char *s) {
    size_t i;
    for (i = 0; i < set->count; i++) {
        if (strcmp(set->items[i], s) == 0) {
            return 0; /* already present */
        }
    }
    if (set->count == set->cap) {
        size_t ncap = set->cap == 0 ? 8 : set->cap * 2;
        const char **ni = (const char **)spdxc_realloc(
            set->alloc, set->items, ncap * sizeof(*ni));
        if (ni == NULL) {
            set->oom = 1;
            return -1;
        }
        set->items = ni;
        set->cap = ncap;
    }
    set->items[set->count++] = s;
    return 1; /* newly added */
}

static void spdxc_collect_violations(const struct spdxc_node *node,
                                     const spdxc_policy *policy,
                                     spdxc_strset *set) {
    if (node == NULL || set->oom) {
        return;
    }
    switch (node->kind) {
    case SPDXC_NODE_LICENSE:
    case SPDXC_NODE_LICENSEREF:
        if (!spdxc_leaf_satisfies(node, policy)) {
            spdxc_strset_add(set, node->display);
        }
        break;
    case SPDXC_NODE_WITH:
        spdxc_collect_violations(node->left, policy, set);
        break;
    case SPDXC_NODE_AND:
    case SPDXC_NODE_OR:
        spdxc_collect_violations(node->left, policy, set);
        spdxc_collect_violations(node->right, policy, set);
        break;
    default:
        break;
    }
}

size_t spdxc_policy_violating_licenses(const spdxc_expr *expr,
                                       const spdxc_policy *policy,
                                       const char **out, size_t cap) {
    spdxc_strset set;
    size_t i;
    size_t n;
    if (expr == NULL || expr->root == NULL) {
        return 0;
    }
    if (policy == NULL) {
        policy = &spdxc_policy_allow_all;
    }
    if (out == NULL) {
        cap = 0;
    }
    set.items = NULL;
    set.count = 0;
    set.cap = 0;
    set.alloc = &expr->alloc;
    set.oom = 0;
    spdxc_collect_violations(expr->root, policy, &set);
    if (set.oom) {
        spdxc_free(&expr->alloc, set.items);
        return (size_t)-1;
    }
    n = set.count < cap ? set.count : cap;
    for (i = 0; i < n; i++) {
        out[i] = set.items[i];
    }
    n = set.count;
    spdxc_free(&expr->alloc, set.items);
    return n;
}
