/* spdxc easy-layer tests: one-shot evaluation, policy presets,
 * SPDXC_TRY, SPDXC_ID_LIST, and the no-leak guarantee of spdxc_eval. */
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>

#include "spdxc.h"

namespace {

TEST(EasyTest, EvalSuccess) {
    /* NULL policy means "allow all": a valid expression satisfies. */
    spdxc_verdict v = spdxc_eval("MIT OR Apache-2.0", NULL, NULL);
    EXPECT_EQ(v.ok, 1);
    EXPECT_EQ(v.error, SPDXC_OK);
    EXPECT_EQ(v.offset, 0u);
    EXPECT_STREQ(v.message, "");
    EXPECT_STREQ(v.first_violation, "");
    /* With the OSI preset: MIT satisfies. */
    v = spdxc_eval("MIT", spdxc_policy_osi_only(), NULL);
    EXPECT_EQ(v.ok, 1);
    EXPECT_EQ(v.error, SPDXC_OK);
    EXPECT_STREQ(v.first_violation, "");
    /* A deprecated id is a warning, not an error: it still satisfies,
     * and the verdict carries no diagnostics. */
    v = spdxc_eval("GPL-2.0", NULL, NULL);
    EXPECT_EQ(v.ok, 1);
    EXPECT_EQ(v.error, SPDXC_OK);
}

TEST(EasyTest, EvalViolationNamesFirstViolator) {
    /* Allowlist policy: only MIT is allowed. */
    static const char *const allow[] = { "MIT", NULL };
    spdxc_policy policy = {};
    policy.allow = allow;
    spdxc_verdict v = spdxc_eval("MIT AND GPL-3.0-only", &policy, NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_OK); /* parsed: this is a violation, not a parse failure */
    EXPECT_STREQ(v.first_violation, "GPL-3.0-only");
    /* A LicenseRef that the policy does not allow. */
    v = spdxc_eval("LicenseRef-Proprietary", spdxc_policy_osi_only(),
                   NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_OK);
    EXPECT_STREQ(v.first_violation, "LicenseRef-Proprietary");
}

TEST(EasyTest, EvalParseFailure) {
    spdxc_verdict v = spdxc_eval("MIT O", NULL, NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_ERR_SYNTAX);
    EXPECT_GT(v.offset, 0u);
    EXPECT_STRNE(v.message, "");
    EXPECT_STREQ(v.first_violation, "");
    /* Unknown license id. */
    v = spdxc_eval("FooBar", NULL, NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_ERR_UNKNOWN_LICENSE);
    EXPECT_STRNE(v.message, "");
    /* Empty input. */
    v = spdxc_eval("", NULL, NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_ERR_EMPTY);
    /* NULL input: invalid argument, not a crash. */
    v = spdxc_eval(NULL, NULL, NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_ERR_INVALID);
    EXPECT_EQ(v.offset, 0u);
    EXPECT_STRNE(v.message, "");
}

TEST(EasyTest, Presets) {
    ASSERT_NE(spdxc_policy_osi_only(), nullptr);
    ASSERT_NE(spdxc_policy_fsf_libre_only(), nullptr);
    ASSERT_NE(spdxc_policy_osi_and_fsf_libre(), nullptr);
    EXPECT_NE(spdxc_policy_osi_only(), spdxc_policy_fsf_libre_only());
    EXPECT_NE(spdxc_policy_osi_only(), spdxc_policy_osi_and_fsf_libre());
    EXPECT_NE(spdxc_policy_fsf_libre_only(),
              spdxc_policy_osi_and_fsf_libre());

    /* OSI preset: MIT (OSI-approved) passes, JSON (not OSI-approved)
     * fails. */
    EXPECT_EQ(spdxc_eval("MIT", spdxc_policy_osi_only(), NULL).ok, 1);
    EXPECT_EQ(spdxc_eval("JSON", spdxc_policy_osi_only(), NULL).ok, 0);
    /* FSF preset: MIT (FSF-libre) passes, JSON (FSF not libre) fails,
     * 0BSD (FSF-UNKNOWN) fails — UNKNOWN never matches. */
    EXPECT_EQ(spdxc_eval("MIT", spdxc_policy_fsf_libre_only(), NULL).ok,
              1);
    EXPECT_EQ(spdxc_eval("JSON", spdxc_policy_fsf_libre_only(), NULL).ok,
              0);
    spdxc_verdict v =
        spdxc_eval("0BSD", spdxc_policy_fsf_libre_only(), NULL);
    EXPECT_EQ(v.ok, 0);
    EXPECT_EQ(v.error, SPDXC_OK);
    EXPECT_STREQ(v.first_violation, "0BSD");
    /* OSI+FSF preset: MIT passes both; 0BSD is OSI-approved but
     * FSF-unevaluated, so it fails the conjunction. */
    EXPECT_EQ(spdxc_eval("MIT", spdxc_policy_osi_and_fsf_libre(), NULL).ok,
              1);
    EXPECT_EQ(spdxc_eval("0BSD", spdxc_policy_osi_and_fsf_libre(), NULL).ok,
              0);
    EXPECT_EQ(spdxc_eval("JSON", spdxc_policy_osi_and_fsf_libre(), NULL).ok,
              0);
    /* A preset is a static constant: copy it to tweak it. */
    spdxc_policy tweaked = *spdxc_policy_osi_only();
    tweaked.allow_licenseref = 1;
    EXPECT_EQ(spdxc_eval("LicenseRef-Proprietary", &tweaked, NULL).ok, 1);
}

/* SPDXC_TRY helpers: the macro must return the error from the
 * enclosing function on failure and fall through on success. */
spdxc_error TryParseOk(spdxc_expr **out) {
    SPDXC_TRY(spdxc_parse("MIT", NULL, out, NULL));
    return SPDXC_OK;
}

spdxc_error TryParseFail(spdxc_expr **out) {
    SPDXC_TRY(spdxc_parse("MIT O", NULL, out, NULL));
    return SPDXC_OK; /* unreachable: TRY returns on the parse error */
}

TEST(EasyTest, TryPropagatesError) {
    spdxc_expr *expr = NULL;
    EXPECT_EQ(TryParseOk(&expr), SPDXC_OK);
    ASSERT_NE(expr, nullptr);
    spdxc_expr_free(expr);
    expr = NULL;
    EXPECT_EQ(TryParseFail(&expr), SPDXC_ERR_SYNTAX);
    EXPECT_EQ(expr, nullptr);
}

TEST(EasyTest, IdListMacro) {
    SPDXC_ID_LIST(allow, "MIT", "Apache-2.0");
    /* NULL-terminated: the list ends after the two ids. */
    EXPECT_STREQ(allow[0], "MIT");
    EXPECT_STREQ(allow[1], "Apache-2.0");
    EXPECT_EQ(allow[2], nullptr);
    spdxc_policy policy = {};
    policy.allow = allow;
    EXPECT_EQ(spdxc_eval("MIT", &policy, NULL).ok, 1);
    EXPECT_EQ(spdxc_eval("Apache-2.0", &policy, NULL).ok, 1);
    EXPECT_EQ(spdxc_eval("GPL-3.0-only", &policy, NULL).ok, 0);
}

/* Counting allocator: proves spdxc_eval frees the expression it
 * parses, on both the success and the violation path. */
struct CountingCtx {
    size_t allocs;
    size_t frees;
};

void *CountingAlloc(size_t size, void *ctx) {
    CountingCtx *c = static_cast<CountingCtx *>(ctx);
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

TEST(EasyTest, EvalFreesExpression) {
    CountingCtx ctx;
    ctx.allocs = 0;
    ctx.frees = 0;
    spdxc_allocator alloc;
    alloc.alloc = CountingAlloc;
    alloc.realloc = CountingRealloc;
    alloc.free = CountingFree;
    alloc.ctx = &ctx;

    spdxc_verdict v = spdxc_eval("MIT OR (Apache-2.0 AND GPL-2.0+)",
                                 NULL, &alloc);
    EXPECT_EQ(v.ok, 1);
    EXPECT_GT(ctx.allocs, 0u);
    EXPECT_EQ(ctx.allocs, ctx.frees);

    /* Violation path: the violating-id collection also allocates, and
     * it must be freed too. */
    static const char *const deny_ids[] = { "MIT", NULL };
    spdxc_policy deny = {};
    deny.deny = deny_ids;
    ctx.allocs = 0;
    ctx.frees = 0;
    v = spdxc_eval("MIT", &deny, &alloc);
    EXPECT_EQ(v.ok, 0);
    EXPECT_STREQ(v.first_violation, "MIT");
    EXPECT_GT(ctx.allocs, 0u);
    EXPECT_EQ(ctx.allocs, ctx.frees);
}

} /* namespace */
