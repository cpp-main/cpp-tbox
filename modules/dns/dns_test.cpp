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

#include <unistd.h>
#include <chrono>
#include <string>
#include <vector>

#include <tbox/base/log_output.h>
#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>
#include <tbox/network/ip_address.h>
#include <tbox/util/fs.h>

#include "dns.h"

using namespace tbox;
using namespace tbox::event;
using namespace tbox::network;
using namespace tbox::dns;

namespace {

struct QueryOutcome {
    bool called = false;
    Result result;
    Dns::Source source = Dns::Source::kDns;
};

QueryOutcome QuerySync(Dns &dns, Loop *loop, const std::string &domain,
                       std::chrono::milliseconds timeout)
{
    QueryOutcome outcome;
    dns.query(domain, [&](const Result &result, Dns::Source source) {
        outcome.called = true;
        outcome.result = result;
        outcome.source = source;
        loop->exitLoop();
    });

    loop->exitLoop(timeout);
    loop->runLoop();
    return outcome;
}

std::string MakeHostsFile(const std::string &tag)
{
    return "/tmp/tbox_dns_" + tag + "_" + std::to_string(getpid()) + ".txt";
}

Dns::Config MakeDnsConfig()
{
    Dns::Config cfg;
    cfg.hosts_file.clear();
    cfg.servers = {
        IPAddress::FromString("114.114.114.114"),
        IPAddress::FromString("8.8.8.8")
    };
    return cfg;
}

}

TEST(Dns, hosts_preferred_over_dns)
{
    const std::string hosts_file = MakeHostsFile("hosts");
    ASSERT_TRUE(util::fs::WriteStringToTextFile(hosts_file,
        "127.0.0.1 test.local alias.local\n"
        "10.0.0.2  test.local\n"));

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns::Config cfg;
    cfg.hosts_file = hosts_file;
    cfg.servers = { IPAddress::FromString("0.0.0.0") };  //!< 确保 hosts 未命中时不会访问真实 DNS

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(cfg));

    const auto outcome = QuerySync(dns, loop, "test.local", std::chrono::milliseconds(300));
    EXPECT_TRUE(outcome.called);
    EXPECT_EQ(outcome.source, Dns::Source::kHosts);
    EXPECT_EQ(outcome.result.status, Result::Status::kSuccess);
    ASSERT_EQ(outcome.result.a_vec.size(), 2u);
    EXPECT_EQ(outcome.result.a_vec[0].ip.toString(), "127.0.0.1");
    EXPECT_EQ(outcome.result.a_vec[1].ip.toString(), "10.0.0.2");

    ::unlink(hosts_file.c_str());
}

TEST(Dns, reload_hosts)
{
    const std::string hosts_file = MakeHostsFile("reload");
    ASSERT_TRUE(util::fs::WriteStringToTextFile(hosts_file, "127.0.0.1 test.local\n"));

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns::Config cfg;
    cfg.hosts_file = hosts_file;
    cfg.servers = { IPAddress::FromString("0.0.0.0") };

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(cfg));

    auto outcome = QuerySync(dns, loop, "test.local", std::chrono::milliseconds(300));
    ASSERT_TRUE(outcome.called);
    ASSERT_EQ(outcome.result.a_vec.size(), 1u);
    EXPECT_EQ(outcome.result.a_vec[0].ip.toString(), "127.0.0.1");

    ASSERT_TRUE(util::fs::WriteStringToTextFile(hosts_file, "10.1.2.3 test.local\n"));
    EXPECT_TRUE(dns.reloadHosts());

    outcome = QuerySync(dns, loop, "test.local", std::chrono::milliseconds(300));
    ASSERT_TRUE(outcome.called);
    ASSERT_EQ(outcome.result.a_vec.size(), 1u);
    EXPECT_EQ(outcome.result.a_vec[0].ip.toString(), "10.1.2.3");

    ::unlink(hosts_file.c_str());
    EXPECT_FALSE(dns.reloadHosts());

    outcome = QuerySync(dns, loop, "test.local", std::chrono::milliseconds(300));
    ASSERT_TRUE(outcome.called);
    ASSERT_EQ(outcome.result.a_vec.size(), 1u);
    EXPECT_EQ(outcome.result.a_vec[0].ip.toString(), "10.1.2.3");
}

