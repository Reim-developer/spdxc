/* spdxc simplify/equivalence tests: each simplification law, equivalence
 * positives and negatives, WITH/+ /LicenseRef atoms, deprecated-spelling
 * equivalence, and an exhaustive truth-table cross-check of equivalence
 * (brute-force evaluation over all assignments vs simplify-based
 * equivalence). */
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <set>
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

std::string ToString(const spdxc_expr *expr) {
    std::string out;
    if (expr == NULL) {
        return out;
    }
    char *s = spdxc_expr_to_string(expr, NULL);
    EXPECT_NE(s, nullptr);
    if (s != NULL) {
        out = s;
        free(s);
    }
    return out;
}

std::string Simplify(const char *input) {
    spdxc_expr *expr = ParseOk(input);
    std::string out;
    if (expr != NULL) {
        spdxc_expr *simple = spdxc_expr_simplify(expr, NULL);
        EXPECT_NE(simple, nullptr) << "input: " << input;
        if (simple != NULL) {
            out = ToString(simple);
            spdxc_expr_free(simple);
        }
        spdxc_expr_free(expr);
    }
    return out;
}

void ExpectEquivalent(const char *a, const char *b, int expected) {
    spdxc_expr *ea = ParseOk(a);
    spdxc_expr *eb = ParseOk(b);
    ASSERT_NE(ea, nullptr) << "input: " << a;
    ASSERT_NE(eb, nullptr) << "input: " << b;
    EXPECT_EQ(spdxc_expr_equivalent(ea, eb), expected)
        << "a: " << a << " b: " << b;
    spdxc_expr_free(ea);
    spdxc_expr_free(eb);
}

struct SimplifyCase {
    const char *input;
    const char *expected;
};

TEST(SimplifyTest, Laws) {
    static const SimplifyCase cases[] = {
        /* Identity: a single atom is already minimal. */
        { "MIT", "MIT" },
        /* Idempotence. */
        { "MIT OR MIT", "MIT" },
        { "MIT AND MIT", "MIT" },
        /* Absorption. */
        { "MIT OR (MIT AND Apache-2.0)", "MIT" },
        { "MIT AND (MIT OR Apache-2.0)", "MIT" },
        { "(MIT AND Apache-2.0) OR MIT", "MIT" },
        { "(MIT OR Apache-2.0) AND MIT", "MIT" },
        /* Commutativity: canonical order is by atom, not by input. */
        { "MIT OR Apache-2.0", "Apache-2.0 OR MIT" },
        { "MIT AND BSD-3-Clause", "BSD-3-Clause AND MIT" },
        /* Associativity: nesting flattens. */
        { "(MIT OR Apache-2.0) OR BSD-3-Clause",
          "Apache-2.0 OR BSD-3-Clause OR MIT" },
        { "(MIT AND Apache-2.0) AND BSD-3-Clause",
          "Apache-2.0 AND BSD-3-Clause AND MIT" },
        /* Distributivity: AND over OR to DNF. */
        { "(MIT OR Apache-2.0) AND BSD-3-Clause",
          "Apache-2.0 AND BSD-3-Clause OR BSD-3-Clause AND MIT" },
        { "(MIT OR Apache-2.0) AND (BSD-3-Clause OR 0BSD)",
          "0BSD AND Apache-2.0 OR 0BSD AND MIT OR Apache-2.0 AND "
          "BSD-3-Clause OR BSD-3-Clause AND MIT" },
        /* Mixed: distribution then absorption. */
        { "(MIT AND Apache-2.0) OR (MIT AND BSD-3-Clause)",
          "Apache-2.0 AND MIT OR BSD-3-Clause AND MIT" },
        { "MIT AND Apache-2.0 OR BSD-3-Clause",
          "Apache-2.0 AND MIT OR BSD-3-Clause" },
    };
    for (const SimplifyCase &c : cases) {
        EXPECT_EQ(Simplify(c.input), c.expected) << "input: " << c.input;
    }
    /* Simplify is idempotent: a second pass changes nothing. */
    EXPECT_EQ(Simplify("Apache-2.0 AND BSD-3-Clause OR BSD-3-Clause AND MIT"),
              "Apache-2.0 AND BSD-3-Clause OR BSD-3-Clause AND MIT");
}

