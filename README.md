# spdxc

spdxc is a C99 library for SPDX license expressions: parse, validate, and
evaluate them against a license policy. License and exception tables are
generated from the official SPDX License List (version 3.29.0).

Licensed under the Apache License, Version 2.0. See [LICENSE](LICENSE)
for the license text and [NOTICE](NOTICE) for attribution notices.

## Quick start

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/spdxc-check "MIT OR Apache-2.0"
./build/spdxc-check --allow MIT,Apache-2.0 --deny GPL-3.0-only "MIT AND GPL-3.0-only"
```

## Features

- Parse SPDX license expressions (SPDX spec Annex D) into an expression tree
- Validation with error positions: unknown license/exception ids, syntax errors
- Diagnostics for deprecated license ids, deprecated exception ids, and the deprecated `+` suffix
- Policy evaluation: allowlist/denylist, LicenseRef rule, AND/OR/WITH semantics
- License metadata and policy by property: canonical name, OSI approval, tri-state FSF libre status, deprecation; allow/deny OSI-approved and FSF-libre licenses
- Boolean simplification and equivalence: minimal DNF, canonical form comparison
- Generated license/exception tables from the official SPDX License List
- Ergonomics layer (`spdxc/easy.h`): one-shot evaluation, policy presets, `SPDXC_TRY` — cross-platform C99, no hidden ownership
- Pluggable allocator, caller-owned memory, no dependencies
- Fuzzed with libFuzzer (parse + simplify targets); see [docs/fuzzing.md](docs/fuzzing.md)

See [docs/api.md](docs/api.md) for the API reference and
[docs/stability.md](docs/stability.md) for the 1.x API stability guarantee.
