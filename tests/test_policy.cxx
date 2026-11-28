/* spdxc policy tests: allow/deny, AND/OR semantics, WITH, LicenseRef,
 * or-later, violating list. */
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "spdxc.h"

namespace {

struct PolicyBuilder {
    std::vector<const char *> allow;
    std::vector<const char *> deny;
    int allow_licenseref = 0;
    int allow_osi = 0;
    int allow_fsf = 0;
    int deny_osi = 0;
    int deny_fsf = 0;
    spdxc_policy built;

    const spdxc_policy *Build() {
        /* Zero every field first: the struct grew property predicates
         * in v0.3.0, and a partially-initialized policy is garbage. */
        built = spdxc_policy{};
        built.allow = allow.empty() ? NULL : allow.data();
        built.deny = deny.empty() ? NULL : deny.data();
        built.allow_licenseref = allow_licenseref;
        built.allow_osi = allow_osi;
        built.allow_fsf = allow_fsf;
        built.deny_osi = deny_osi;
        built.deny_fsf = deny_fsf;
        return &built;
    }
};

spdxc_expr *ParseOk(const char *input) {
    spdxc_expr *expr = NULL;
    spdxc_parse_error err;
    spdxc_error rc = spdxc_parse(input, NULL, &expr, &err);
    EXPECT_EQ(rc, SPDXC_OK) << "input: " << input << " err: " << err.message;
    return expr;
}

int Eval(const char *input, const spdxc_policy *policy) {
    spdxc_expr *expr = ParseOk(input);
    int result = 0;
    if (expr != NULL) {
        result = spdxc_policy_eval(expr, policy);
        spdxc_expr_free(expr);
    }
    return result;
}

std::vector<std::string> Violating(const char *input,
                                   const spdxc_policy *policy) {
    spdxc_expr *expr = ParseOk(input);
    std::vector<std::string> out;
    if (expr == NULL) {
        return out;
    }
    size_t total = spdxc_policy_violating_licenses(expr, policy, NULL, 0);
    std::vector<const char *> buf(total);
    size_t got = spdxc_policy_violating_licenses(expr, policy, buf.data(),
                                                buf.size());
    EXPECT_EQ(got, total);
    for (const char *s : buf) {
        out.push_back(s);
    }
    spdxc_expr_free(expr);
    return out;
}

TEST(PolicyTest, SingleLicenseAllowDeny) {
    PolicyBuilder b;
    b.allow = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT", b.Build()), 1);
    EXPECT_EQ(Eval("Apache-2.0", b.Build()), 0);
    b.allow.clear();
    b.deny = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT", b.Build()), 0);
    EXPECT_EQ(Eval("Apache-2.0", b.Build()), 1);
    /* No policy at all: allow all. */
    EXPECT_EQ(Eval("MIT", NULL), 1);
    /* Empty allowlist (present but empty) allows nothing. */
    spdxc_policy empty_allow{};
    const char *empty_list[] = { NULL };
    empty_allow.allow = empty_list;
    empty_allow.deny = NULL;
    empty_allow.allow_licenseref = 0;
    EXPECT_EQ(Eval("MIT", &empty_allow), 0);
    /* Deny overrides allow. */
    b.allow = { "MIT", NULL };
    b.deny = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT", b.Build()), 0);
    /* Policy matching is case-insensitive. */
    b.allow = { "mit", NULL };
    b.deny.clear();
    EXPECT_EQ(Eval("MIT", b.Build()), 1);
}

TEST(PolicyTest, AndOrSemantics) {
    PolicyBuilder b;
    b.allow = { "Apache-2.0", NULL };
    EXPECT_EQ(Eval("MIT OR Apache-2.0", b.Build()), 1);
    b.allow = { "GPL-3.0-only", NULL };
    EXPECT_EQ(Eval("MIT OR Apache-2.0", b.Build()), 0);
    b.allow = { "MIT", "Apache-2.0", NULL };
    EXPECT_EQ(Eval("MIT AND Apache-2.0", b.Build()), 1);
    b.allow = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT AND Apache-2.0", b.Build()), 0);
    b.allow = { "MIT", "GPL-3.0-only", NULL };
    EXPECT_EQ(Eval("MIT AND (Apache-2.0 OR GPL-3.0-only)", b.Build()), 1);
    b.allow = { "MIT", "Apache-2.0", NULL };
    EXPECT_EQ(Eval("MIT AND (Apache-2.0 OR GPL-3.0-only)", b.Build()), 1);
    b.allow = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT AND (Apache-2.0 OR GPL-3.0-only)", b.Build()), 0);
}

TEST(PolicyTest, WithIgnoresException) {
    PolicyBuilder b;
    b.allow = { "GPL-2.0-only", NULL };
    EXPECT_EQ(
        Eval("GPL-2.0-only WITH Classpath-exception-2.0", b.Build()), 1);
    b.allow = { "MIT", NULL };
    EXPECT_EQ(
        Eval("GPL-2.0-only WITH Classpath-exception-2.0", b.Build()), 0);
    b.deny = { "GPL-2.0-only", NULL };
    b.allow.clear();
    EXPECT_EQ(
        Eval("GPL-2.0-only WITH Classpath-exception-2.0", b.Build()), 0);
}

TEST(PolicyTest, LicenseRefRule) {
    PolicyBuilder b;
    EXPECT_EQ(Eval("LicenseRef-Proprietary", b.Build()), 0);
    b.allow_licenseref = 1;
    EXPECT_EQ(Eval("LicenseRef-Proprietary", b.Build()), 1);
    /* An allowlist does not cover LicenseRef; only the rule does. */
    b.allow = { "MIT", NULL };
    b.allow_licenseref = 0;
    EXPECT_EQ(Eval("LicenseRef-Proprietary", b.Build()), 0);
    b.allow_licenseref = 1;
    EXPECT_EQ(Eval("LicenseRef-Proprietary", b.Build()), 1);
    /* OR can satisfy through either side. */
    b.allow_licenseref = 0;
    EXPECT_EQ(Eval("MIT OR LicenseRef-X", b.Build()), 1);
    b.allow = { "Apache-2.0", NULL };
    EXPECT_EQ(Eval("MIT OR LicenseRef-X", b.Build()), 0);
    b.allow_licenseref = 1;
    EXPECT_EQ(Eval("MIT OR LicenseRef-X", b.Build()), 1);
}

TEST(PolicyTest, OrLaterEvaluatedOnBaseId) {
    PolicyBuilder b;
    b.allow = { "GPL-2.0", NULL };
    EXPECT_EQ(Eval("GPL-2.0+", b.Build()), 1);
    b.allow = { "GPL-2.0-only", NULL };
    EXPECT_EQ(Eval("GPL-2.0+", b.Build()), 0);
    b.allow.clear();
    b.deny = { "GPL-2.0", NULL };
    EXPECT_EQ(Eval("GPL-2.0+", b.Build()), 0);
}

TEST(PolicyTest, ViolatingList) {
    PolicyBuilder b;
    b.allow = { "MIT", "Apache-2.0", NULL };
    std::vector<std::string> v =
        Violating("MIT AND GPL-3.0-only AND Apache-2.0", b.Build());
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "GPL-3.0-only");
    /* Duplicates are deduped. */
    b.allow = { "MIT", NULL };
    v = Violating("MIT AND GPL-3.0-only AND GPL-3.0-only", b.Build());
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "GPL-3.0-only");
    /* Satisfying expression has no violations. */
    v = Violating("MIT AND MIT", b.Build());
    EXPECT_TRUE(v.empty());
    /* An OR that satisfies overall still lists its failing leaf. */
    v = Violating("MIT OR Apache-2.0", b.Build());
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "Apache-2.0");
    /* LicenseRef appears by display string when denied. */
    b.allow_licenseref = 0;
    v = Violating("MIT AND LicenseRef-X", b.Build());
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "LicenseRef-X");
    /* Cap: total is reported even when out is too small. */
    spdxc_expr *expr = ParseOk("GPL-3.0-only AND MPL-2.0 AND MIT");
    ASSERT_NE(expr, nullptr);
    const spdxc_policy *p = b.Build();
    const char *one[1];
    size_t total = spdxc_policy_violating_licenses(expr, p, one, 1);
    EXPECT_EQ(total, 2u);
    EXPECT_STREQ(one[0], "GPL-3.0-only");
    spdxc_expr_free(expr);
}