TEST(SimplifyTest, WithPlusLicenseRefAtoms) {
    static const SimplifyCase cases[] = {
        /* A WITH atom survives unchanged. */
        { "MIT WITH Classpath-exception-2.0",
          "MIT WITH Classpath-exception-2.0" },
        /* WITH distributes over OR and AND in its left operand. */
        { "(MIT OR Apache-2.0) WITH Classpath-exception-2.0",
          "Apache-2.0 WITH Classpath-exception-2.0 OR MIT WITH "
          "Classpath-exception-2.0" },
        { "(MIT AND Apache-2.0) WITH Classpath-exception-2.0",
          "Apache-2.0 WITH Classpath-exception-2.0 AND MIT WITH "
          "Classpath-exception-2.0" },
        /* MIT, MIT+, and MIT WITH exc are three distinct atoms. */
        { "MIT WITH Classpath-exception-2.0 OR MIT",
          "MIT OR MIT WITH Classpath-exception-2.0" },
        { "MIT+ OR MIT", "MIT OR MIT+" },
        { "MIT+ OR MIT WITH Classpath-exception-2.0",
          "MIT+ OR MIT WITH Classpath-exception-2.0" },
        /* LicenseRef atoms sort after plain licenses (kind order). */
        { "LicenseRef-X OR MIT", "MIT OR LicenseRef-X" },
        { "DocumentRef-doc:LicenseRef-X OR LicenseRef-Y",
          "LicenseRef-Y OR DocumentRef-doc:LicenseRef-X" },
        /* A parenthesised leaf under WITH is the same atom. */
        { "(MIT) WITH Classpath-exception-2.0",
          "MIT WITH Classpath-exception-2.0" },
        /* Deprecated ids stay deprecated in the output; only the
         * diagnostics are dropped (see DiagnosticsNotCarried). */
        { "GPL-2.0+", "GPL-2.0+" },
        { "GPL-2.0 OR MIT", "GPL-2.0 OR MIT" },
    };
    for (const SimplifyCase &c : cases) {
        EXPECT_EQ(Simplify(c.input), c.expected) << "input: " << c.input;
    }
}

TEST(SimplifyTest, DiagnosticsNotCarried) {
    spdxc_expr *expr = ParseOk("MIT+");
    ASSERT_NE(expr, nullptr);
    ASSERT_EQ(spdxc_expr_diag_count(expr), 1u);
    spdxc_expr *simple = spdxc_expr_simplify(expr, NULL);
    ASSERT_NE(simple, nullptr);
    EXPECT_EQ(spdxc_expr_diag_count(simple), 0u);
    EXPECT_EQ(ToString(simple), "MIT+");
    spdxc_expr_free(simple);
    spdxc_expr_free(expr);

    expr = ParseOk("GPL-2.0+");
    ASSERT_NE(expr, nullptr);
    ASSERT_EQ(spdxc_expr_diag_count(expr), 2u);
    simple = spdxc_expr_simplify(expr, NULL);
    ASSERT_NE(simple, nullptr);
    EXPECT_EQ(spdxc_expr_diag_count(simple), 0u);
    EXPECT_EQ(ToString(simple), "GPL-2.0+");
    spdxc_expr_free(simple);
    spdxc_expr_free(expr);
}

TEST(SimplifyTest, NullHandling) {
    EXPECT_EQ(spdxc_expr_simplify(NULL, NULL), nullptr);
    spdxc_expr *expr = ParseOk("MIT");
    ASSERT_NE(expr, nullptr);
    EXPECT_EQ(spdxc_expr_equivalent(NULL, expr), 0);
    EXPECT_EQ(spdxc_expr_equivalent(expr, NULL), 0);
    EXPECT_EQ(spdxc_expr_equivalent(NULL, NULL), 0);
    spdxc_expr_free(expr);

    spdxc_allocator bad;
    bad.alloc = NULL;
    bad.realloc = NULL;
    bad.free = NULL;
    bad.ctx = NULL;
    expr = ParseOk("MIT");
    ASSERT_NE(expr, nullptr);
    EXPECT_EQ(spdxc_expr_simplify(expr, &bad), nullptr);
    spdxc_expr_free(expr);
}

