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

#include "record_cache.h"

using namespace tbox;
using namespace tbox::mdns;

namespace {

ResourceRecord MakePtr(const DnsName &name, const DnsName &target, uint32_t ttl)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypePTR;
    rr.rclass = kRRClassIn;
    rr.ttl = ttl;
    rr.target = target;
    return rr;
}

ResourceRecord MakeSrv(const DnsName &name, const DnsName &target, uint16_t port, uint32_t ttl, bool flush)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeSRV;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(flush);
    rr.ttl = ttl;
    rr.target = target;
    rr.srv_port = port;
    return rr;
}

ResourceRecord MakeA(const DnsName &name, const std::string &ip, uint32_t ttl)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeA;
    rr.rclass = kRRClassIn;
    rr.ttl = ttl;
    rr.ip = network::IPAddress::FromString(ip);
    return rr;
}

}

TEST(RecordCache, AddAndFind)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Dev"), type);

    RecordCache cache;
    auto removed = cache.onResponse({MakePtr(type, instance, 100)}, t0);
    EXPECT_TRUE(removed.empty());
    EXPECT_EQ(cache.keyCount(), 1u);

    auto found = cache.find(type, kRRTypePTR);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].target, instance);

    //! 同一条记录再次到达时去重
    cache.onResponse({MakePtr(type, instance, 100)}, t0 + std::chrono::seconds(1));
    EXPECT_EQ(cache.find(type, kRRTypePTR).size(), 1u);
}

TEST(RecordCache, MultiRData)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache;
    cache.onResponse({
        MakeA(host, "192.168.1.10", 120),
        MakeA(host, "192.168.1.11", 120),
    }, t0);

    EXPECT_EQ(cache.find(host, kRRTypeA).size(), 2u);

    //! goodbye 只删除对应的一条
    auto removed = cache.onResponse({MakeA(host, "192.168.1.10", 0)}, t0 + std::chrono::seconds(1));
    EXPECT_EQ(removed.size(), 1u);
    auto left = cache.find(host, kRRTypeA);
    ASSERT_EQ(left.size(), 1u);
    EXPECT_EQ(left[0].ip, network::IPAddress::FromString("192.168.1.11"));
}

TEST(RecordCache, CacheFlush)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName instance = DnsName::FromString("Dev._http._tcp.local");
    const DnsName host1 = DnsName::FromString("host1.local");
    const DnsName host2 = DnsName::FromString("host2.local");

    RecordCache cache;
    cache.onResponse({MakeSrv(instance, host1, 80, 120, false)}, t0);
    EXPECT_EQ(cache.find(instance, kRRTypeSRV).size(), 1u);

    //! 带 cache-flush 的新记录应替换旧记录
    cache.onResponse({MakeSrv(instance, host2, 8080, 120, true)}, t0 + std::chrono::seconds(1));
    auto found = cache.find(instance, kRRTypeSRV);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].target, host2);
    EXPECT_EQ(found[0].srv_port, 8080);
}

TEST(RecordCache, RefreshStages)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache;
    cache.onResponse({MakeA(host, "192.168.1.10", 100)}, t0);

    int refresh_count = 0;
    int expire_count = 0;
    auto on_refresh = [&](const RecordCache::RefreshRequest &req) {
        EXPECT_EQ(req.name, host);
        EXPECT_EQ(req.type, kRRTypeA);
        ++refresh_count;
    };
    auto on_expire = [&](const ResourceRecord &) { ++expire_count; };

    cache.tick(t0 + std::chrono::seconds(79), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 0);

    cache.tick(t0 + std::chrono::seconds(80), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 1);

    cache.tick(t0 + std::chrono::seconds(84), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 1);

    cache.tick(t0 + std::chrono::seconds(85), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 2);

    cache.tick(t0 + std::chrono::seconds(90), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 3);

    cache.tick(t0 + std::chrono::seconds(95), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 4);

    cache.tick(t0 + std::chrono::seconds(99), on_refresh, on_expire);
    EXPECT_EQ(refresh_count, 4);
    EXPECT_EQ(expire_count, 0);

    cache.tick(t0 + std::chrono::seconds(100), on_refresh, on_expire);
    EXPECT_EQ(expire_count, 1);
    EXPECT_TRUE(cache.empty());
}

TEST(RecordCache, RefreshResetByNewResponse)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache;
    cache.onResponse({MakeA(host, "192.168.1.10", 100)}, t0);

    int refresh_count = 0;
    cache.tick(t0 + std::chrono::seconds(80), [&](const RecordCache::RefreshRequest &) { ++refresh_count; }, nullptr);
    EXPECT_EQ(refresh_count, 1);

    //! 新的响应会重置时间线
    cache.onResponse({MakeA(host, "192.168.1.10", 100)}, t0 + std::chrono::seconds(80));
    cache.tick(t0 + std::chrono::seconds(150), [&](const RecordCache::RefreshRequest &) { ++refresh_count; }, nullptr);
    EXPECT_EQ(refresh_count, 1);   //!< 新时间线的 80% 在 t0+160

    cache.tick(t0 + std::chrono::seconds(160), [&](const RecordCache::RefreshRequest &) { ++refresh_count; }, nullptr);
    EXPECT_EQ(refresh_count, 2);
}

TEST(RecordCache, MaxTTL)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache(100);
    cache.onResponse({MakeA(host, "192.168.1.10", 10000)}, t0);

    int expire_count = 0;
    auto on_expire = [&](const ResourceRecord &) { ++expire_count; };

    cache.tick(t0 + std::chrono::seconds(99), nullptr, on_expire);
    EXPECT_EQ(expire_count, 0);

    cache.tick(t0 + std::chrono::seconds(100), nullptr, on_expire);
    EXPECT_EQ(expire_count, 1);
}

/**
 * 键数量上限：远端不能用大量无关名称撑大缓存（V1）
 */
TEST(RecordCache, KeyLimit)
{
    const auto t0 = RecordCache::Clock::now();

    RecordCache cache(4500, 2, 8);
    cache.onResponse({
        MakeA(DnsName::FromString("host1.local"), "192.168.1.1", 120),
        MakeA(DnsName::FromString("host2.local"), "192.168.1.2", 120),
        MakeA(DnsName::FromString("host3.local"), "192.168.1.3", 120),
    }, t0);

    EXPECT_EQ(cache.keyCount(), 2u);
    EXPECT_TRUE(cache.find(DnsName::FromString("host3.local"), kRRTypeA).empty());

    //! 已有键的更新不受上限影响
    cache.onResponse({MakeA(DnsName::FromString("host1.local"), "192.168.1.1", 120)}, t0);
    EXPECT_EQ(cache.find(DnsName::FromString("host1.local"), kRRTypeA).size(), 1u);
}

/**
 * 同一键的记录数上限：单一名称也不能被塞入海量 rdata（V1）
 */
TEST(RecordCache, PerKeyLimit)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache(4500, 1024, 2);
    cache.onResponse({
        MakeA(host, "192.168.1.1", 120),
        MakeA(host, "192.168.1.2", 120),
        MakeA(host, "192.168.1.3", 120),
    }, t0);

    EXPECT_EQ(cache.find(host, kRRTypeA).size(), 2u);
}