# Fuzzing

spdxc is fuzzed with libFuzzer. Two targets cover the input surface:

- `fuzz_parse` — arbitrary bytes fed to `spdxc_parse` as an expression.
  This is the main attack surface: the parser must never crash, hang, or
  leak on hostile input.
- `fuzz_simplify` — arbitrary bytes fed to `spdxc_parse`; when parsing
  succeeds, the result is simplified, simplified again (simplification
  must be idempotent), and checked with `spdxc_expr_equivalent` against
  the original (a simplified expression must be equivalent to its input).

The corpus lives in `fuzz/corpus/`: 34 seeds for parse, 16 for simplify
(valid expressions from the docs and test suite, plus tricky inputs:
deep nesting, very long ids, weird whitespace, truncated input, `WITH` /
`+` / `LicenseRef` spellings, empty input, NUL and high bytes).

## Running locally

Fuzz builds need a clang with compiler-rt runtimes. The wrapper clang at
`~/workspace/clang-18-root/clang` has none, so use system clang:

```sh
cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
  -DSPDXC_FUZZING=ON
cmake --build build-fuzz
./build-fuzz/fuzz_parse fuzz/corpus/parse -max_total_time=60
./build-fuzz/fuzz_simplify fuzz/corpus/simplify -max_total_time=60
```

`SPDXC_FUZZING` is off by default and requires clang; configuring with
any other compiler fails with a clear error. The library itself is
instrumented (`-fsanitize=fuzzer,address`), so any crash or leak aborts
the run and fails CI.

Note: libFuzzer writes coverage-expanding inputs back into the corpus
directory it was given. Run against a copy if you want to keep the
checked-in corpus untouched, or clean up afterwards with
`git clean -f fuzz/corpus/`.

## CI

The `fuzz` job in `.github/workflows/ci.yml` runs on `ubuntu-latest`
with the system clang: it builds with `SPDXC_FUZZING=ON` and runs each
target for 60 seconds against its corpus. Any crash or leak fails the
job. The CI checkout is ephemeral, so the fuzzer's corpus writes there
do not matter.

## Why the live fuzzer is Linux-only

Apple Clang ships no libFuzzer and MSVC has none, so a live fuzzer
cannot run on the macOS or Windows CI jobs. The corpus is not
Linux-only, though: every seed is replayed as an ordinary test on all
three platforms (`corpus_replay_parse` and `corpus_replay_simplify` in
CTest, via the plain-C99 `fuzz/corpus_replay.c` runner). A crash found
on Linux is therefore verified fixed on Windows and macOS too.

## If the fuzzer finds a crash

Keep the reproducer (libFuzzer writes it as `crash-<hash>` in the
working directory), file it with the input bytes, and fix the library
with a regression test that fails on the unfixed code — the same rule as
every other bug in this repo. Do not delete or shrink the reproducer
without adding its shape to the corpus.

## Push note

One seed, `fuzz/corpus/parse/nul-and-high-bytes`, is non-UTF-8. It
cannot go through the `push-files` train (which reads every file as
UTF-8); at train time it needs a browser upload under the owner's
GitHub session, like any binary file, with the blob SHA verified via
the tree API afterwards.
