/* libFuzzer target: parse, simplify, and check the simplification laws.
 *
 * Built only with -DSPDXC_FUZZING=ON (clang with libFuzzer; see
 * docs/fuzzing.md). Uses only the public API. On a parse success it
 * simplifies the expression and checks two invariants that must hold
 * for every input:
 *
 *   - idempotence: simplifying the simplified expression renders the
 *     same canonical string;
 *   - equivalence: the simplified expression is equivalent to the
 *     original.
 *
 * A violation aborts, which libFuzzer reports as a crash. Allocation
 * failures (NULL from simplify or to_string) skip the checks: there is
 * nothing to compare.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "spdxc.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    char *input = (char *)malloc(size + 1);
    if (input == NULL) {
        return 0;
    }
    if (size > 0) {
        memcpy(input, data, size);
    }
    input[size] = '\0';

    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    if (spdxc_parse(input, NULL, &expr, &err) != SPDXC_OK) {
        free(input);
        return 0;
    }

    spdxc_expr *once = spdxc_expr_simplify(expr, NULL);
    if (once == NULL) {
        spdxc_expr_free(expr);
        free(input);
        return 0;
    }

    char *first = spdxc_expr_to_string(once, NULL);
    spdxc_expr *twice = spdxc_expr_simplify(once, NULL);
    char *second = NULL;
    if (twice != NULL) {
        second = spdxc_expr_to_string(twice, NULL);
    }
    if (first != NULL && second != NULL && strcmp(first, second) != 0) {
        abort();
    }

    if (spdxc_expr_equivalent(expr, once) != 1) {
        abort();
    }

    free(first);
    free(second);
    spdxc_expr_free(twice);
    spdxc_expr_free(once);
    spdxc_expr_free(expr);
    free(input);
    return 0;
}
