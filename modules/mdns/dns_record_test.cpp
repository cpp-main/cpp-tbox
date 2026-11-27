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

#include "dns_record.h"

using namespace tbox::mdns;

TEST(DnsRecord, TxtRoundTrip)
{
    std::vector<std::pair<std::string, std::string>> items = {
        {"key1", "value1"},
        {"key2", ""},
        {"path", "/a/b"},
    };

    std::vector<uint8_t> data;
    EncodeTxtRData(items, data);
    ASSERT_FALSE(data.empty());

    std::vector<std::pair<std::string, std::string>> parsed;
    ASSERT_TRUE(DecodeTxtRData(data.data(), data.size(), parsed));
    ASSERT_EQ(parsed.size(), items.size());
    for (size_t i = 0; i < items.size(); ++i) {
        EXPECT_EQ(parsed[i].first, items[i].first);
        EXPECT_EQ(parsed[i].second, items[i].second);
    }
}

TEST(DnsRecord, TxtEmpty)
{
    std::vector<uint8_t> data;
    EncodeTxtRData({}, data);
    ASSERT_EQ(data.size(), 1u);
    EXPECT_EQ(data[0], 0);

    std::vector<std::pair<std::string, std::string>> parsed;
    ASSERT_TRUE(DecodeTxtRData(data.data(), data.size(), parsed));
    EXPECT_TRUE(parsed.empty());
}

TEST(DnsRecord, TxtTruncated)
{
    std::vector<uint8_t> data;
    EncodeTxtRData({{"key", "value"}}, data);

    for (size_t len = 0; len < data.size(); ++len) {
        std::vector<std::pair<std::string, std::string>> parsed;
        if (len == 0) {
            EXPECT_TRUE(DecodeTxtRData(data.data(), 0, parsed));
        } else if (data[0] >= len) {
            EXPECT_FALSE(DecodeTxtRData(data.data(), len, parsed));
        }
    }
}

TEST(DnsRecord, RDataKey)
{
    ResourceRecord a;
    a.type = kRRTypeA;
    a.ip = tbox::network::IPAddress::FromString("192.168.1.10");

    ResourceRecord a2 = a;
    EXPECT_EQ(a.rdataKey(), a2.rdataKey());

    a2.ip = tbox::network::IPAddress::FromString("192.168.1.11");
    EXPECT_NE(a.rdataKey(), a2.rdataKey());

    ResourceRecord srv;
    srv.type = kRRTypeSRV;
    srv.target = DnsName::FromString("host.local");
    srv.srv_port = 80;
    EXPECT_NE(srv.rdataKey(), a.rdataKey());

    ResourceRecord srv2 = srv;
    srv2.srv_port = 8080;
    EXPECT_NE(srv.rdataKey(), srv2.rdataKey());
}

TEST(DnsRecord, FlushCacheFlag)
{
    ResourceRecord rr;
    rr.rclass = kRRClassIn;
    EXPECT_FALSE(rr.isFlushCache());
    EXPECT_EQ(rr.cls(), kRRClassIn);

    rr.setFlushCache(true);
    EXPECT_TRUE(rr.isFlushCache());
    EXPECT_EQ(rr.cls(), kRRClassIn);

    rr.setFlushCache(false);
    EXPECT_FALSE(rr.isFlushCache());
}