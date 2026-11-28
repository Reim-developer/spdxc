/* libFuzzer target: feed arbitrary bytes to spdxc_parse.
 *
 * Built only with -DSPDXC_FUZZING=ON (clang with libFuzzer; see
 * docs/fuzzing.md). Uses only the public API. The parser takes a
 * NUL-terminated string, so the input is copied to a NUL-terminated
 * buffer first; embedded NUL bytes simply truncate the expression.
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
    if (spdxc_parse(input, NULL, &expr, &err) == SPDXC_OK) {
        spdxc_expr_free(expr);
    }

    free(input);
    return 0;
}
