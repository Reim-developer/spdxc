/* spdxc version macros and the SPDX License List version. */
#ifndef SPDXC_VERSION_H
#define SPDXC_VERSION_H

#define SPDXC_VERSION_MAJOR 0
#define SPDXC_VERSION_MINOR 4
#define SPDXC_VERSION_PATCH 0
#define SPDXC_VERSION_STRING "0.4.0"

#ifdef __cplusplus
extern "C" {
#endif

/* Version of the SPDX License List the generated tables were built from,
 * e.g. "3.29.0". */
const char *spdxc_license_list_version(void);

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_VERSION_H */
