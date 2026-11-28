# spdxc API reference

This document describes the public API of spdxc 1.0.0. All public
declarations live under `include/spdxc/`; `include/spdxc.h` includes them
all. The library is C99, dependency-free, and holds no mutable global
state.

## Conventions

- All public names carry the `spdxc_` prefix.
- The caller owns all memory. Every allocating function documents which
  allocator it uses and who frees the result.
- The library never calls `malloc` directly except in the default
  allocator. Pass a custom `spdxc_allocator` to route allocations
  elsewhere (stack arena, pool, counting allocator for tests).
- A `NULL` allocator argument means the heap default everywhere an
  allocator is accepted.
- Strings passed to the library are NUL-terminated. Input is read as
  bytes; the parser does not interpret UTF-8.

## Version

```c
#define SPDXC_VERSION_MAJOR 1
#define SPDXC_VERSION_MINOR 0
#define SPDXC_VERSION_PATCH 0
#define SPDXC_VERSION_STRING "1.0.0"
const char *spdxc_license_list_version(void);
```

`spdxc_license_list_version()` returns the version of the SPDX License
List the generated tables were built from, e.g. `"3.29.0"`.

## Allocator

```c
typedef struct spdxc_allocator {
    void *(*alloc)(size_t size, void *ctx);
    void *(*realloc)(void *ptr, size_t size, void *ctx);
    void (*free)(void *ptr, void *ctx);
    void *ctx;
} spdxc_allocator;
```

A non-NULL allocator must provide all three function pointers; a NULL
function pointer is an invalid allocator (`SPDXC_ERR_INVALID` from
`spdxc_parse`, `NULL` from `spdxc_expr_to_string`). The library copies
the allocator struct; the context must stay alive as long as any
expression allocated with it is alive.

## Errors

```c
typedef enum spdxc_error {
    SPDXC_OK = 0,
    SPDXC_ERR_SYNTAX = -1,
    SPDXC_ERR_UNKNOWN_LICENSE = -2,
    SPDXC_ERR_UNKNOWN_EXCEPTION = -3,
    SPDXC_ERR_EMPTY = -4,
    SPDXC_ERR_NOSPACE = -5,
    SPDXC_ERR_INVALID = -6
} spdxc_error;

const char *spdxc_strerror(spdxc_error err);
```

`spdxc_strerror()` returns a one-line message for a code; it never
returns NULL.

```c
typedef struct spdxc_parse_error {
    spdxc_error code;
    size_t offset;
    char message[160];
} spdxc_parse_error;
```

Parse failures fill this struct (when non-NULL): the error code, the byte
offset of the offending token, and a short message. Long ids in messages
are truncated to 32 characters with `...` appended.

## Parsing

```c
spdxc_error spdxc_parse(const char *input, const spdxc_allocator *alloc,
                        spdxc_expr **out, spdxc_parse_error *err);
void spdxc_expr_free(spdxc_expr *expr);
```

`spdxc_parse()` parses an SPDX license expression (SPDX specification
Annex D, v2.3.1) into an opaque `spdxc_expr`. On success it returns
`SPDXC_OK` and sets `*out` to a new expression owned by the caller; free
it with `spdxc_expr_free()` (NULL is a no-op). On failure it returns the
error code, sets `*out` to NULL, and fills `err` when `err` is non-NULL.

### Grammar

Precedence, tightest first: `+` suffix, `WITH`, `AND`, `OR`. Parentheses
override precedence.

```
expression  := or-expr
or-expr     := and-expr ("OR" and-expr)*
and-expr    := with-expr ("AND" with-expr)*
with-expr   := simple-expr ["WITH" exception-id]
simple-expr := license-id ["+"] | license-ref | "(" expression ")"
license-ref := ["DocumentRef-" idstring ":"] "LicenseRef-" idstring
idstring    := 1*(ALPHA / DIGIT / "-" / ".")
```

### Lexical rules

