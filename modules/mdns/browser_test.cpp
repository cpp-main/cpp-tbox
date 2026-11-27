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

#include "browser.h"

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

ResourceRecord MakeSrv(const DnsName &name, const DnsName &target, uint16_t port)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeSRV;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(true);
    rr.ttl = 120;
    rr.target = target;
    rr.srv_port = port;
    return rr;
}

ResourceRecord MakeTxt(const DnsName &name)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeTXT;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(true);
    rr.ttl = 4500;
    rr.txt = {{"path", "/"}};
    return rr;
}

ResourceRecord MakeA(const DnsName &name, const std::string &ip)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeA;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(true);
    rr.ttl = 120;
    rr.ip = network::IPAddress::FromString(ip);
    return rr;
}

}

TEST(Browser, FoundAndLost)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Dev"), type);
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache;
    cache.onResponse({
        MakePtr(type, instance, 120),
        MakeSrv(instance, host, 8080),
        MakeTxt(instance),
        MakeA(host, "192.168.1.10"),
    }, t0);

    int found_count = 0;
    int lost_count = 0;
    ServiceInstance found_info;

    Browser browser(cabinet::Token(1, 0), type,
        [&](Browser::Token, const ServiceInstance &info) { ++found_count; found_info = info; },
        [&](Browser::Token, const ServiceInstance &) { ++lost_count; },
        &cache, std::chrono::milliseconds(100), std::chrono::milliseconds(1000));

    browser.start(t0);
    browser.reconcile(t0);

    ASSERT_EQ(found_count, 1);
    EXPECT_EQ(found_info.instance, "Dev");
    EXPECT_EQ(found_info.type, "_http._tcp");
    EXPECT_EQ(found_info.domain, "local");
    EXPECT_EQ(found_info.host, "host.local");
    EXPECT_EQ(found_info.port, 8080);
    ASSERT_EQ(found_info.addrs.size(), 1u);
    EXPECT_EQ(found_info.addrs[0], network::IPAddress::FromString("192.168.1.10"));
    ASSERT_EQ(found_info.txt.size(), 1u);
    EXPECT_EQ(found_info.txt[0].first, "path");

    //! 重复 reconcile 不应重复 found
    browser.reconcile(t0);
    EXPECT_EQ(found_count, 1);

    //! 收到 goodbye 后应回调 lost
    auto removed = cache.onResponse({MakePtr(type, instance, 0)}, t0 + std::chrono::seconds(1));
    EXPECT_EQ(removed.size(), 1u);
    browser.reconcile(t0 + std::chrono::seconds(1));
    EXPECT_EQ(lost_count, 1);

    browser.stop();
}

TEST(Browser, WaitForAddress)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Dev"), type);
    const DnsName host = DnsName::FromString("host.local");

    RecordCache cache;
    cache.onResponse({
        MakePtr(type, instance, 120),
        MakeSrv(instance, host, 8080),
    }, t0);

    int found_count = 0;
    Browser browser(cabinet::Token(1, 0), type,
        [&](Browser::Token, const ServiceInstance &) { ++found_count; },
        nullptr, &cache, std::chrono::milliseconds(100), std::chrono::milliseconds(1000));

    browser.start(t0);
    browser.reconcile(t0);
    EXPECT_EQ(found_count, 0);      //!< 还没有 A 记录

    cache.onResponse({MakeA(host, "192.168.1.10")}, t0 + std::chrono::seconds(1));
    browser.reconcile(t0 + std::chrono::seconds(1));
    EXPECT_EQ(found_count, 1);

    browser.stop();
}

TEST(Browser, QueryUntilFound)
{
    const auto t0 = RecordCache::Clock::now();
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Dev"), type);

    RecordCache cache;
    int send_count = 0;
    Browser browser(cabinet::Token(1, 0), type, nullptr, nullptr, &cache,
                    std::chrono::milliseconds(100), std::chrono::milliseconds(1000));

    auto send = [&](const std::vector<QuerySender::QueryId> &queries) {
        ASSERT_EQ(queries.size(), 1u);
        EXPECT_EQ(queries[0].name, type);
        EXPECT_EQ(queries[0].type, kRRTypePTR);
        ++send_count;
    };

    browser.start(t0);
    browser.tick(t0, send);
    EXPECT_EQ(send_count, 1);

    //! 收到 PTR 后停止重发
    cache.onResponse({MakePtr(type, instance, 120)}, t0 + std::chrono::milliseconds(10));
    browser.reconcile(t0 + std::chrono::milliseconds(10));
    browser.tick(t0 + std::chrono::milliseconds(100), send);
    EXPECT_EQ(send_count, 1);

    //! PTR 消失后恢复查询
    cache.onResponse({MakePtr(type, instance, 0)}, t0 + std::chrono::milliseconds(200));
    browser.reconcile(t0 + std::chrono::milliseconds(200));
    browser.tick(t0 + std::chrono::milliseconds(200), send);
    EXPECT_EQ(send_count, 2);

    browser.stop();
}