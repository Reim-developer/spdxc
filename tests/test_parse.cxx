/* spdxc parse tests: valid/invalid expressions, error positions,
 * diagnostics, accessors, canonical form, allocator behaviour. */
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#include "spdxc.h"

namespace {

spdxc_expr *ParseOk(const char *input) {
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    spdxc_error rc = spdxc_parse(input, NULL, &expr, &err);
    EXPECT_EQ(rc, SPDXC_OK) << "input: " << input << " err: " << err.message
                            << " at " << err.offset;
    return expr;
}

void ExpectError(const char *input, spdxc_error code, size_t offset) {
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    spdxc_error rc = spdxc_parse(input, NULL, &expr, &err);
    EXPECT_EQ(rc, code) << "input: " << input;
    EXPECT_EQ(expr, nullptr);
    EXPECT_EQ(err.code, code);
    EXPECT_EQ(err.offset, offset)
        << "input: " << input << " msg: " << err.message;
}

std::string Canonical(const char *input) {
    spdxc_expr *expr = ParseOk(input);
    std::string out;
    if (expr != NULL) {
        char *s = spdxc_expr_to_string(expr, NULL);
        EXPECT_NE(s, nullptr) << "input: " << input;
        if (s != NULL) {
            out = s;
            free(s);
        }
        spdxc_expr_free(expr);
    }
    return out;
}

struct ValidCase {
    const char *input;
    const char *canonical;
    size_t diags;
};

TEST(ParseTest, ValidExpressions) {
    static const ValidCase cases[] = {
        { "MIT", "MIT", 0 },
        { "mit", "MIT", 0 },
        { "Mit", "MIT", 0 },
        { "0BSD", "0BSD", 0 },
        { "MIT OR Apache-2.0", "MIT OR Apache-2.0", 0 },
        { "MIT AND BSD-3-Clause", "MIT AND BSD-3-Clause", 0 },
        { "MIT OR Apache-2.0 AND BSD-3-Clause",
          "MIT OR Apache-2.0 AND BSD-3-Clause", 0 },
        { "(MIT OR Apache-2.0) AND BSD-3-Clause",
          "(MIT OR Apache-2.0) AND BSD-3-Clause", 0 },
        { "MIT AND (Apache-2.0 OR BSD-3-Clause)",
          "MIT AND (Apache-2.0 OR BSD-3-Clause)", 0 },
        { "GPL-2.0-only WITH Classpath-exception-2.0",
          "GPL-2.0-only WITH Classpath-exception-2.0", 0 },
        { "GPL-2.0-only WITH Classpath-exception-2.0 AND MIT",
          "GPL-2.0-only WITH Classpath-exception-2.0 AND MIT", 0 },
        { "(MIT) WITH Classpath-exception-2.0",
          "MIT WITH Classpath-exception-2.0", 0 },
        { "MIT+", "MIT+", 1 },
        { "GPL-2.0", "GPL-2.0", 1 },
        { "GPL-2.0+", "GPL-2.0+", 2 },
        { "LicenseRef-Proprietary", "LicenseRef-Proprietary", 0 },
        { "licenseref-foo", "LicenseRef-foo", 0 },
        { "DocumentRef-doc:LicenseRef-X", "DocumentRef-doc:LicenseRef-X", 0 },
        { "MIT OR (MIT AND Apache-2.0)", "MIT OR MIT AND Apache-2.0", 0 },
        { "  MIT   OR\tApache-2.0\n", "MIT OR Apache-2.0", 0 },
        { "(MIT)", "MIT", 0 },
        { "((MIT OR Apache-2.0))", "MIT OR Apache-2.0", 0 },
        { "MIT WITH GPL-3.0-linking-exception",
          "MIT WITH GPL-3.0-linking-exception", 0 },
        { "MIT WITH Nokia-Qt-exception-1.1",
          "MIT WITH Nokia-Qt-exception-1.1", 1 },
        { "MIT AND MIT", "MIT AND MIT", 0 },
    };
    for (const ValidCase &c : cases) {
        spdxc_expr *expr = ParseOk(c.input);
        ASSERT_NE(expr, nullptr) << "input: " << c.input;
        EXPECT_EQ(spdxc_expr_diag_count(expr), c.diags)
            << "input: " << c.input;
        EXPECT_EQ(Canonical(c.input), c.canonical) << "input: " << c.input;
        spdxc_expr_free(expr);
    }
}

TEST(ParseTest, TreeAccessors) {
    spdxc_expr *expr = ParseOk("MIT OR Apache-2.0 AND BSD-3-Clause");
    ASSERT_NE(expr, nullptr);
    const spdxc_node *root = spdxc_expr_root(expr);
    ASSERT_NE(root, nullptr);
    EXPECT_EQ(spdxc_node_get_kind(root), SPDXC_NODE_OR);
    const spdxc_node *left = spdxc_node_left(root);
    const spdxc_node *right = spdxc_node_right(root);
    ASSERT_NE(left, nullptr);
    ASSERT_NE(right, nullptr);
    EXPECT_EQ(spdxc_node_get_kind(left), SPDXC_NODE_LICENSE);
    EXPECT_STREQ(spdxc_node_license_id(left), "MIT");
    EXPECT_EQ(spdxc_node_or_later(left), 0);
    EXPECT_EQ(spdxc_node_get_kind(right), SPDXC_NODE_AND);
    EXPECT_EQ(spdxc_node_left(right) != nullptr, true);
    EXPECT_STREQ(spdxc_node_license_id(spdxc_node_left(right)),
                 "Apache-2.0");
    EXPECT_STREQ(spdxc_node_license_id(spdxc_node_right(right)),
                 "BSD-3-Clause");
    EXPECT_EQ(spdxc_node_license_id(root), nullptr);
    EXPECT_EQ(spdxc_node_exception_id(root), nullptr);
    EXPECT_EQ(spdxc_node_display(root), nullptr);
    spdxc_expr_free(expr);

    expr = ParseOk("GPL-2.0-only WITH LLVM-exception");
    ASSERT_NE(expr, nullptr);
    root = spdxc_expr_root(expr);
    EXPECT_EQ(spdxc_node_get_kind(root), SPDXC_NODE_WITH);
    EXPECT_STREQ(spdxc_node_exception_id(root), "LLVM-exception");
    ASSERT_NE(spdxc_node_left(root), nullptr);
    EXPECT_STREQ(spdxc_node_license_id(spdxc_node_left(root)),
                 "GPL-2.0-only");
    spdxc_expr_free(expr);

    expr = ParseOk("DocumentRef-doc:LicenseRef-X");
    ASSERT_NE(expr, nullptr);
    root = spdxc_expr_root(expr);
    EXPECT_EQ(spdxc_node_get_kind(root), SPDXC_NODE_LICENSEREF);
    EXPECT_STREQ(spdxc_node_doc_ref(root), "doc");
    EXPECT_STREQ(spdxc_node_ref(root), "X");
    EXPECT_STREQ(spdxc_node_display(root), "DocumentRef-doc:LicenseRef-X");
    spdxc_expr_free(expr);

    expr = ParseOk("MIT+");
    ASSERT_NE(expr, nullptr);
    root = spdxc_expr_root(expr);
    EXPECT_EQ(spdxc_node_or_later(root), 1);
    EXPECT_STREQ(spdxc_node_display(root), "MIT+");
    spdxc_expr_free(expr);
}

TEST(ParseTest, Diagnostics) {
    spdxc_expr *expr = ParseOk("GPL-2.0+");
    ASSERT_NE(expr, nullptr);
    ASSERT_EQ(spdxc_expr_diag_count(expr), 2u);
    const spdxc_diag *d0 = spdxc_expr_diag(expr, 0);
    const spdxc_diag *d1 = spdxc_expr_diag(expr, 1);
    ASSERT_NE(d0, nullptr);
    ASSERT_NE(d1, nullptr);
    EXPECT_EQ(d0->kind, SPDXC_DIAG_DEPRECATED_LICENSE);
    EXPECT_EQ(d0->offset, 0u);
    EXPECT_NE(strstr(d0->message, "GPL-2.0"), nullptr);
    EXPECT_EQ(d1->kind, SPDXC_DIAG_DEPRECATED_PLUS);
    EXPECT_EQ(d1->offset, 7u);
    EXPECT_EQ(spdxc_expr_diag(expr, 2), nullptr);
    spdxc_expr_free(expr);

    expr = ParseOk("MIT WITH Nokia-Qt-exception-1.1");
    ASSERT_NE(expr, nullptr);
    ASSERT_EQ(spdxc_expr_diag_count(expr), 1u);
    EXPECT_EQ(spdxc_expr_diag(expr, 0)->kind,
              SPDXC_DIAG_DEPRECATED_EXCEPTION);
    EXPECT_EQ(spdxc_expr_diag(expr, 0)->offset, 9u);
    spdxc_expr_free(expr);
}

TEST(ParseTest, InvalidExpressions) {
    ExpectError("", SPDXC_ERR_EMPTY, 0);
    ExpectError("   \t\n", SPDXC_ERR_EMPTY, 0);
    ExpectError("FooBar", SPDXC_ERR_UNKNOWN_LICENSE, 0);
    ExpectError("MIT AND FooBar", SPDXC_ERR_UNKNOWN_LICENSE, 8);
    ExpectError("MIT WITH Unknown-Exc", SPDXC_ERR_UNKNOWN_EXCEPTION, 9);
    ExpectError("(", SPDXC_ERR_SYNTAX, 1);
    ExpectError(")", SPDXC_ERR_SYNTAX, 0);
    ExpectError("()", SPDXC_ERR_SYNTAX, 1);
    ExpectError("MIT)", SPDXC_ERR_SYNTAX, 3);
    ExpectError("(MIT", SPDXC_ERR_SYNTAX, 4);
    ExpectError("MIT OR (Apache-2.0", SPDXC_ERR_SYNTAX, 18);
    ExpectError("MIT AND", SPDXC_ERR_SYNTAX, 7);
    ExpectError("MIT OR", SPDXC_ERR_SYNTAX, 6);
    ExpectError("MIT OR MIT OR", SPDXC_ERR_SYNTAX, 13);
    ExpectError("AND MIT", SPDXC_ERR_SYNTAX, 0);
    ExpectError("MIT AND AND BSD-3-Clause", SPDXC_ERR_SYNTAX, 8);
    ExpectError("MIT WITH", SPDXC_ERR_SYNTAX, 8);
    ExpectError("MIT WITH AND", SPDXC_ERR_SYNTAX, 9);
    ExpectError("MIT WITH Classpath-exception-2.0 WITH LLVM-exception",
                SPDXC_ERR_SYNTAX, 33);
    ExpectError("LicenseRef-", SPDXC_ERR_SYNTAX, 0);
    ExpectError("DocumentRef-foo", SPDXC_ERR_SYNTAX, 15);
    ExpectError("DocumentRef-foo:MIT", SPDXC_ERR_SYNTAX, 16);
    ExpectError("DocumentRef-:LicenseRef-X", SPDXC_ERR_SYNTAX, 0);
    ExpectError("MIT +", SPDXC_ERR_SYNTAX, 4);
    ExpectError("MIT+Apache", SPDXC_ERR_SYNTAX, 4);
    ExpectError("MIT and Apache-2.0", SPDXC_ERR_SYNTAX, 4);
    ExpectError("MIT BSD-3-Clause", SPDXC_ERR_SYNTAX, 4);
    ExpectError("!", SPDXC_ERR_SYNTAX, 0);
    ExpectError("_foo", SPDXC_ERR_SYNTAX, 0);
    ExpectError("MIT\xc3\xa9", SPDXC_ERR_SYNTAX, 3);
    ExpectError("LicenseRef-foo_bar", SPDXC_ERR_SYNTAX, 14);
}

TEST(ParseTest, NestingDepthCap) {
    std::string deep_ok(64, '(');
    deep_ok += "MIT";
    deep_ok += std::string(64, ')');
    spdxc_expr *expr = ParseOk(deep_ok.c_str());
    ASSERT_NE(expr, nullptr);
    EXPECT_EQ(Canonical(deep_ok.c_str()), "MIT");
    spdxc_expr_free(expr);

    std::string too_deep(65, '(');
    too_deep += "MIT";
    too_deep += std::string(65, ')');
    ExpectError(too_deep.c_str(), SPDXC_ERR_SYNTAX, 64);
}

TEST(ParseTest, InvalidArguments) {
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    EXPECT_EQ(spdxc_parse(NULL, NULL, &expr, &err), SPDXC_ERR_INVALID);
    EXPECT_EQ(err.code, SPDXC_ERR_INVALID);
    EXPECT_EQ(spdxc_parse("MIT", NULL, NULL, &err), SPDXC_ERR_INVALID);
    /* NULL error struct is fine. */
    EXPECT_EQ(spdxc_parse("MIT", NULL, &expr, NULL), SPDXC_OK);
    ASSERT_NE(expr, nullptr);
    spdxc_expr_free(expr);
    spdxc_expr_free(NULL);
    EXPECT_EQ(spdxc_expr_root(NULL), nullptr);
    EXPECT_EQ(spdxc_expr_diag_count(NULL), 0u);
    EXPECT_EQ(spdxc_expr_diag(NULL, 0), nullptr);
    EXPECT_EQ(spdxc_expr_to_string(NULL, NULL), nullptr);
}

TEST(ParseTest, NullAllocatorFunctionPointer) {
    spdxc_allocator bad;
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    bad.alloc = NULL;
    bad.realloc = NULL;
    bad.free = NULL;
    bad.ctx = NULL;
    EXPECT_EQ(spdxc_parse("MIT", &bad, &expr, &err), SPDXC_ERR_INVALID);
    EXPECT_EQ(expr, nullptr);
}

/* Counting allocator: proves the library routes every allocation through
 * the provided allocator and frees everything it allocated. */
struct CountingCtx {
    size_t allocs;
    size_t frees;
    size_t fail_after; /* SIZE_MAX = never fail */
};

void *CountingAlloc(size_t size, void *ctx) {
    CountingCtx *c = static_cast<CountingCtx *>(ctx);
    if (c->allocs - c->frees >= c->fail_after) {
        return NULL;
    }
    c->allocs++;
    return malloc(size == 0 ? 1 : size);
}

void *CountingRealloc(void *ptr, size_t size, void *ctx) {
    CountingCtx *c = static_cast<CountingCtx *>(ctx);
    if (ptr == NULL) {
        return CountingAlloc(size, ctx);
    }
    if (size == 0) {
        free(ptr);
        c->frees++;
        return NULL;
    }
    /* realloc frees the old block and allocates a new one. */
    c->frees++;
    c->allocs++;
    return realloc(ptr, size);
}

void CountingFree(void *ptr, void *ctx) {
    CountingCtx *c = static_cast<CountingCtx *>(ctx);
    if (ptr == NULL) {
        return;
    }
    c->frees++;
    free(ptr);
}

TEST(ParseTest, CountingAllocatorNoLeak) {
    CountingCtx ctx;
    ctx.allocs = 0;
    ctx.frees = 0;
    ctx.fail_after = static_cast<size_t>(-1);
    spdxc_allocator alloc;
    alloc.alloc = CountingAlloc;
    alloc.realloc = CountingRealloc;
    alloc.free = CountingFree;
    alloc.ctx = &ctx;
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    EXPECT_EQ(spdxc_parse("MIT OR (Apache-2.0 AND GPL-2.0+)", &alloc, &expr,
                          &err),
              SPDXC_OK);
    ASSERT_NE(expr, nullptr);
    EXPECT_GT(ctx.allocs, 0u);
    spdxc_expr_free(expr);
    EXPECT_EQ(ctx.allocs, ctx.frees);
}

/* A failed parse must free the root it built: the trailing-input
 * failure happens after a complete parse, so the root is only
 * attached to the expression on success. */
TEST(ParseTest, FailedParseFreesTheRoot) {
    static const char *inputs[] = {
        "MIT O",
        "MIT AN0 AND BSD-3-Clause AND 0D Apache-2.0 AND BSD-3-Clause AND 0BSD",
    };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        CountingCtx ctx;
        ctx.allocs = 0;
        ctx.frees = 0;
        ctx.fail_after = static_cast<size_t>(-1);
        spdxc_allocator alloc;
        alloc.alloc = CountingAlloc;
        alloc.realloc = CountingRealloc;
        alloc.free = CountingFree;
        alloc.ctx = &ctx;
        spdxc_expr *expr = NULL;
        spdxc_parse_error err;
        EXPECT_EQ(spdxc_parse(inputs[i], &alloc, &expr, &err),
                  SPDXC_ERR_SYNTAX)
            << "input: " << inputs[i];
        EXPECT_EQ(expr, nullptr) << "input: " << inputs[i];
        EXPECT_GT(ctx.allocs, 0u) << "input: " << inputs[i];
        EXPECT_EQ(ctx.allocs, ctx.frees) << "input: " << inputs[i];
    }
    /* Control: a successful parse freed normally is balanced too. */
    {
        CountingCtx ctx;
        ctx.allocs = 0;
        ctx.frees = 0;
        ctx.fail_after = static_cast<size_t>(-1);
        spdxc_allocator alloc;
        alloc.alloc = CountingAlloc;
        alloc.realloc = CountingRealloc;
        alloc.free = CountingFree;
        alloc.ctx = &ctx;
        spdxc_expr *expr = NULL;
        spdxc_parse_error err;
        EXPECT_EQ(spdxc_parse("MIT", &alloc, &expr, &err), SPDXC_OK);
        ASSERT_NE(expr, nullptr);
        spdxc_expr_free(expr);
        EXPECT_EQ(ctx.allocs, ctx.frees);
    }
}

