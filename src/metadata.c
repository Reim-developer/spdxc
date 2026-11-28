/* spdxc license metadata lookup. */
#include "internal.h"

#include "spdxc/metadata.h"

int spdxc_get_license_info(const char *id, spdxc_license_info *out) {
    const spdxc_table_entry *e;
    if (out == NULL) {
        return 0;
    }
    e = spdxc_table_find_license(id);
    if (e == NULL) {
        return 0;
    }
    out->id = e->id;
    out->name = e->name;
    out->osi_approved = (e->flags & SPDXC_TABLE_OSI_APPROVED) != 0;
    out->fsf = e->fsf;
    out->deprecated = (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
    return 1;
}

int spdxc_get_exception_info(const char *id, spdxc_exception_info *out) {
    const spdxc_table_entry *e;
    if (out == NULL) {
        return 0;
    }
    e = spdxc_table_find_exception(id);
    if (e == NULL) {
        return 0;
    }
    out->id = e->id;
    out->name = e->name;
    out->deprecated = (e->flags & SPDXC_TABLE_DEPRECATED) != 0;
    return 1;
}
