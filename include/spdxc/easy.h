/* spdxc easy layer: one-shot evaluation, policy presets, and two small
 * macros. Opt-in: include <spdxc/easy.h> directly, or <spdxc.h> which
 * includes it. The core API is untouched; this layer only shortens
 * spelling. It never changes ownership or evaluation semantics, and it
 * never hides an allocation from the caller.
 *
 * The layer holds three guarantees:
 * - Cross-platform: C99 + standard library only. No compiler
 *   extensions (no cleanup attribute, no statement expressions, no
 *   typeof, no _Generic, no VLAs), so it compiles unchanged under
 *   GCC, Clang, and MSVC.
 * - Not hacky: no macro hides control flow except SPDXC_TRY (see
 *   below), no scope tricks, no keyword redefinition, no shadowing
 *   of standard library names. Every macro is hygienic: a
 *   do { ... } while (0) wrapper, parenthesised arguments, and each
 *   argument evaluated at most once.
 * - Less verbose: the common path — parse, evaluate against a
 *   policy, free — goes from about ten lines to two or three, with
 *   no hidden ownership. The returned verdict owns no heap memory
 *   and needs no free call. */
#ifndef SPDXC_EASY_H
#define SPDXC_EASY_H

#include "spdxc/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Result of spdxc_eval(). One value carries the whole outcome, so the
 * caller can tell the three cases apart with no ambiguity:
 * - success: ok == 1, error == SPDXC_OK, first_violation is "".
 * - policy violation: ok == 0, error == SPDXC_OK, first_violation
 *   names the first violating license id (first-seen order, as in
 *   spdxc_policy_violating_licenses()).
 * - parse failure: ok == 0, error != SPDXC_OK, offset and message
 *   describe the failure, first_violation is "".
 * The struct owns no heap memory and needs no free call.
 * first_violation is copied into a fixed buffer; a very long id (a
 * long DocumentRef-...:LicenseRef-... string) is truncated, like the
 * diagnostic messages elsewhere in this library. When the expression
 * violates the policy but the violating id could not be collected
 * (allocation failure while collecting), first_violation is empty;
 * the violation itself is still reported (ok == 0, error == SPDXC_OK). */
typedef struct spdxc_verdict {
    int ok;                   /* 1 when parsed and satisfies the policy */
    spdxc_error error;        /* SPDXC_OK when parsed; the parse error code otherwise */
    size_t offset;            /* byte offset of the parse failure, 0 when parsed */
    char message[160];        /* parse error message, "" when parsed */
    char first_violation[160]; /* first violating license id, "" when none */
} spdxc_verdict;

/* Parse input, evaluate it against policy, free the expression, and
 * return the verdict. A NULL policy means "allow all", as in
 * spdxc_policy_eval(). alloc may be NULL for the heap default. A NULL
 * input returns a verdict with error SPDXC_ERR_INVALID. Evaluation
 * semantics are exactly those of the core API (AND = all sides, OR =
 * at least one, WITH decided by the license side, "+" on the base id,
 * FSF-UNKNOWN never matches allow_fsf); diagnostics (deprecation
 * warnings) are not reported — use spdxc_parse() directly when they
 * are needed. */
spdxc_verdict spdxc_eval(const char *input, const spdxc_policy *policy,
                         const spdxc_allocator *alloc);

/* Ready-made policies for the common cases. Each returns a pointer to
 * a static constant policy; never modify it. To tweak a preset, copy
 * it into a local struct first:
 *
 *   spdxc_policy policy = *spdxc_policy_osi_only();
 *   policy.allow_licenseref = 1;
 *
 * The presets carry no allow/deny lists (allow == NULL, deny == NULL);
 * they restrict only through the property predicates, which AND with
 * the (absent) allowlist exactly as in the core policy semantics. */
const spdxc_policy *spdxc_policy_osi_only(void);
const spdxc_policy *spdxc_policy_fsf_libre_only(void);
const spdxc_policy *spdxc_policy_osi_and_fsf_libre(void);

/* SPDXC_TRY(call): error plumbing for user code. Evaluates call, which
 * must be an expression of type spdxc_error, and when the result is
 * not SPDXC_OK, returns it from the enclosing function.
 *
 * WARNING — control flow: this is the one macro in this layer that
 * returns from the caller's function. The enclosing function MUST
 * return spdxc_error (or an integer type). Do not use it in a void
 * function, in a function returning a pointer, or inside an
 * expression. call is evaluated exactly once. Typical use:
 *
 *   spdxc_error load(spdxc_expr **out) {
 *       SPDXC_TRY(spdxc_parse("MIT OR Apache-2.0", NULL, out, NULL));
 *       // ... use *out ...
 *       return SPDXC_OK;
 *   } */
#define SPDXC_TRY(call) \
    do { \
        spdxc_error _spdxc_try_error = (call); \
        if (_spdxc_try_error != SPDXC_OK) { \
            return _spdxc_try_error; \
        } \
    } while (0)

/* SPDXC_ID_LIST(name, ...): declare a NULL-terminated list of license
 * ids for the allow/deny fields of spdxc_policy. Expands to a plain
 * static array declaration — no allocation, no hidden state, no
 * control flow:
 *
 *   SPDXC_ID_LIST(allow, "MIT", "Apache-2.0");
 *   spdxc_policy policy = { .allow = allow };
 *
 * At least one id is required. The list has static storage duration,
 * so it may be declared inside a function and used for as long as the
 * policy needs it. */
#define SPDXC_ID_LIST(name, ...) \
    static const char *const name[] = { __VA_ARGS__, NULL }

#ifdef __cplusplus
}
#endif

#endif /* SPDXC_EASY_H */
