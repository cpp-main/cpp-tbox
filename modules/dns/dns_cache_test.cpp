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

#include <chrono>

#include <tbox/network/ip_address.h>

#include "dns_cache.h"

using namespace tbox::dns;
using namespace tbox::network;

namespace {

Result MakeResult(const std::string &ip, uint32_t ttl)
{
    Result result;
    result.status = Result::Status::kSuccess;

    A a;
    a.ttl = ttl;
    a.ip = IPAddress::FromString(ip);
    result.a_vec.push_back(a);

    return result;
}

}

TEST(DnsCache, store_and_find)
{
    DnsCache cache(8);
    const auto now = DnsCache::Clock::now();

    cache.store("a.com", MakeResult("1.2.3.4", 60), 10, now);
    EXPECT_EQ(cache.size(), 1u);

    Result result;
    ASSERT_TRUE(cache.find("a.com", now, result));
    ASSERT_EQ(result.a_vec.size(), 1u);
    EXPECT_EQ(result.a_vec[0].ip.toString(), "1.2.3.4");
}

TEST(DnsCache, expire_on_find)
{
    DnsCache cache(8);
    const auto now = DnsCache::Clock::now();

    cache.store("a.com", MakeResult("1.2.3.4", 60), 10, now);

    Result result;
    EXPECT_FALSE(cache.find("a.com", now + std::chrono::seconds(10), result));
    EXPECT_EQ(cache.size(), 0u);
}

TEST(DnsCache, ttl_zero_is_not_stored)
{
    DnsCache cache(8);
    const auto now = DnsCache::Clock::now();

    cache.store("a.com", MakeResult("1.2.3.4", 60), 0, now);
    EXPECT_EQ(cache.size(), 0u);
}

TEST(DnsCache, store_overwrites_same_key)
{
    DnsCache cache(8);
    const auto now = DnsCache::Clock::now();

    cache.store("a.com", MakeResult("1.2.3.4", 60), 10, now);
    cache.store("a.com", MakeResult("5.6.7.8", 60), 10, now);
    EXPECT_EQ(cache.size(), 1u);

    Result result;
    ASSERT_TRUE(cache.find("a.com", now, result));
    EXPECT_EQ(result.a_vec[0].ip.toString(), "5.6.7.8");
}

TEST(DnsCache, evict_earliest_expired_when_full)
{
    DnsCache cache(2);
    const auto now = DnsCache::Clock::now();

    cache.store("a.com", MakeResult("1.1.1.1", 60), 10, now);
    cache.store("b.com", MakeResult("2.2.2.2", 60), 20, now);
    cache.store("c.com", MakeResult("3.3.3.3", 60), 30, now);

    EXPECT_EQ(cache.size(), 2u);

    Result result;
    EXPECT_FALSE(cache.find("a.com", now, result));
    EXPECT_TRUE(cache.find("b.com", now, result));
    EXPECT_TRUE(cache.find("c.com", now, result));
}

TEST(DnsCache, prune_expired_entries)
{
    DnsCache cache(8);
    const auto now = DnsCache::Clock::now();

    cache.store("a.com", MakeResult("1.1.1.1", 60), 1, now);
    cache.store("b.com", MakeResult("2.2.2.2", 60), 10, now);

    EXPECT_EQ(cache.prune(now + std::chrono::seconds(2)), 1u);
    EXPECT_EQ(cache.size(), 1u);

    cache.clear();
    EXPECT_EQ(cache.size(), 0u);
}