- Operators `AND`, `OR`, `WITH` are case-sensitive and must be uppercase.
  Lowercase `and` is not an operator and is a syntax error.
- License ids and exception ids are matched case-insensitively and stored
  in canonical case (`mit` parses as `MIT`).
- `LicenseRef-` and `DocumentRef-` prefixes are matched
  case-insensitively; the idstring after them is preserved as written.
- No whitespace may appear between a license id and a following `+`.
  `MIT +` is a syntax error; `MIT+` is valid.
- Whitespace (space, tab, carriage return, line feed) separates tokens.
  An empty or whitespace-only input is `SPDXC_ERR_EMPTY`.
- Any byte that cannot start a token (for example `!`, `_`, or a
  non-ASCII byte) is a syntax error at that byte offset.
- Parentheses nest to a maximum depth of 64; deeper input is a syntax
  error at the 65th opening parenthesis.

### WITH

The left operand of `WITH` is a simple expression: a license id with
optional `+`, a LicenseRef, or a parenthesised expression. This is a
deliberate deviation from a strict reading of the spec ABNF (which only
allows a simple-expression there): parentheses are grouping, and the de
facto reference parsers accept the parenthesised form. `A WITH exc WITH
exc2` is a syntax error.

### Diagnostics (warnings)

Deprecated license ids, deprecated exception ids, and the `+` suffix are
warnings, not errors: parsing succeeds and the warnings are available on
the parsed expression.

```c
typedef enum spdxc_diag_kind {
    SPDXC_DIAG_DEPRECATED_LICENSE,
    SPDXC_DIAG_DEPRECATED_EXCEPTION,
    SPDXC_DIAG_DEPRECATED_PLUS
} spdxc_diag_kind;

typedef struct spdxc_diag {
    spdxc_diag_kind kind;
    size_t offset;
    char message[160];
} spdxc_diag;

size_t spdxc_expr_diag_count(const spdxc_expr *expr);
const spdxc_diag *spdxc_expr_diag(const spdxc_expr *expr, size_t index);
```

Diagnostics are in source order. `spdxc_expr_diag()` returns NULL for an
out-of-range index.

## Expression tree

The tree is opaque. Nodes are borrowed from the expression and are valid
until the expression is freed.

```c
typedef enum spdxc_node_kind {
    SPDXC_NODE_LICENSE,
    SPDXC_NODE_LICENSEREF,
    SPDXC_NODE_WITH,
    SPDXC_NODE_AND,
    SPDXC_NODE_OR
} spdxc_node_kind;

const spdxc_node *spdxc_expr_root(const spdxc_expr *expr);
spdxc_node_kind spdxc_node_get_kind(const spdxc_node *node);
const spdxc_node *spdxc_node_left(const spdxc_node *node);
const spdxc_node *spdxc_node_right(const spdxc_node *node);
const char *spdxc_node_license_id(const spdxc_node *node);
int spdxc_node_or_later(const spdxc_node *node);
const char *spdxc_node_exception_id(const spdxc_node *node);
const char *spdxc_node_doc_ref(const spdxc_node *node);
const char *spdxc_node_ref(const spdxc_node *node);
const char *spdxc_node_display(const spdxc_node *node);
```

- `spdxc_node_left()` returns the left child of `AND`/`OR` nodes and the
  license side of `WITH` nodes; `spdxc_node_right()` returns the right
  child of `AND`/`OR` nodes. Both return NULL for leaf nodes.
- `spdxc_node_license_id()` returns the canonical license id for
  `LICENSE` nodes, NULL otherwise. `spdxc_node_or_later()` is nonzero
  when the deprecated `+` suffix was used.
- `spdxc_node_exception_id()` returns the canonical exception id for
  `WITH` nodes, NULL otherwise.
- `spdxc_node_doc_ref()` returns the DocumentRef idstring for
  `LICENSEREF` nodes, or NULL when there is none.
  `spdxc_node_ref()` returns the idstring after `LicenseRef-`.