/* Counting allocator: proves simplify routes every allocation through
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

TEST(SimplifyTest, CountingAllocatorNoLeak) {
    CountingCtx ctx;
    ctx.allocs = 0;
    ctx.frees = 0;
    ctx.fail_after = static_cast<size_t>(-1);
    spdxc_allocator alloc;
    alloc.alloc = CountingAlloc;
    alloc.realloc = CountingRealloc;
    alloc.free = CountingFree;
    alloc.ctx = &ctx;
    spdxc_expr *expr = ParseOk("(MIT OR Apache-2.0) AND BSD-3-Clause");
    ASSERT_NE(expr, nullptr);
    size_t before = ctx.allocs;
    spdxc_expr *simple = spdxc_expr_simplify(expr, &alloc);
    ASSERT_NE(simple, nullptr);
    EXPECT_GT(ctx.allocs, before);
    spdxc_expr_free(simple);
    spdxc_expr_free(expr);
    EXPECT_EQ(ctx.allocs, ctx.frees);
}

TEST(SimplifyTest, FailingAllocatorReturnsNull) {
    CountingCtx ctx;
    ctx.allocs = 0;
    ctx.frees = 0;
    ctx.fail_after = 0; /* fail the very first allocation */
    spdxc_allocator alloc;
    alloc.alloc = CountingAlloc;
    alloc.realloc = CountingRealloc;
    alloc.free = CountingFree;
    alloc.ctx = &ctx;
    spdxc_expr *expr = ParseOk("MIT OR Apache-2.0");
    ASSERT_NE(expr, nullptr);
    EXPECT_EQ(spdxc_expr_simplify(expr, &alloc), nullptr);
    spdxc_expr_free(expr);
    EXPECT_EQ(ctx.allocs, ctx.frees);
}

/* --- Equivalence: direct checks plus the truth-table cross-check. --- */

/* Canonical key of a leaf (LICENSE or LICENSEREF): its display string.
 * WITH is not a leaf: it distributes over AND and OR, and nested WITHs
 * accumulate exceptions inner-first ("MIT WITH e1 WITH e2"), exactly
 * the semantics the library implements. The evaluator below mirrors
 * that distribution instead of treating WITH as opaque. */
std::string LeafDisplay(const spdxc_node *node) {
    const char *display = spdxc_node_display(node);
    return display != NULL ? display : "";
}

/* Collect the atom keys of a tree, distributing WITH over AND/OR:
 * CollectDecorated carries the outer exceptions (as a suffix string) to
 * append after each leaf's own decoration. */
void CollectDecorated(const spdxc_node *node, const std::string &suffix,
                      std::set<std::string> *keys) {
    spdxc_node_kind kind = spdxc_node_get_kind(node);
    if (kind == SPDXC_NODE_AND || kind == SPDXC_NODE_OR) {
        CollectDecorated(spdxc_node_left(node), suffix, keys);
        CollectDecorated(spdxc_node_right(node), suffix, keys);
        return;
    }
    if (kind == SPDXC_NODE_WITH) {
        std::string inner = " WITH ";
        inner += spdxc_node_exception_id(node);
        CollectDecorated(spdxc_node_left(node), inner + suffix, keys);
        return;
    }
    keys->insert(LeafDisplay(node) + suffix);
}

void CollectKeys(const spdxc_node *node, std::set<std::string> *keys) {
    CollectDecorated(node, "", keys);
}

bool EvalDecorated(const spdxc_node *node, const std::string &suffix,
                   const std::set<std::string> &truth) {
    spdxc_node_kind kind = spdxc_node_get_kind(node);
    if (kind == SPDXC_NODE_AND) {
        return EvalDecorated(spdxc_node_left(node), suffix, truth) &&
               EvalDecorated(spdxc_node_right(node), suffix, truth);
    }
    if (kind == SPDXC_NODE_OR) {
        return EvalDecorated(spdxc_node_left(node), suffix, truth) ||
               EvalDecorated(spdxc_node_right(node), suffix, truth);
    }
    if (kind == SPDXC_NODE_WITH) {
        std::string inner = " WITH ";
        inner += spdxc_node_exception_id(node);
        return EvalDecorated(spdxc_node_left(node), inner + suffix, truth);
    }
    return truth.count(LeafDisplay(node) + suffix) != 0;
}