TEST(Dns, cancel_hosts_delivery)
{
    const std::string hosts_file = MakeHostsFile("cancel_hosts");
    ASSERT_TRUE(util::fs::WriteStringToTextFile(hosts_file, "127.0.0.1 test.local\n"));

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns::Config cfg;
    cfg.hosts_file = hosts_file;
    cfg.servers = { IPAddress::FromString("0.0.0.0") };

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(cfg));

    bool called = false;
    auto token = dns.query("test.local", [&](const Result &, Dns::Source) {
        called = true;
    });
    ASSERT_FALSE(token.isNull());
    EXPECT_TRUE(dns.cancel(token));

    loop->exitLoop(std::chrono::milliseconds(200));
    loop->runLoop();

    EXPECT_FALSE(called);

    ::unlink(hosts_file.c_str());
}

TEST(Dns, dns_and_cache)
{
    LogOutput_Enable();

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(MakeDnsConfig()));

    auto first = QuerySync(dns, loop, "www.baidu.com", std::chrono::seconds(3));
    ASSERT_TRUE(first.called);
    EXPECT_EQ(first.result.status, Result::Status::kSuccess);
    EXPECT_EQ(first.source, Dns::Source::kDns);
    ASSERT_FALSE(first.result.a_vec.empty());

    auto second = QuerySync(dns, loop, "www.baidu.com", std::chrono::milliseconds(300));
    ASSERT_TRUE(second.called);
    EXPECT_EQ(second.result.status, Result::Status::kSuccess);
    EXPECT_EQ(second.source, Dns::Source::kCache);

    LogOutput_Disable();
}

TEST(Dns, concurrent_queries_are_coalesced)
{
    LogOutput_Enable();

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(MakeDnsConfig()));

    bool first_dns = false;
    bool second_dns = false;
    bool third_cache = false;
    int count = 0;

    std::function<void(const Result &, Dns::Source)> on_result;
    on_result = [&](const Result &result, Dns::Source source) {
        if (result.status == Result::Status::kSuccess && source == Dns::Source::kDns) {
            if (count == 0)
                first_dns = true;
            else
                second_dns = true;
        }

        if (++count == 2) {
            dns.query("www.baidu.com", [&](const Result &result2, Dns::Source source2) {
                if (result2.status == Result::Status::kSuccess && source2 == Dns::Source::kCache)
                    third_cache = true;
                loop->exitLoop();
            });
        }
    };

    dns.query("www.baidu.com", on_result);
    dns.query("www.baidu.com", on_result);

    loop->exitLoop(std::chrono::seconds(5));
    loop->runLoop();

    EXPECT_TRUE(first_dns);
    EXPECT_TRUE(second_dns);
    EXPECT_TRUE(third_cache);

    LogOutput_Disable();
}

TEST(Dns, negative_cache)
{
    LogOutput_Enable();

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(MakeDnsConfig()));

    auto first = QuerySync(dns, loop, "wwww.this_domain_should_not_exist.com",
                           std::chrono::seconds(3));
    ASSERT_TRUE(first.called);
    EXPECT_EQ(first.result.status, Result::Status::kDomainError);
    EXPECT_EQ(first.source, Dns::Source::kDns);

    auto second = QuerySync(dns, loop, "wwww.this_domain_should_not_exist.com",
                            std::chrono::milliseconds(300));
    ASSERT_TRUE(second.called);
    EXPECT_EQ(second.result.status, Result::Status::kDomainError);
    EXPECT_EQ(second.source, Dns::Source::kCache);

    LogOutput_Disable();
}

TEST(Dns, cancel_dns_query)
{
    LogOutput_Enable();

    Loop *loop = Loop::New();
    SetScopeExitAction([&] { CHECK_DELETE_RESET_OBJ(loop); });

    Dns dns(loop);
    ASSERT_TRUE(dns.initialize(MakeDnsConfig()));

    bool called = false;
    auto token = dns.query("www.baidu.com", [&](const Result &, Dns::Source) {
        called = true;
    });
    ASSERT_FALSE(token.isNull());
    EXPECT_TRUE(dns.cancel(token));

    loop->exitLoop(std::chrono::seconds(3));
    loop->runLoop();

    EXPECT_FALSE(called);

    LogOutput_Disable();
}