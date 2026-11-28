# API stability

spdxc 1.0.0 is the stable API. From here on, the public API follows
semantic versioning:

- **1.x is additive only.** New functions, new struct fields (appended),
  new enum values, and new error codes may be added. Nothing public is
  removed or renamed, no function changes its signature, and no struct
  field changes its meaning.
- **Behavior changes only for genuine bugs.** A behavior change must be
  a fix for behavior that contradicts the documented semantics, and it
  is documented as a bug fix in the changelog entry of the release that
  carries it. Leniency is never silently tightened and strictness is
  never silently loosened.
- **The documented deviation stays.** The `WITH` left operand accepting
  a parenthesised expression (`(MIT) WITH Classpath-exception-2.0`) is
  a deliberate, documented deviation from a strict reading of the spec
  ABNF (see `docs/api.md`, WITH section). It is part of the stable
  surface and will not change without a major version bump.
- **Data updates are not API changes.** Regenerating the license and
  exception tables from a newer SPDX License List (new ids, newly
  deprecated ids, new metadata) changes what the tables contain, not
  the API. A license that becomes deprecated keeps parsing and keeps
  its diagnostics; it never becomes an error.

What counts as public API: every declaration under `include/spdxc/`,
the `spdxc-check` command-line interface (flags and exit codes 0/2/3),
and the semantics documented in `docs/api.md`. Everything else
(`src/internal.h`, table layout, generated files) is private and may
change at any time.
