/* Corpus replay: run every seed file through the library.
 *
 * Usage: spdxc_corpus_replay <parse|simplify> <file> ...
 *
 * "parse" feeds each file to spdxc_parse. "simplify" additionally
 * simplifies a successfully parsed expression and checks the same
 * invariants as fuzz/fuzz_simplify.c: simplification is idempotent
 * (same canonical string twice) and equivalent to the original.
 *
 * Exits 0 only when every file was processed without a violation.
 * A crash fails the test by itself (the process dies nonzero).
 * Files are read as bytes and NUL-terminated before parsing, so a
 * seed may contain NUL or non-ASCII bytes; the parser then sees the
 * truncated prefix, exactly as the libFuzzer targets do.
 *
 * Plain ISO C99 only: no POSIX calls, no VLAs, no compound literals,
 * no designated initializers, only constant static initializers, so
 * this builds under MSVC on Windows CI as well as gcc/clang.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spdxc.h"

/* A corpus seed larger than this is rejected, not read. Seeds are
 * small by design; the cap only stops a stray huge file from
 * eating memory in a test run. */
#define MAX_SEED_SIZE (16u * 1024u * 1024u)

/* Read a whole file as bytes into a NUL-terminated buffer. Returns
 * NULL on any error (unreadable, oversize, allocation failure);
 * the caller frees the result. */
static char *read_file(const char *path, size_t *out_size) {
    FILE *fp = fopen(path, "rb");
    char *buf = NULL;
    size_t size = 0;
    size_t cap = 0;
    size_t n = 0;
    char chunk[4096];

    if (fp == NULL) {
        return NULL;
    }
    for (;;) {
        n = fread(chunk, 1, sizeof(chunk), fp);
        if (n == 0) {
            break;
        }
        if (size > MAX_SEED_SIZE - n) {
            fclose(fp);
            free(buf);
            return NULL;
        }
        if (size + n + 1 > cap) {
            size_t next = cap == 0 ? 256 : cap * 2;
            char *grown = NULL;
            while (next < size + n + 1) {
                next *= 2;
            }
            grown = (char *)realloc(buf, next);
            if (grown == NULL) {
                fclose(fp);
                free(buf);
                return NULL;
            }
            buf = grown;
            cap = next;
        }
        memcpy(buf + size, chunk, n);
        size += n;
    }
    if (ferror(fp)) {
        fclose(fp);
        free(buf);
        return NULL;
    }
    fclose(fp);
    if (buf == NULL) {
        buf = (char *)malloc(1);
        if (buf == NULL) {
            return NULL;
        }
    }
    buf[size] = '\0';
    *out_size = size;
    return buf;
}

static int check_simplify(const char *path, spdxc_expr *expr) {
    spdxc_expr *once = spdxc_expr_simplify(expr, NULL);
    char *first = NULL;
    spdxc_expr *twice = NULL;
    char *second = NULL;
    int ok = 1;

    if (once == NULL) {
        return 1;
    }
    first = spdxc_expr_to_string(once, NULL);
    twice = spdxc_expr_simplify(once, NULL);
    if (twice != NULL) {
        second = spdxc_expr_to_string(twice, NULL);
    }
    if (first != NULL && second != NULL && strcmp(first, second) != 0) {
        fprintf(stderr, "%s: simplify is not idempotent: '%s' vs '%s'\n",
                path, first, second);
        ok = 0;
    }
    if (spdxc_expr_equivalent(expr, once) != 1) {
        fprintf(stderr, "%s: simplified expression is not equivalent\n",
                path);
        ok = 0;
    }
    free(first);
    free(second);
    spdxc_expr_free(twice);
    spdxc_expr_free(once);
    return ok;
}

int main(int argc, char **argv) {
    int simplify = 0;
    int files = 0;
    int parsed = 0;
    int simplified = 0;
    int failed = 0;
    int i = 0;

    if (argc < 3) {
        fprintf(stderr, "usage: %s <parse|simplify> <file> ...\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "simplify") == 0) {
        simplify = 1;
    } else if (strcmp(argv[1], "parse") != 0) {
        fprintf(stderr, "usage: %s <parse|simplify> <file> ...\n", argv[0]);
        return 1;
    }

    for (i = 2; i < argc; i++) {
        char *input = NULL;
        size_t size = 0;
        spdxc_expr *expr = NULL;
        spdxc_parse_error err;

        input = read_file(argv[i], &size);
        if (input == NULL) {
            fprintf(stderr, "%s: cannot read\n", argv[i]);
            failed = 1;
            continue;
        }
        files++;
        if (spdxc_parse(input, NULL, &expr, &err) != SPDXC_OK) {
            free(input);
            continue;
        }
        parsed++;
        if (simplify) {
            if (check_simplify(argv[i], expr)) {
                simplified++;
            } else {
                failed = 1;
            }
        }
        spdxc_expr_free(expr);
        free(input);
    }

    printf("%d files, %d parsed, %d simplified\n", files, parsed,
           simplified);
    return failed ? 1 : 0;
}
