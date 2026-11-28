/* spdxc table lookup: case-insensitive binary search over the generated
 * tables (which are sorted case-insensitively by id). */
#include "internal.h"

#include <string.h>

static const spdxc_table_entry *spdxc_table_find(
        const spdxc_table_entry *table, size_t count, const char *id) {
    size_t lo = 0;
    size_t hi = count;
    if (id == NULL) {
        return NULL;
    }
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = spdxc_ascii_strcasecmp(id, table[mid].id);
        if (cmp == 0) {
            return &table[mid];
        }
        if (cmp < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return NULL;
}

const spdxc_table_entry *spdxc_table_find_license(const char *id) {
    return spdxc_table_find(spdxc_license_table, spdxc_license_table_count,
                            id);
}

const spdxc_table_entry *spdxc_table_find_exception(const char *id) {
    return spdxc_table_find(spdxc_exception_table,
                            spdxc_exception_table_count, id);
}
