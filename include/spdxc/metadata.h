/* spdxc license metadata: names, OSI approval, FSF libre status,
 * deprecation, looked up by id. */
#ifndef SPDXC_METADATA_H
#define SPDXC_METADATA_H

#include "spdxc/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* FSF libre status: TRI-STATE, never a bool. The SPDX data carries
 * "isFsfLibre" on only 147 of the 740 licenses (127 libre, 20 not
 * libre). A missing field means FSF has not evaluated the license, NOT
 * that it is not libre, so UNKNOWN is a distinct value and must be
 * handled as "no information" by every consumer. In particular a policy
 * rule for FSF-libre licenses must treat UNKNOWN as not matching. */
typedef enum spdxc_fsf_status {
    SPDXC_FSF_LIBRE = 0,      /* FSF lists the license as free */
    SPDXC_FSF_NOT_LIBRE = 1,  /* FSF lists the license as not free */
    SPDXC_FSF_UNKNOWN = 2     /* FSF has not evaluated the license */
} spdxc_fsf_status;

/* Metadata for one license id. All strings are borrowed from the
 * generated tables and valid forever; never freed. */
typedef struct spdxc_license_info {
    const char *id;            /* canonical id, e.g. "MIT" */
    const char *name;          /* full name, e.g. "MIT License" */
    int osi_approved;          /* nonzero when OSI-approved */
    spdxc_fsf_status fsf;      /* tri-state (see above) */
    int deprecated;            /* nonzero when deprecated */
} spdxc_license_info;

/* Metadata for one exception id. The SPDX data carries no OSI/FSF flags
 * for exceptions, so only the name and the deprecated flag are exposed. */
typedef struct spdxc_exception_info {
    const char *id;            /* canonical id */
    const char *name;          /* full name */
    int deprecated;            /* nonzero when deprecated */
} spdxc_exception_info;

/* Fill *out with the metadata for id, matched case-insensitively like
 * the validator. Returns 1 when found, 0 when id is unknown, id is NULL,
 * or out is NULL (in which case *out is untouched). */
int spdxc_get_license_info(const char *id, spdxc_license_info *out);
int spdxc_get_exception_info(const char *id, spdxc_exception_info *out);

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_METADATA_H */
