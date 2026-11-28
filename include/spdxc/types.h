/* spdxc core types: allocator, errors, expression handles, diagnostics,
 * policy. */
#ifndef SPDXC_TYPES_H
#define SPDXC_TYPES_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pluggable allocator. The library never calls malloc directly except in
 * the default allocator. Pass NULL for the heap default. A non-NULL
 * allocator must provide all three function pointers. Ownership: the
 * caller owns the allocator struct and its context; the library only
 * borrows them for the lifetime of the call that received them (parse
 * keeps a copy of the struct itself, so the caller's struct may be freed
 * after the call returns, but the context must stay alive as long as any
 * expression allocated with it is alive). */
typedef struct spdxc_allocator {
    void *(*alloc)(size_t size, void *ctx);
    void *(*realloc)(void *ptr, size_t size, void *ctx);
    void (*free)(void *ptr, void *ctx);
    void *ctx;
} spdxc_allocator;

/* Error codes returned by the parse functions. All are negative except
 * SPDXC_OK. See spdxc_strerror() for a message. */
typedef enum spdxc_error {
    SPDXC_OK = 0,
    SPDXC_ERR_SYNTAX = -1,            /* syntax error (see offset) */
    SPDXC_ERR_UNKNOWN_LICENSE = -2,   /* id is not on the SPDX License List */
    SPDXC_ERR_UNKNOWN_EXCEPTION = -3, /* id is not on the SPDX Exception List */
    SPDXC_ERR_EMPTY = -4,             /* input is empty or whitespace only */
    SPDXC_ERR_NOSPACE = -5,           /* allocation failure */
    SPDXC_ERR_INVALID = -6            /* invalid argument (NULL input/out, bad allocator) */
} spdxc_error;

/* Opaque parsed expression. Owns its tree, its diagnostics and the
 * allocator it was parsed with. Free with spdxc_expr_free(). */
typedef struct spdxc_expr spdxc_expr;

/* Opaque expression-tree node. Borrowed from an spdxc_expr; never freed
 * directly. */
typedef struct spdxc_node spdxc_node;

typedef enum spdxc_node_kind {
    SPDXC_NODE_LICENSE,   /* a license id, optionally with "+" (or-later) */
    SPDXC_NODE_LICENSEREF, /* LicenseRef-... or DocumentRef-...:LicenseRef-... */
    SPDXC_NODE_WITH,      /* license WITH exception */
    SPDXC_NODE_AND,       /* left AND right */
    SPDXC_NODE_OR         /* left OR right */
} spdxc_node_kind;

/* A warning attached to a parsed expression. Warnings are NOT errors: the
 * expression still parses. */
typedef enum spdxc_diag_kind {
    SPDXC_DIAG_DEPRECATED_LICENSE,   /* a deprecated license id was used */
    SPDXC_DIAG_DEPRECATED_EXCEPTION, /* a deprecated exception id was used */
    SPDXC_DIAG_DEPRECATED_PLUS       /* the deprecated "+" (or-later) suffix was used */
} spdxc_diag_kind;

/* One warning. message is a short human-readable string; it may truncate
 * a very long id. offset is the byte offset of the offending token. */
typedef struct spdxc_diag {
    spdxc_diag_kind kind;
    size_t offset;
    char message[160];
} spdxc_diag;

/* Parse failure detail. code is the spdxc_error, offset is the byte offset
 * where parsing failed (or the offending token), message is a short
 * human-readable string; it may truncate a very long id. */
typedef struct spdxc_parse_error {
    spdxc_error code;
    size_t offset;
    char message[160];
} spdxc_parse_error;

/* A license policy. allow and deny are NULL-terminated lists of license
 * ids (matched case-insensitively against canonical ids); either may be
 * NULL. allow == NULL means "allow all" (only deny applies);
 * deny == NULL means "deny none". allow_licenseref nonzero means
 * LicenseRef nodes satisfy the policy; zero (the default) means they do
 * not. The property predicates apply to LICENSE nodes only (LicenseRef
 * nodes carry no metadata): allow_osi nonzero means a node must be
 * OSI-approved to satisfy the allow side, allow_fsf nonzero means it
 * must be FSF-libre (FSF-UNKNOWN does NOT match), deny_osi nonzero
 * means OSI-approved nodes are denied, deny_fsf nonzero means
 * FSF-libre nodes are denied. The allow-side predicates AND with the
 * allowlist (all must hold); the deny-side predicates OR with the
 * denylist (any match denies); deny wins over allow. See docs/api.md
 * for the exact AND/OR/WITH semantics. */
typedef struct spdxc_policy {
    const char *const *allow;
    const char *const *deny;
    int allow_licenseref;
    int allow_osi;
    int allow_fsf;
    int deny_osi;
    int deny_fsf;
} spdxc_policy;

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_TYPES_H */
