/*
 *     .============.
 *    //  M A K E  / \
 *   //  C++ DEV  /   \
 *  //  E A S Y  /  \/ \
 * ++ ----------.  \/\  .
 *  \\     \     \ /\  /
 *   \\     \     \   /
 *    \\     \     \ /
 *     -============'
 *
 * Copyright (c) 2026 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */
#include <gtest/gtest.h>

#include "dns_name.h"

using namespace tbox::mdns;

TEST(DnsName, FromString)
{
    DnsName name = DnsName::FromString("_http._tcp.local");
    ASSERT_EQ(name.labelCount(), 3u);
    EXPECT_EQ(name.label(0), "_http");
    EXPECT_EQ(name.label(1), "_tcp");
    EXPECT_EQ(name.label(2), "local");
    EXPECT_EQ(name.toString(), "_http._tcp.local");

    //! 末尾点
    EXPECT_EQ(DnsName::FromString("_http._tcp.local.").toString(), "_http._tcp.local");

    //! 转义的点与反斜杠
    DnsName escaped = DnsName::FromString("a\\.b._http._tcp.local");
    ASSERT_EQ(escaped.labelCount(), 4u);
    EXPECT_EQ(escaped.label(0), "a.b");
    EXPECT_EQ(escaped.toString(), "a\\.b._http._tcp.local");

    EXPECT_TRUE(DnsName::FromString("").isNull());
    EXPECT_TRUE(DnsName::FromString("a..b").isNull());
    EXPECT_TRUE(DnsName::FromString(".a").isNull());
    EXPECT_TRUE(DnsName::FromString("a\\").isNull());

    std::string long_label(64, 'a');
    EXPECT_TRUE(DnsName::FromString(long_label).isNull());
}

TEST(DnsName, Valid)
{
    EXPECT_TRUE(DnsName::FromString("a.b").isValid());
    EXPECT_TRUE(DnsName::FromString(std::string(63, 'a')).isValid());

    std::vector<std::string> labels;
    for (int i = 0; i < 5; ++i)
        labels.push_back(std::string(63, 'a'));
    EXPECT_FALSE(DnsName::FromLabels(labels).isValid());   //!< 总长超过 255

    EXPECT_FALSE(DnsName().isValid());
    EXPECT_TRUE(DnsName::FromLabels({"a", "", "b"}) == DnsName::FromLabels({"a", "", "b"}));
    EXPECT_FALSE(DnsName::FromLabels({"a", "", "b"}).isValid());
}

TEST(DnsName, CaseInsensitive)
{
    EXPECT_TRUE(DnsName::FromString("MyHost.Local") == DnsName::FromString("myhost.local"));
    EXPECT_TRUE(DnsName::FromString("MYHOST.LOCAL") == DnsName::FromString("myhost.local"));
    EXPECT_FALSE(DnsName::FromString("myhost.local") < DnsName::FromString("MYHOST.LOCAL"));
}

TEST(DnsName, SubDomain)
{
    DnsName root = DnsName::FromString("local");
    DnsName type = DnsName::FromString("_http._tcp.local");
    DnsName instance = DnsName::FromString("Living Room._http._tcp.local");

    EXPECT_TRUE(type.isSubDomainOf(root));
    EXPECT_TRUE(instance.isSubDomainOf(type));
    EXPECT_TRUE(instance.isSubDomainOf(root));
    EXPECT_FALSE(root.isSubDomainOf(type));
    EXPECT_TRUE(type.isSubDomainOf(type));
}

TEST(DnsName, Compose)
{
    DnsName type = DnsName::FromString("_http._tcp.local");
    DnsName instance = DnsName::Concat(DnsName::FromString("Living Room"), type);
    EXPECT_EQ(instance.labelCount(), 4u);
    EXPECT_EQ(instance.label(0), "Living Room");

    EXPECT_EQ(instance.suffix(3), type);
    EXPECT_EQ(instance.prefix(1).toString(), "Living Room");

    DnsName host = DnsName::FromString("myhost.local");
    EXPECT_EQ(DnsName::Concat(DnsName::FromString("myhost"), DnsName::FromString("local")), host);
}