- `spdxc_node_display()` returns the canonical display string of a leaf
  node (`"MIT"`, `"GPL-2.0+"`, `"LicenseRef-Proprietary"`,
  `"DocumentRef-doc:LicenseRef-X"`), or NULL for `WITH`/`AND`/`OR` nodes.
- Accessors return NULL (or 0) for a NULL node, except
  `spdxc_node_get_kind(NULL)`, which returns `SPDXC_NODE_LICENSE`.

### Canonical serialisation

```c
char *spdxc_expr_to_string(const spdxc_expr *expr,
                           const spdxc_allocator *alloc);
```

Renders the expression in canonical form: canonical ids, minimal
parentheses (AND binds tighter than OR, WITH tightest), `+` preserved.
Returns a NUL-terminated string allocated with `alloc` (NULL for the heap
default); free it with the allocator's `free` (`free()` for the default).
Returns NULL on allocation failure or a NULL expression.

## License tables

The tables are generated from the official SPDX License List by
`tools/gen_tables.py` (authoring time only) and compiled into the
library, so the library works offline with no dependencies.

```c
int spdxc_is_license(const char *id);
int spdxc_is_deprecated_license(const char *id);
int spdxc_is_exception(const char *id);
int spdxc_is_deprecated_exception(const char *id);
size_t spdxc_license_count(void);
const char *spdxc_license_id_at(size_t index);
size_t spdxc_exception_count(void);
const char *spdxc_exception_id_at(size_t index);
```

Ids are matched case-insensitively. The query functions return 1 for yes
and 0 for no (including NULL input). The `*_id_at()` functions return
NULL for an out-of-range index; ids are in canonical case, sorted
case-insensitively.

## Metadata

```c
typedef enum spdxc_fsf_status {
    SPDXC_FSF_LIBRE = 0,
    SPDXC_FSF_NOT_LIBRE = 1,
    SPDXC_FSF_UNKNOWN = 2
} spdxc_fsf_status;

typedef struct spdxc_license_info {
    const char *id;
    const char *name;
    int osi_approved;
    spdxc_fsf_status fsf;
    int deprecated;
} spdxc_license_info;

typedef struct spdxc_exception_info {
    const char *id;
    const char *name;
    int deprecated;
} spdxc_exception_info;

int spdxc_get_license_info(const char *id, spdxc_license_info *out);
int spdxc_get_exception_info(const char *id, spdxc_exception_info *out);
```

`spdxc_get_license_info()` fills `*out` with the metadata for a
license id (matched case-insensitively, like the validator) and returns
1; it returns 0 when the id is unknown, `id` is NULL, or `out` is NULL
(in which case `*out` is untouched). The strings in `*out` are borrowed
from the generated tables and valid forever. `spdxc_get_exception_info()`
is the same for exception ids, but exceptions carry no OSI/FSF flags in
the SPDX data, so only the name and the deprecated flag are exposed.

FSF libre status is TRI-STATE, never a bool. The SPDX data carries
`isFsfLibre` on only 147 of the 740 licenses (127 libre, 20 not libre).
A missing field means FSF has not evaluated the license, NOT that it is
not libre — so `SPDXC_FSF_UNKNOWN` is a distinct value. Every consumer
must treat it as "no information": in particular a policy rule for
FSF-libre licenses (`allow_fsf`) treats UNKNOWN as not matching, and a
deny rule for FSF-libre licenses (`deny_fsf`) does not match UNKNOWN
either. OSI approval is a plain bool: all 740 licenses carry
`isOsiApproved` (154 approved).

The metadata comes from the same generated tables as the id lookups
(`tools/gen_tables.py` emits name, OSI flag and FSF status into
`src/tables.c`); no allocation happens and no allocator is involved.

## Policy evaluation

