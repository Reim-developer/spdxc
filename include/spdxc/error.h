/* spdxc error messages. */
#ifndef SPDXC_ERROR_H
#define SPDXC_ERROR_H

#include "spdxc/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One-line message for an spdxc_error code. Never returns NULL. */
const char *spdxc_strerror(spdxc_error err);

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_ERROR_H */
