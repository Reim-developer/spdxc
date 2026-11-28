/* spdxc-check: demo CLI for the spdxc library.
 *
 * Usage: spdxc-check [options] <expression>
 *   --allow <id1,id2,...>  allowlist of license ids (comma-separated)
 *   --deny <id1,id2,...>   denylist of license ids (comma-separated)
 *   --allow-licenseref     LicenseRef nodes satisfy the policy
 *   --help                 print usage
 *
 * Exit codes: 0 = valid (and policy satisfied when a policy was given),
 * 1 = usage error, 2 = parse error, 3 = policy violation.
 *
 * This is a thin consumer of the public API; it exists to prove the API
 * end to end on real expressions. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spdxc.h"

static void usage(const char *prog) {
    fprintf(stderr,
            "usage: %s [--allow <id1,id2,...>] [--deny <id1,id2,...>]\n"
            "            [--allow-licenseref] <expression>\n"
            "  --allow <ids>       allowlist of license ids\n"
            "  --deny <ids>        denylist of license ids\n"
            "  --allow-licenseref  LicenseRef nodes satisfy the policy\n"
            "  --help              print this usage\n",
            prog);
}

/* Split a comma-separated list into a NULL-terminated array of owned
 * copies. Returns NULL on allocation failure. Empty items are skipped. */
static const char **split_list(const char *value, size_t *count_out) {
    size_t cap = 4;
    size_t count = 0;
    const char **out;
    const char *p = value;
    out = (const char **)malloc(cap * sizeof(*out));
    if (out == NULL) {
        return NULL;
    }
    for (;;) {
        const char *comma = strchr(p, ',');
        size_t len = comma != NULL ? (size_t)(comma - p) : strlen(p);
        if (len > 0) {
            char *copy;
            if (count + 1 >= cap) {
                const char **grown;
                cap *= 2;
                grown = (const char **)realloc(out, cap * sizeof(*out));
                if (grown == NULL) {
                    goto fail;
                }
                out = grown;
            }
            copy = (char *)malloc(len + 1);
            if (copy == NULL) {
                goto fail;
            }
            memcpy(copy, p, len);
            copy[len] = '\0';
            out[count++] = copy;
        }
        if (comma == NULL) {
            break;
        }
        p = comma + 1;
    }
    out[count] = NULL;
    if (count_out != NULL) {
        *count_out = count;
    }
    return out;
fail: {
    size_t i;
    for (i = 0; i < count; i++) {
        free((void *)out[i]);
    }
    free(out);
    return NULL;
}
}

static void free_list(const char **list) {
    size_t i;
    if (list == NULL) {
        return;
    }
    for (i = 0; list[i] != NULL; i++) {
        free((void *)list[i]);
    }
    free(list);
}

static void print_caret(const char *input, size_t offset) {
    size_t i;
    fprintf(stderr, "%s\n", input);
    for (i = 0; i < offset && input[i] != '\0'; i++) {
        fputc(input[i] == '\t' ? '\t' : ' ', stderr);
    }
    fprintf(stderr, "^\n");
}

int main(int argc, char **argv) {
    const char *expression = NULL;
    const char **allow = NULL;
    const char **deny = NULL;
    int allow_licenseref = 0;
    int have_policy = 0;
    int i;
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    spdxc_error rc;
    char *canonical = NULL;
    int status = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--allow") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "spdxc-check: --allow needs a value\n");
                usage(argv[0]);
                return 1;
            }
            free_list(allow);
            allow = split_list(argv[++i], NULL);
            if (allow == NULL) {
                fprintf(stderr, "spdxc-check: out of memory\n");
                return 1;
            }
            have_policy = 1;
            continue;
        }
        if (strcmp(argv[i], "--deny") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "spdxc-check: --deny needs a value\n");
                usage(argv[0]);
                return 1;
            }
            free_list(deny);
            deny = split_list(argv[++i], NULL);
            if (deny == NULL) {
                fprintf(stderr, "spdxc-check: out of memory\n");
                free_list(allow);
                return 1;
            }
            have_policy = 1;
            continue;
        }
        if (strcmp(argv[i], "--allow-licenseref") == 0) {
            allow_licenseref = 1;
            have_policy = 1;
            continue;
        }
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "spdxc-check: unknown option '%s'\n", argv[i]);
            usage(argv[0]);
            free_list(allow);
            free_list(deny);
            return 1;
        }
        if (expression != NULL) {
            fprintf(stderr, "spdxc-check: only one expression expected\n");
            usage(argv[0]);
            free_list(allow);
            free_list(deny);
            return 1;
        }
        expression = argv[i];
    }
    if (expression == NULL) {
        usage(argv[0]);
        free_list(allow);
        free_list(deny);
        return 1;
    }

    rc = spdxc_parse(expression, NULL, &expr, &err);
    if (rc != SPDXC_OK) {
        fprintf(stderr, "spdxc-check: %s at byte %u\n", err.message,
                (unsigned)err.offset);
        print_caret(expression, err.offset);
        free_list(allow);
        free_list(deny);
        return 2;
    }

    canonical = spdxc_expr_to_string(expr, NULL);
    if (canonical == NULL) {
        fprintf(stderr, "spdxc-check: out of memory\n");
        spdxc_expr_free(expr);
        free_list(allow);
        free_list(deny);
        return 1;
    }
    printf("valid: %s\n", canonical);
    free(canonical);

    {
        size_t n = spdxc_expr_diag_count(expr);
        size_t j;
        for (j = 0; j < n; j++) {
            const spdxc_diag *d = spdxc_expr_diag(expr, j);
            printf("warning: %s at byte %u\n", d->message,
                   (unsigned)d->offset);
        }
    }

    if (have_policy) {
        spdxc_policy policy;
        policy.allow = allow;
        policy.deny = deny;
        policy.allow_licenseref = allow_licenseref;
        if (spdxc_policy_eval(expr, &policy)) {
            printf("policy: SATISFIES\n");
        } else {
            size_t total;
            const char **bad;
            size_t j;
            size_t shown;
            printf("policy: VIOLATES\n");
            total = spdxc_policy_violating_licenses(expr, &policy, NULL, 0);
            bad = (const char **)malloc(
                (total > 0 ? total : 1) * sizeof(*bad));
            if (bad != NULL) {
                shown = spdxc_policy_violating_licenses(expr, &policy, bad,
                                                       total);
                for (j = 0; j < shown; j++) {
                    printf("  violates: %s\n", bad[j]);
                }
                free(bad);
            }
            status = 3;
        }
    }

    spdxc_expr_free(expr);
    free_list(allow);
    free_list(deny);
    return status;
}
