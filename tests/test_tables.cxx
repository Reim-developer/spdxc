/* spdxc table tests: counts, spot checks, ordering, and completeness of
 * the generated tables against the official SPDX JSON data. */
#include <gtest/gtest.h>

#include <fstream>
#include <string>
#include <vector>

#include "spdxc.h"

namespace {

int AsciiCaseCmp(const char *a, const char *b) {
    auto lower = [](unsigned char c) -> unsigned char {
        return static_cast<unsigned char>(
            (c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c);
    };
    while (*a != '\0' && *b != '\0') {
        unsigned char ca = lower(static_cast<unsigned char>(*a));
        unsigned char cb = lower(static_cast<unsigned char>(*b));
        if (ca != cb) {
            return static_cast<int>(ca) - static_cast<int>(cb);
        }
        a++;
        b++;
    }
    return static_cast<int>(static_cast<unsigned char>(*a)) -
           static_cast<int>(static_cast<unsigned char>(*b));
}

/* Extract every value of "field": "VALUE" from a JSON file with a naive
 * scan. The SPDX data files only use that field for ids, whose values
 * never contain quotes or escapes, so the scan is exact for this data. */
std::vector<std::string> ScanJsonIds(const std::string &path,
                                     const std::string &field) {
    std::ifstream in(path);
    std::vector<std::string> out;
    std::string content;
    std::string pat = "\"" + field + "\": \"";
    char ch;
    if (!in) {
        return out;
    }
    while (in.get(ch)) {
        content.push_back(ch);
    }
    size_t pos = 0;
    while ((pos = content.find(pat, pos)) != std::string::npos) {
        size_t start = pos + pat.size();
        size_t end = content.find('"', start);
        if (end == std::string::npos) {
            break;
        }
        out.push_back(content.substr(start, end - start));
        pos = end + 1;
    }
    return out;
}

TEST(TablesTest, CountsAndVersion) {
    EXPECT_EQ(spdxc_license_count(), 740u);
    EXPECT_EQ(spdxc_exception_count(), 86u);
    EXPECT_STREQ(spdxc_license_list_version(), "3.29.0");
}

TEST(TablesTest, SpotChecks) {
    EXPECT_EQ(spdxc_is_license("MIT"), 1);
    EXPECT_EQ(spdxc_is_license("Apache-2.0"), 1);
    EXPECT_EQ(spdxc_is_license("GPL-2.0-only"), 1);
    EXPECT_EQ(spdxc_is_license("GPL-2.0-or-later"), 1);
    EXPECT_EQ(spdxc_is_license("BSD-3-Clause"), 1);
    EXPECT_EQ(spdxc_is_license("BSD-2-Clause"), 1);
    EXPECT_EQ(spdxc_is_license("MPL-2.0"), 1);
    EXPECT_EQ(spdxc_is_license("CC0-1.0"), 1);
    EXPECT_EQ(spdxc_is_license("Unlicense"), 1);
    EXPECT_EQ(spdxc_is_license("0BSD"), 1);
    EXPECT_EQ(spdxc_is_license("Zlib"), 1);
    EXPECT_EQ(spdxc_is_license("ISC"), 1);
    EXPECT_EQ(spdxc_is_license("LGPL-3.0-only"), 1);
    EXPECT_EQ(spdxc_is_license("AGPL-3.0-only"), 1);
    EXPECT_EQ(spdxc_is_license("EPL-2.0"), 1);
    /* Case-insensitive lookup. */
    EXPECT_EQ(spdxc_is_license("mit"), 1);
    EXPECT_EQ(spdxc_is_license("mIt"), 1);
    EXPECT_EQ(spdxc_is_license("APACHE-2.0"), 1);
    /* Deprecated ids are still licenses. */
    EXPECT_EQ(spdxc_is_license("GPL-2.0"), 1);
    EXPECT_EQ(spdxc_is_deprecated_license("GPL-2.0"), 1);
    EXPECT_EQ(spdxc_is_deprecated_license("GPL-3.0"), 1);
    EXPECT_EQ(spdxc_is_deprecated_license("LGPL-2.1"), 1);
    EXPECT_EQ(spdxc_is_deprecated_license("MIT"), 0);
    EXPECT_EQ(spdxc_is_deprecated_license("Apache-2.0"), 0);
    /* Unknown ids. */
    EXPECT_EQ(spdxc_is_license("FooBar"), 0);
    EXPECT_EQ(spdxc_is_license("MITT"), 0);
    EXPECT_EQ(spdxc_is_license(""), 0);
    EXPECT_EQ(spdxc_is_license(NULL), 0);
    EXPECT_EQ(spdxc_is_deprecated_license("FooBar"), 0);
    /* Exceptions. */
    EXPECT_EQ(spdxc_is_exception("Classpath-exception-2.0"), 1);
    EXPECT_EQ(spdxc_is_exception("LLVM-exception"), 1);
    EXPECT_EQ(spdxc_is_exception("GPL-3.0-linking-exception"), 1);
    EXPECT_EQ(spdxc_is_exception("OpenJDK-assembly-exception-1.0"), 1);
    EXPECT_EQ(spdxc_is_exception("Bison-exception-2.2"), 1);
    EXPECT_EQ(spdxc_is_exception("Autoconf-exception-3.0"), 1);
    EXPECT_EQ(spdxc_is_exception("classpath-exception-2.0"), 1);
    EXPECT_EQ(spdxc_is_exception("Nokia-Qt-exception-1.1"), 1);
    EXPECT_EQ(spdxc_is_deprecated_exception("Nokia-Qt-exception-1.1"), 1);
    EXPECT_EQ(spdxc_is_deprecated_exception("LLVM-exception"), 0);
    EXPECT_EQ(spdxc_is_exception("NotAnException"), 0);
    EXPECT_EQ(spdxc_is_exception("MIT"), 0);
    EXPECT_EQ(spdxc_is_license("LLVM-exception"), 0);
}

TEST(TablesTest, EnumerationAndOrdering) {
    size_t i;
    for (i = 0; i + 1 < spdxc_license_count(); i++) {
        const char *a = spdxc_license_id_at(i);
        const char *b = spdxc_license_id_at(i + 1);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        EXPECT_LT(AsciiCaseCmp(a, b), 0)
            << "licenses out of order at " << i << ": " << a << " vs " << b;
    }
    for (i = 0; i + 1 < spdxc_exception_count(); i++) {
        const char *a = spdxc_exception_id_at(i);
        const char *b = spdxc_exception_id_at(i + 1);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        EXPECT_LT(AsciiCaseCmp(a, b), 0)
            << "exceptions out of order at " << i << ": " << a << " vs "
            << b;
    }
    EXPECT_EQ(spdxc_license_id_at(spdxc_license_count()), nullptr);
    EXPECT_EQ(spdxc_exception_id_at(spdxc_exception_count()), nullptr);
    EXPECT_EQ(spdxc_license_id_at(0) != nullptr, true);
    EXPECT_EQ(spdxc_exception_id_at(0) != nullptr, true);
}

TEST(TablesTest, CompletenessAgainstJson) {
    std::string dir = SPDXC_TEST_DATA_DIR;
    std::vector<std::string> licenses =
        ScanJsonIds(dir + "/licenses.json", "licenseId");
    ASSERT_EQ(licenses.size(), spdxc_license_count());
    for (const std::string &id : licenses) {
        EXPECT_EQ(spdxc_is_license(id.c_str()), 1) << "missing license: "
                                                   << id;
    }
    std::vector<std::string> exceptions =
        ScanJsonIds(dir + "/exceptions.json", "licenseExceptionId");
    ASSERT_EQ(exceptions.size(), spdxc_exception_count());
    for (const std::string &id : exceptions) {
        EXPECT_EQ(spdxc_is_exception(id.c_str()), 1)
            << "missing exception: " << id;
    }
}

} /* namespace */