TEST(PolicyTest, NullExpr) {
    PolicyBuilder b;
    EXPECT_EQ(spdxc_policy_eval(NULL, b.Build()), 0);
    EXPECT_EQ(spdxc_policy_violating_licenses(NULL, b.Build(), NULL, 0),
              0u);
    EXPECT_EQ(spdxc_policy_eval(NULL, NULL), 0);
}

TEST(PolicyTest, AllowOsi) {
    PolicyBuilder b;
    b.allow_osi = 1;
    EXPECT_EQ(Eval("MIT", b.Build()), 1);
    EXPECT_EQ(Eval("Apache-2.0", b.Build()), 1);
    EXPECT_EQ(Eval("0BSD", b.Build()), 1);
    /* Non-OSI licenses fail, even FSF-unevaluated ones. */
    EXPECT_EQ(Eval("JSON", b.Build()), 0);
    EXPECT_EQ(Eval("FSFULLRWD", b.Build()), 0);
    /* AND/OR compose with the predicate. */
    EXPECT_EQ(Eval("MIT OR JSON", b.Build()), 1);
    EXPECT_EQ(Eval("MIT AND JSON", b.Build()), 0);
    EXPECT_EQ(Eval("JSON OR CC-BY-NC-4.0", b.Build()), 0);
    /* The allowlist still applies alongside the predicate. */
    b.allow = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT", b.Build()), 1);
    EXPECT_EQ(Eval("Apache-2.0", b.Build()), 0);
    /* Deny still wins over the predicate. */
    b.allow.clear();
    b.deny = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT", b.Build()), 0);
    EXPECT_EQ(Eval("Apache-2.0", b.Build()), 1);
}