bool Eval(const spdxc_node *node, const std::set<std::string> &truth) {
    spdxc_node_kind kind = spdxc_node_get_kind(node);
    switch (kind) {
    case SPDXC_NODE_AND:
        return Eval(spdxc_node_left(node), truth) &&
               Eval(spdxc_node_right(node), truth);
    case SPDXC_NODE_OR:
        return Eval(spdxc_node_left(node), truth) ||
               Eval(spdxc_node_right(node), truth);
    case SPDXC_NODE_WITH: {
        std::string suffix = " WITH ";
        suffix += spdxc_node_exception_id(node);
        return EvalDecorated(spdxc_node_left(node), suffix, truth);
    }
    default:
        return truth.count(LeafDisplay(node)) != 0;
    }
}

/* For one pair: brute-force both sides over every assignment of the
 * atoms they mention, and require the truth-table verdict to agree with
 * spdxc_expr_equivalent. */
void CheckPairTruthTable(const char *a, const char *b) {
    spdxc_expr *ea = ParseOk(a);
    spdxc_expr *eb = ParseOk(b);
    ASSERT_NE(ea, nullptr) << "input: " << a;
    ASSERT_NE(eb, nullptr) << "input: " << b;
    std::set<std::string> keys;
    CollectKeys(spdxc_expr_root(ea), &keys);
    CollectKeys(spdxc_expr_root(eb), &keys);
    std::vector<std::string> atoms(keys.begin(), keys.end());
    ASSERT_LE(atoms.size(), 6u) << "a: " << a << " b: " << b;
    bool table_equal = true;
    size_t total = static_cast<size_t>(1) << atoms.size();
    for (size_t mask = 0; mask < total; mask++) {
        std::set<std::string> truth;
        for (size_t i = 0; i < atoms.size(); i++) {
            if ((mask & (static_cast<size_t>(1) << i)) != 0) {
                truth.insert(atoms[i]);
            }
        }
        if (Eval(spdxc_expr_root(ea), truth) !=
            Eval(spdxc_expr_root(eb), truth)) {
            table_equal = false;
            break;
        }
    }
    int lib_equal = spdxc_expr_equivalent(ea, eb);
    EXPECT_EQ(lib_equal, table_equal ? 1 : 0)
        << "a: " << a << " b: " << b;
    spdxc_expr_free(ea);
    spdxc_expr_free(eb);
}

struct EquivCase {
    const char *a;
    const char *b;
    int expected;
};

TEST(SimplifyTest, Equivalence) {
    static const EquivCase cases[] = {
        /* Positives: same function, different shape. */
        { "(MIT OR Apache-2.0) AND BSD-3-Clause",
          "(MIT AND BSD-3-Clause) OR (Apache-2.0 AND BSD-3-Clause)", 1 },
        { "MIT OR (MIT AND Apache-2.0)", "MIT", 1 },
        { "MIT OR Apache-2.0", "Apache-2.0 OR MIT", 1 },
        { "MIT AND (Apache-2.0 OR BSD-3-Clause)",
          "(MIT AND Apache-2.0) OR (MIT AND BSD-3-Clause)", 1 },
        { "MIT AND MIT", "MIT", 1 },
        { "MIT OR MIT", "MIT", 1 },
        { "(MIT OR Apache-2.0) OR BSD-3-Clause",
          "MIT OR (Apache-2.0 OR BSD-3-Clause)", 1 },
        { "MIT AND (MIT OR Apache-2.0)", "MIT", 1 },
        /* Deprecated spellings are the same canonical atom. */
        { "mit", "MIT", 1 },
        { "gpl-2.0-only", "GPL-2.0-only", 1 },
        { "GPL-2.0-only WITH classpath-exception-2.0",
          "GPL-2.0-only WITH Classpath-exception-2.0", 1 },
        { "LicenseRef-foo", "licenseref-foo", 1 },
        /* Negatives: different functions. */
        { "MIT OR Apache-2.0", "MIT AND Apache-2.0", 0 },
        { "MIT", "MIT+", 0 },
        { "MIT", "MIT WITH Classpath-exception-2.0", 0 },
        { "MIT", "MIT OR Apache-2.0", 0 },
        { "MIT OR Apache-2.0", "MIT OR BSD-3-Clause", 0 },
        { "LicenseRef-X", "LicenseRef-Y", 0 },
        { "LicenseRef-X", "DocumentRef-doc:LicenseRef-X", 0 },
        { "GPL-2.0-only WITH Classpath-exception-2.0",
          "GPL-2.0-only WITH LLVM-exception", 0 },
        { "MIT+", "MIT WITH Classpath-exception-2.0", 0 },
        { "(MIT OR Apache-2.0) AND BSD-3-Clause",
          "(MIT OR Apache-2.0) AND 0BSD", 0 },
        { "MIT AND Apache-2.0", "MIT OR Apache-2.0", 0 },
        { "MIT AND BSD-3-Clause", "MIT AND Apache-2.0", 0 },
    };
    for (const EquivCase &c : cases) {
        ExpectEquivalent(c.a, c.b, c.expected);
    }
}

