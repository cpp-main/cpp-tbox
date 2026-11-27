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

#include "query_sender.h"

using namespace tbox::mdns;

TEST(QuerySender, Backoff)
{
    const auto t0 = QuerySender::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");

    QuerySender sender(std::chrono::milliseconds(100), std::chrono::milliseconds(800));
    sender.add(type, kRRTypePTR, t0);

    int send_count = 0;
    auto send = [&](const std::vector<QuerySender::QueryId> &queries) {
        ASSERT_EQ(queries.size(), 1u);
        EXPECT_EQ(queries[0].name, type);
        EXPECT_EQ(queries[0].type, kRRTypePTR);
        ++send_count;
    };

    sender.tick(t0, send);
    EXPECT_EQ(send_count, 1);

    sender.tick(t0 + std::chrono::milliseconds(99), send);
    EXPECT_EQ(send_count, 1);

    sender.tick(t0 + std::chrono::milliseconds(100), send);
    EXPECT_EQ(send_count, 2);

    //! 下一次间隔为 200ms
    sender.tick(t0 + std::chrono::milliseconds(299), send);
    EXPECT_EQ(send_count, 2);
    sender.tick(t0 + std::chrono::milliseconds(300), send);
    EXPECT_EQ(send_count, 3);

    //! 下一次间隔为 400ms
    sender.tick(t0 + std::chrono::milliseconds(700), send);
    EXPECT_EQ(send_count, 4);

    //! 下一次间隔为 800ms（上限）
    sender.tick(t0 + std::chrono::milliseconds(1500), send);
    EXPECT_EQ(send_count, 5);

    sender.tick(t0 + std::chrono::milliseconds(2300), send);
    EXPECT_EQ(send_count, 6);
}

TEST(QuerySender, Coalesce)
{
    const auto t0 = QuerySender::Clock::now();
    const DnsName type1 = DnsName::FromString("_http._tcp.local");
    const DnsName type2 = DnsName::FromString("_ssh._tcp.local");

    QuerySender sender;
    sender.add(type1, kRRTypePTR, t0);
    sender.add(type2, kRRTypePTR, t0);

    int send_count = 0;
    sender.tick(t0, [&](const std::vector<QuerySender::QueryId> &queries) {
        EXPECT_EQ(queries.size(), 2u);
        ++send_count;
    });
    EXPECT_EQ(send_count, 1);
}

TEST(QuerySender, RemoveAndHas)
{
    const auto t0 = QuerySender::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");

    QuerySender sender;
    sender.add(type, kRRTypePTR, t0);
    EXPECT_TRUE(sender.has(type, kRRTypePTR));
    EXPECT_FALSE(sender.empty());

    sender.remove(type, kRRTypePTR);
    EXPECT_FALSE(sender.has(type, kRRTypePTR));
    EXPECT_TRUE(sender.empty());

    int send_count = 0;
    sender.tick(t0, [&](const std::vector<QuerySender::QueryId> &) { ++send_count; });
    EXPECT_EQ(send_count, 0);
}

TEST(QuerySender, DuplicateAdd)
{
    const auto t0 = QuerySender::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");

    QuerySender sender;
    sender.add(type, kRRTypePTR, t0);
    sender.add(type, kRRTypePTR, t0 + std::chrono::seconds(10));

    int send_count = 0;
    sender.tick(t0 + std::chrono::seconds(10), [&](const std::vector<QuerySender::QueryId> &queries) {
        EXPECT_EQ(queries.size(), 1u);
        ++send_count;
    });
    EXPECT_EQ(send_count, 1);
}