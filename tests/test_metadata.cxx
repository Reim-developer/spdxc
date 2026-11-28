/* spdxc metadata tests: license/exception info lookups, FSF tri-state,
 * table completeness of the metadata fields. */
#include <gtest/gtest.h>

#include <string>

#include "spdxc.h"

namespace {

TEST(MetadataTest, LicenseInfoKnown) {
    spdxc_license_info info;
    /* MIT: OSI-approved, FSF-libre, not deprecated. */
    ASSERT_EQ(spdxc_get_license_info("MIT", &info), 1);
    EXPECT_STREQ(info.id, "MIT");
    EXPECT_STREQ(info.name, "MIT License");
    EXPECT_EQ(info.osi_approved, 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_LIBRE);
    EXPECT_EQ(info.deprecated, 0);
    /* Apache-2.0: same shape. */
    ASSERT_EQ(spdxc_get_license_info("Apache-2.0", &info), 1);
    EXPECT_STREQ(info.name, "Apache License 2.0");
    EXPECT_EQ(info.osi_approved, 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_LIBRE);
    EXPECT_EQ(info.deprecated, 0);
    /* Name with quotes: the generator must C-escape them. */
    ASSERT_EQ(spdxc_get_license_info("BSD-3-Clause", &info), 1);
    EXPECT_STREQ(info.name, "BSD 3-Clause \"New\" or \"Revised\" License");
    EXPECT_EQ(info.osi_approved, 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_LIBRE);
    /* Non-ASCII name: the generator emits octal escapes, which must
     * decode back to the same UTF-8 bytes. */
    ASSERT_EQ(spdxc_get_license_info("LiLiQ-R-1.1", &info), 1);
    EXPECT_STREQ(info.name,
                 "Licence Libre du Québec – Réciprocité version 1.1");
}

TEST(MetadataTest, FsfTriState) {
    spdxc_license_info info;
    /* FSF-libre. */
    ASSERT_EQ(spdxc_get_license_info("GPL-3.0-only", &info), 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_LIBRE);
    /* FSF lists the license as NOT free (field present, false). */
    ASSERT_EQ(spdxc_get_license_info("JSON", &info), 1);
    EXPECT_EQ(info.osi_approved, 0);
    EXPECT_EQ(info.fsf, SPDXC_FSF_NOT_LIBRE);
    ASSERT_EQ(spdxc_get_license_info("CC-BY-NC-4.0", &info), 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_NOT_LIBRE);
    /* FSF has NOT evaluated the license (field missing): UNKNOWN, never
     * silently NOT_LIBRE. 0BSD is OSI-approved and unevaluated. */
    ASSERT_EQ(spdxc_get_license_info("0BSD", &info), 1);
    EXPECT_EQ(info.osi_approved, 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_UNKNOWN);
    ASSERT_EQ(spdxc_get_license_info("FSFULLRWD", &info), 1);
    EXPECT_EQ(info.osi_approved, 0);
    EXPECT_EQ(info.fsf, SPDXC_FSF_UNKNOWN);
}

TEST(MetadataTest, DeprecatedLicense) {
    spdxc_license_info info;
    /* Deprecated, OSI-approved, FSF-libre: deprecation is independent
     * of the other two flags. */
    ASSERT_EQ(spdxc_get_license_info("GPL-2.0", &info), 1);
    EXPECT_STREQ(info.name, "GNU General Public License v2.0 only");
    EXPECT_EQ(info.osi_approved, 1);
    EXPECT_EQ(info.fsf, SPDXC_FSF_LIBRE);
    EXPECT_EQ(info.deprecated, 1);
    ASSERT_EQ(spdxc_get_license_info("GPL-3.0", &info), 1);
    EXPECT_EQ(info.deprecated, 1);
}

TEST(MetadataTest, UnknownAndNull) {
    spdxc_license_info info;
    info.id = "sentinel";
    EXPECT_EQ(spdxc_get_license_info("FooBar", &info), 0);
    EXPECT_STREQ(info.id, "sentinel"); /* *out untouched on failure */
    EXPECT_EQ(spdxc_get_license_info(NULL, &info), 0);
    EXPECT_EQ(spdxc_get_license_info("MIT", NULL), 0);
    EXPECT_EQ(spdxc_get_license_info("", &info), 0);
    /* Lookup is case-insensitive, like the validator. */
    ASSERT_EQ(spdxc_get_license_info("mit", &info), 1);
    EXPECT_STREQ(info.id, "MIT");
    ASSERT_EQ(spdxc_get_license_info("mIt", &info), 1);
    EXPECT_STREQ(info.id, "MIT");
    ASSERT_EQ(spdxc_get_license_info("APACHE-2.0", &info), 1);
    EXPECT_STREQ(info.id, "Apache-2.0");
}

TEST(MetadataTest, ExceptionInfo) {
    spdxc_exception_info info;
    ASSERT_EQ(spdxc_get_exception_info("Classpath-exception-2.0", &info),
              1);
    EXPECT_STREQ(info.id, "Classpath-exception-2.0");
    EXPECT_STREQ(info.name, "Classpath exception 2.0");
    EXPECT_EQ(info.deprecated, 0);
    /* The only deprecated exception. */
    ASSERT_EQ(spdxc_get_exception_info("Nokia-Qt-exception-1.1", &info),
              1);
    EXPECT_STREQ(info.name, "Nokia Qt LGPL exception 1.1");
    EXPECT_EQ(info.deprecated, 1);
    /* Case-insensitive, like the validator. */
    ASSERT_EQ(spdxc_get_exception_info("classpath-exception-2.0", &info),
              1);
    EXPECT_STREQ(info.id, "Classpath-exception-2.0");
    /* Unknown / NULL. */
    EXPECT_EQ(spdxc_get_exception_info("NotAnException", &info), 0);
    EXPECT_EQ(spdxc_get_exception_info("MIT", &info), 0);
    EXPECT_EQ(spdxc_get_exception_info(NULL, &info), 0);
    EXPECT_EQ(spdxc_get_exception_info("LLVM-exception", NULL), 0);
}

TEST(MetadataTest, TableCompleteness) {
    /* Every license in the table has a non-empty name and a valid FSF
     * status; the aggregate counts match the SPDX data (154
     * OSI-approved, 127 FSF-libre, 593 FSF-unevaluated). */
    size_t i;
    size_t osi = 0;
    size_t libre = 0;
    size_t unknown = 0;
    for (i = 0; i < spdxc_license_count(); i++) {
        const char *id = spdxc_license_id_at(i);
        spdxc_license_info info;
        ASSERT_NE(id, nullptr);
        ASSERT_EQ(spdxc_get_license_info(id, &info), 1) << "id: " << id;
        EXPECT_STRNE(info.name, "");
        EXPECT_TRUE(info.fsf == SPDXC_FSF_LIBRE ||
                    info.fsf == SPDXC_FSF_NOT_LIBRE ||
                    info.fsf == SPDXC_FSF_UNKNOWN)
            << "id: " << id;
        if (info.osi_approved) {
            osi++;
        }
        if (info.fsf == SPDXC_FSF_LIBRE) {
            libre++;
        }
        if (info.fsf == SPDXC_FSF_UNKNOWN) {
            unknown++;
        }
    }
    EXPECT_EQ(osi, 154u);
    EXPECT_EQ(libre, 127u);
    EXPECT_EQ(unknown, 593u);
    /* Every exception has a non-empty name. */
    for (i = 0; i < spdxc_exception_count(); i++) {
        const char *id = spdxc_exception_id_at(i);
        spdxc_exception_info info;
        ASSERT_NE(id, nullptr);
        ASSERT_EQ(spdxc_get_exception_info(id, &info), 1)
            << "id: " << id;
        EXPECT_STRNE(info.name, "");
    }
}

} /* namespace */