TEST(SimplifyTest, TruthTableCrossCheck) {
    /* Every equivalence case above, re-checked by brute force. */
    static const EquivCase cases[] = {
        { "(MIT OR Apache-2.0) AND BSD-3-Clause",
          "(MIT AND BSD-3-Clause) OR (Apache-2.0 AND BSD-3-Clause)", 1 },
        { "MIT OR (MIT AND Apache-2.0)", "MIT", 1 },
        { "MIT OR Apache-2.0", "Apache-2.0 OR MIT", 1 },
        { "MIT AND (Apache-2.0 OR BSD-3-Clause)",
          "(MIT AND Apache-2.0) OR (MIT AND BSD-3-Clause)", 1 },
        { "MIT AND MIT", "MIT", 1 },
        { "mit", "MIT", 1 },
        { "GPL-2.0-only WITH classpath-exception-2.0",
          "GPL-2.0-only WITH Classpath-exception-2.0", 1 },
        { "MIT OR Apache-2.0", "MIT AND Apache-2.0", 0 },
        { "MIT", "MIT+", 0 },
        { "MIT", "MIT WITH Classpath-exception-2.0", 0 },
        { "MIT", "MIT OR Apache-2.0", 0 },
        { "MIT OR Apache-2.0", "MIT OR BSD-3-Clause", 0 },
        { "LicenseRef-X", "LicenseRef-Y", 0 },
        { "LicenseRef-X", "DocumentRef-doc:LicenseRef-X", 0 },
        { "GPL-2.0-only WITH Classpath-exception-2.0",
          "GPL-2.0-only WITH LLVM-exception", 0 },
        { "(MIT OR Apache-2.0) AND BSD-3-Clause",
          "(MIT OR Apache-2.0) AND 0BSD", 0 },
        { "(MIT OR Apache-2.0) WITH Classpath-exception-2.0",
          "(MIT WITH Classpath-exception-2.0) OR "
          "(Apache-2.0 WITH Classpath-exception-2.0)", 1 },
        { "(MIT AND Apache-2.0) WITH Classpath-exception-2.0",
          "(MIT WITH Classpath-exception-2.0) AND "
          "(Apache-2.0 WITH Classpath-exception-2.0)", 1 },
        { "MIT WITH Classpath-exception-2.0 OR Apache-2.0",
          "Apache-2.0 OR MIT WITH Classpath-exception-2.0", 1 },
        { "MIT WITH Classpath-exception-2.0",
          "MIT WITH LLVM-exception", 0 },
    };
    for (const EquivCase &c : cases) {
        CheckPairTruthTable(c.a, c.b);
    }
}

/* Deterministic 32-bit LCG: the random sweep below must reproduce
 * exactly on every run. */
struct Lcg {
    uint32_t state;
    explicit Lcg(uint32_t seed) : state(seed) {}
    uint32_t Next() {
        state = state * 1103515245u + 12345u;
        return state >> 16;
    }
};

std::string RandomFormula(Lcg *rng, int depth) {
    static const char *kAtoms[] = { "MIT", "Apache-2.0", "BSD-3-Clause" };
    if (depth <= 0 || (rng->Next() % 3) == 0) {
        return kAtoms[rng->Next() % 3];
    }
    std::string left = RandomFormula(rng, depth - 1);
    std::string right = RandomFormula(rng, depth - 1);
    std::string op = (rng->Next() % 2) == 0 ? " AND " : " OR ";
    return "(" + left + op + right + ")";
}

TEST(SimplifyTest, TruthTableRandomSweep) {
    /* 100 random formula pairs over 3 atoms: for each, brute-force
     * evaluation over all 8 assignments must agree with
     * spdxc_expr_equivalent. */
    Lcg rng(12345u);
    for (int i = 0; i < 100; i++) {
        std::string a = RandomFormula(&rng, 3);
        std::string b = RandomFormula(&rng, 3);
        CheckPairTruthTable(a.c_str(), b.c_str());
    }
}

} /* namespace */
