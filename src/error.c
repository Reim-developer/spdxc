/* spdxc error messages. */
#include "spdxc/error.h"

const char *spdxc_strerror(spdxc_error err) {
    switch (err) {
    case SPDXC_OK:
        return "no error";
    case SPDXC_ERR_SYNTAX:
        return "syntax error";
    case SPDXC_ERR_UNKNOWN_LICENSE:
        return "unknown license id";
    case SPDXC_ERR_UNKNOWN_EXCEPTION:
        return "unknown exception id";
    case SPDXC_ERR_EMPTY:
        return "empty expression";
    case SPDXC_ERR_NOSPACE:
        return "out of memory";
    case SPDXC_ERR_INVALID:
        return "invalid argument";
    default:
        return "unknown error";
    }
}