```c
typedef struct spdxc_policy {
    const char *const *allow;
    const char *const *deny;
    int allow_licenseref;
    int allow_osi;
    int allow_fsf;
    int deny_osi;
    int deny_fsf;
} spdxc_policy;

int spdxc_policy_eval(const spdxc_expr *expr, const spdxc_policy *policy);
size_t spdxc_policy_violating_licenses(const spdxc_expr *expr,
                                       const spdxc_policy *policy,
                                       const char **out, size_t cap);
```

`allow` and `deny` are NULL-terminated lists of license ids, matched
case-insensitively against canonical ids. Either may be NULL: `allow ==
NULL` means "allow all" (only deny applies); `deny == NULL` means "deny
none". `allow_licenseref` nonzero means LicenseRef nodes satisfy the
policy; zero (the default) means they do not.

The property predicates restrict by license metadata instead of by id
(see [Metadata](#metadata)): `allow_osi` nonzero means a `LICENSE`
node must be OSI-approved to satisfy the allow side; `allow_fsf`
nonzero means it must be FSF-libre (FSF-UNKNOWN does NOT match);
`deny_osi` nonzero means OSI-approved nodes are denied; `deny_fsf`
nonzero means FSF-libre nodes are denied. The allow-side predicates
AND with the allowlist (all must hold); the deny-side predicates OR
with the denylist (any match denies); deny wins over allow. The
predicates apply to `LICENSE` nodes only; LicenseRef nodes carry no
metadata and are governed solely by `allow_licenseref`.

Semantics:

- `LICENSE` node: satisfies when its id is on the allowlist (or there is
  no allowlist) and not on the denylist. A `+` (or-later) node is
  evaluated on its base id; the "or later" versions are not separately
  checked.
- `LICENSEREF` node: satisfies only when `allow_licenseref` is nonzero.
  The allowlist/denylist do not apply to LicenseRef nodes.
- `WITH` node: satisfies exactly when its license side satisfies. The
  exception itself does not affect the verdict; it only had to be a known
  exception at parse time.
- `AND` node: both sides must satisfy. `OR` node: at least one side must
  satisfy.

`spdxc_policy_eval()` returns 1 when the expression satisfies the policy
and 0 when it does not. A NULL expression returns 0; a NULL policy is
treated as "allow all", including LicenseRef nodes.

`spdxc_policy_violating_licenses()` collects the distinct license ids
(and LicenseRef display strings) in the expression that do not satisfy
the policy, in first-seen order. `out` is filled with borrowed pointers
(valid until the expression is freed); `cap` is the capacity of `out`.
It returns the total number of violating ids, which may exceed `cap`
(call with `out == NULL` and `cap == 0` to count). It returns 0 when the
expression satisfies the policy, and `(size_t)-1` on allocation failure.

## Boolean simplification and equivalence

SPDX has no NOT, so every expression is a monotone Boolean formula, and
the minimal DNF of a monotone function is unique. Simplification
converts the tree to DNF over atoms, normalises it, and rebuilds a new
tree; equivalence simplifies both sides and compares their canonical
forms.

```c
spdxc_expr *spdxc_expr_simplify(const spdxc_expr *expr,
                                const spdxc_allocator *alloc);
int spdxc_expr_equivalent(const spdxc_expr *a, const spdxc_expr *b);
```

`spdxc_expr_simplify()` returns a NEW expression owned by the caller
(free with `spdxc_expr_free()`); the input is untouched. `alloc` may be
NULL for the heap default. It returns NULL on allocation failure, on a
NULL input, or on an invalid allocator.

### Atoms

A leaf is an atom, keyed by its kind and its canonical values:

- a license id, with its `+` flag: `MIT` and `MIT+` are different atoms;
- a LicenseRef, with its doc-ref and ref: `LicenseRef-X`,
  `DocumentRef-doc:LicenseRef-X`;
- a license or LicenseRef decorated with one exception: `MIT WITH
  Classpath-exception-2.0`.

Deprecated status is ignored: ids are already canonical at parse time,
so `mit` and `MIT` are the same atom, and `GPL-2.0` stays `GPL-2.0` in
the output. A `WITH` whose left operand is a compound expression
distributes over it: `(MIT OR Apache-2.0) WITH Classpath-exception-2.0`
simplifies to `Apache-2.0 WITH Classpath-exception-2.0 OR MIT WITH
Classpath-exception-2.0`. A parenthesised WITH under another WITH chains
the exceptions inner-first.

### Laws

Simplification applies, in effect: flattening of nested AND/OR
(associativity); canonical child order (commutativity); dedupe of
identical children (idempotence: `A OR A` -> `A`, `A AND A` -> `A`);
absorption (`A OR (A AND B)` -> `A`, `A AND (A OR B)` -> `A`);
distribution of AND over OR to reach DNF; and removal of any term
subsumed by another term. The result is the unique minimal DNF, rendered
in canonical form (sorted atoms within a term, sorted terms), so
`simplify` is idempotent: simplifying a simplified expression changes
nothing.

### Equivalence

`spdxc_expr_equivalent()` returns 1 when the two expressions denote
the same Boolean function and 0 otherwise. It covers every law above,
so `(MIT OR Apache-2.0) AND BSD-3-Clause` is equivalent to `(MIT AND
BSD-3-Clause) OR (Apache-2.0 AND BSD-3-Clause)`, while `MIT OR
Apache-2.0` is not equivalent to `MIT AND Apache-2.0`, `MIT` is not
equivalent to `MIT+`, and `MIT` is not equivalent to `MIT WITH
Classpath-exception-2.0`. A NULL argument returns 0, as does an
allocation failure while simplifying.

### Diagnostics

Diagnostics are NOT carried to the simplified expression: it has no
warnings attached. A deprecated id in the input stays a deprecated id
in the output; it is simply not re-reported. Use the diagnostics of the
parsed input.

### Worst case

Distribution is exponential in the worst case on pathological nesting
(each AND of two n-term DNFs yields up to n^2 terms). Realistic SPDX
expressions are tiny, and the parser already caps nesting depth at 64.
There is no size cap in v0.2.0 beyond allocation failure, which returns
NULL from `spdxc_expr_simplify` (and 0 from
`spdxc_expr_equivalent`).

## Easy layer

`include/spdxc/easy.h` (included by `include/spdxc.h`) is an opt-in
layer on top of the core API. It only shortens spelling: it never
changes ownership or evaluation semantics, and it never hides an
allocation from the caller. The core API is untouched; use it directly
when the easy layer does not expose what is needed (diagnostics,
canonical serialisation, tree access, simplification).

The layer holds three guarantees:

- **Cross-platform**: C99 + standard library only. No compiler
  extensions (no cleanup attribute, no statement expressions, no
  `typeof`, no `_Generic`, no VLAs), so it compiles unchanged under
  GCC, Clang, and MSVC.
- **Not hacky**: no macro hides control flow except `SPDXC_TRY`
  (below), no scope tricks, no keyword redefinition, no shadowing of
  standard library names. Every macro is hygienic: a
  `do { ... } while (0)` wrapper, parenthesised arguments, and each
  argument evaluated at most once.
- **Less verbose**: the common path — parse, evaluate against a
  policy, free — goes from about ten lines to two or three, with no
  hidden ownership. The returned verdict owns no heap memory and
  needs no free call.

### One-shot evaluation

```c
spdxc_verdict spdxc_eval(const char *input, const spdxc_policy *policy,
                         const spdxc_allocator *alloc);
```

Parses `input`, evaluates it against `policy`, frees the expression,
and returns the verdict. A `NULL` policy means "allow all", as in
`spdxc_policy_eval()`. `alloc` may be `NULL` for the heap default. A
`NULL` input returns a verdict with error `SPDXC_ERR_INVALID`.
Evaluation semantics are exactly those of the core API (AND = all
sides, OR = at least one, WITH decided by the license side, `+` on
the base id, FSF-UNKNOWN never matches `allow_fsf`); diagnostics
(deprecation warnings) are not reported — use `spdxc_parse()`
directly when they are needed.

One value carries the whole outcome, so the three cases are
unambiguous:

| case | `ok` | `error` | `first_violation` |
| ---- | ---- | ------- | ----------------- |
| success | 1 | `SPDXC_OK` | `""` |
| policy violation | 0 | `SPDXC_OK` | first violating license id, first-seen order |
| parse failure | 0 | the parse error code | `""` (with `offset` and `message` set) |

`first_violation` is copied into a fixed buffer; a very long id (a
long `DocumentRef-...:LicenseRef-...` string) is truncated, like the
diagnostic messages elsewhere in this library. When the expression
violates the policy but the violating id could not be collected
(allocation failure while collecting), `first_violation` is empty;
the violation itself is still reported (`ok == 0`,
`error == SPDXC_OK`).

Before (core API) and after (easy layer) for the same check:

```c
/* Core API: parse, check the error, evaluate, free. */
spdxc_expr *expr = NULL;
spdxc_parse_error err;
if (spdxc_parse("MIT OR Apache-2.0", NULL, &expr, &err) != SPDXC_OK)
    return 1; /* err.message, err.offset */
spdxc_policy policy = { .allow_osi = 1 };
int ok = spdxc_policy_eval(expr, &policy);
spdxc_expr_free(expr);

/* Easy layer: the same check, with the first violation included. */
spdxc_verdict v = spdxc_eval("MIT OR Apache-2.0",
                              spdxc_policy_osi_only(), NULL);
int ok = v.ok; /* v.first_violation names the violator on failure */
```

### Policy presets

```c
const spdxc_policy *spdxc_policy_osi_only(void);
const spdxc_policy *spdxc_policy_fsf_libre_only(void);
const spdxc_policy *spdxc_policy_osi_and_fsf_libre(void);
```

Ready-made policies for the common cases. Each returns a pointer to
a static constant policy; never modify it. To tweak a preset, copy it
into a local struct first:

```c
spdxc_policy policy = *spdxc_policy_osi_only();
policy.allow_licenseref = 1;
```

The presets carry no allow/deny lists (`allow == NULL`,
`deny == NULL`); they restrict only through the property
predicates, which AND with the (absent) allowlist exactly as in the
core policy semantics. `spdxc_policy_osi_and_fsf_libre()` requires
both: a license must be OSI-approved AND FSF-libre, so `0BSD`
(OSI-approved, FSF-unevaluated) fails it.

### SPDXC_TRY

```c
#define SPDXC_TRY(call) /* ... */
```

Error plumbing for user code. Evaluates `call`, which must be an
expression of type `spdxc_error`, and when the result is not
`SPDXC_OK`, returns it from the enclosing function.

WARNING — control flow: this is the one macro in this layer that
returns from the caller's function. The enclosing function MUST
return `spdxc_error` (or an integer type). Do not use it in a `void`
function, in a function returning a pointer, or inside an
expression. `call` is evaluated exactly once. Typical use:

```c
spdxc_error load(spdxc_expr **out) {
    SPDXC_TRY(spdxc_parse("MIT OR Apache-2.0", NULL, out, NULL));
    /* ... use *out ... */
    return SPDXC_OK;
}
```

### SPDXC_ID_LIST

```c
#define SPDXC_ID_LIST(name, ...) /* ... */
```

Declares a `NULL`-terminated list of license ids for the
allow/deny fields of `spdxc_policy`. Expands to a plain static
array declaration — no allocation, no hidden state, no control
flow:

```c
SPDXC_ID_LIST(allow, "MIT", "Apache-2.0");
spdxc_policy policy = { .allow = allow };
```

At least one id is required. The list has static storage duration,
so it may be declared inside a function and used for as long as the
policy needs it.