TEST(ParseTest, FailingAllocatorReportsNospace) {
    CountingCtx ctx;
    ctx.allocs = 0;
    ctx.frees = 0;
    ctx.fail_after = 0; /* fail the very first allocation */
    spdxc_allocator alloc;
    alloc.alloc = CountingAlloc;
    alloc.realloc = CountingRealloc;
    alloc.free = CountingFree;
    alloc.ctx = &ctx;
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    EXPECT_EQ(spdxc_parse("MIT", &alloc, &expr, &err), SPDXC_ERR_NOSPACE);
    EXPECT_EQ(expr, nullptr);
    EXPECT_EQ(err.code, SPDXC_ERR_NOSPACE);
}

TEST(ParseTest, ToStringWithCustomAllocator) {
    CountingCtx ctx;
    ctx.allocs = 0;
    ctx.frees = 0;
    ctx.fail_after = static_cast<size_t>(-1);
    spdxc_allocator alloc;
    alloc.alloc = CountingAlloc;
    alloc.realloc = CountingRealloc;
    alloc.free = CountingFree;
    alloc.ctx = &ctx;
    spdxc_expr *expr = ParseOk("MIT OR Apache-2.0");
    ASSERT_NE(expr, nullptr);
    size_t before = ctx.allocs;
    char *s = spdxc_expr_to_string(expr, &alloc);
    ASSERT_NE(s, nullptr);
    EXPECT_STREQ(s, "MIT OR Apache-2.0");
    EXPECT_GT(ctx.allocs, before);
    alloc.free(s, alloc.ctx);
    spdxc_expr_free(expr);
    EXPECT_EQ(ctx.allocs, ctx.frees);
}

} /* namespace */