TEST(PolicyTest, AllowFsf) {
    PolicyBuilder b;
    b.allow_fsf = 1;
    EXPECT_EQ(Eval("MIT", b.Build()), 1);
    EXPECT_EQ(Eval("GPL-3.0-only", b.Build()), 1);
    /* FSF-UNKNOWN must NOT match: 0BSD is OSI-approved but FSF has
     * not evaluated it, so it fails an FSF-libre rule. */
    EXPECT_EQ(Eval("0BSD", b.Build()), 0);
    EXPECT_EQ(Eval("FSFULLRWD", b.Build()), 0);
    /* FSF-not-libre fails. */
    EXPECT_EQ(Eval("JSON", b.Build()), 0);
    EXPECT_EQ(Eval("CC-BY-NC-4.0", b.Build()), 0);
    /* AND/OR compose with the predicate. */
    EXPECT_EQ(Eval("MIT OR 0BSD", b.Build()), 1);
    EXPECT_EQ(Eval("MIT AND 0BSD", b.Build()), 0);
    /* WITH is decided by the license side; or-later by the base id. */
    EXPECT_EQ(
        Eval("GPL-2.0-only WITH Classpath-exception-2.0", b.Build()), 1);
    EXPECT_EQ(Eval("GPL-2.0-only+", b.Build()), 1);
}

TEST(PolicyTest, DenyByProperty) {
    PolicyBuilder b;
    b.deny_osi = 1;
    EXPECT_EQ(Eval("MIT", b.Build()), 0);
    EXPECT_EQ(Eval("JSON", b.Build()), 1);
    EXPECT_EQ(Eval("MIT OR JSON", b.Build()), 1);
    b.deny_osi = 0;
    b.deny_fsf = 1;
    EXPECT_EQ(Eval("MIT", b.Build()), 0);
    EXPECT_EQ(Eval("JSON", b.Build()), 1);
    /* FSF-UNKNOWN is not denied by a deny-FSF rule. */
    EXPECT_EQ(Eval("0BSD", b.Build()), 1);
    /* Deny-by-property wins over an allowlist. */
    b.allow = { "MIT", NULL };
    EXPECT_EQ(Eval("MIT", b.Build()), 0);
}

TEST(PolicyTest, PropertyPredicatesIgnoreLicenseRef) {
    PolicyBuilder b;
    b.allow_osi = 1;
    b.allow_fsf = 1;
    /* A LicenseRef has no metadata; only the LicenseRef rule governs
     * it, never the property predicates. */
    EXPECT_EQ(Eval("LicenseRef-Proprietary", b.Build()), 0);
    b.allow_licenseref = 1;
    EXPECT_EQ(Eval("LicenseRef-Proprietary", b.Build()), 1);
    b.allow_licenseref = 0;
    EXPECT_EQ(Eval("MIT OR LicenseRef-X", b.Build()), 1);
}

TEST(PolicyTest, ViolatingListWithPropertyRule) {
    PolicyBuilder b;
    b.allow_osi = 1;
    std::vector<std::string> v =
        Violating("MIT AND JSON AND Apache-2.0", b.Build());
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "JSON");
    b.allow_osi = 0;
    b.allow_fsf = 1;
    v = Violating("MIT AND 0BSD", b.Build());
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0], "0BSD");
}

} /* namespace */
