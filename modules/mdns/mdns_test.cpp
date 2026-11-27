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

#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>

#include "mdns.h"

using namespace tbox;
using namespace tbox::event;
using namespace tbox::mdns;

namespace {

Mdns::Config MakeLoopbackConfig(const std::string &hostname)
{
    Mdns::Config cfg;
    cfg.hostname = hostname;
    cfg.interfaces = {"lo"};
    cfg.ignore_local_packets = false;
    cfg.check_ttl_255 = false;
    cfg.tick_interval = std::chrono::milliseconds(50);
    cfg.query_start_interval = std::chrono::milliseconds(100);
    cfg.query_max_interval = std::chrono::milliseconds(500);
    cfg.recv_buffer_size = 4096;
    return cfg;
}

}

TEST(Mdns, Lifecycle)
{
    Loop *sp_loop = Loop::New();
    SetScopeExitAction([sp_loop]{ sp_loop->cleanup(); delete sp_loop; });

    Mdns mdns(sp_loop);
    Mdns::Config cfg = MakeLoopbackConfig("mdns-lifecycle");

    if (!mdns.initialize(cfg))
        GTEST_SKIP() << "multicast/loopback is not available";

    EXPECT_TRUE(mdns.isInitialized());
    EXPECT_EQ(mdns.hostname(), "mdns-lifecycle");

    //! 重复 initialize 幂等
    EXPECT_TRUE(mdns.initialize(cfg));

    mdns.cleanup();
    mdns.cleanup();     //!< 重复 cleanup 幂等
    EXPECT_FALSE(mdns.isInitialized());

    ServiceInfo info;
    info.instance = "Dev";
    info.type = "_tbox_test._tcp";
    info.port = 80;
    EXPECT_TRUE(mdns.publish(info).isNull());
    EXPECT_TRUE(mdns.browse("_tbox_test._tcp", nullptr).isNull());
}

/**
 * 同一 Loop 上用两个实例（绑定 lo）验证发布 → 发现 → 解析 → goodbye → lost
 */
TEST(Mdns, LoopbackPublishAndBrowse)
{
    Loop *sp_loop = Loop::New();
    SetScopeExitAction([sp_loop]{ sp_loop->cleanup(); delete sp_loop; });

    Mdns publisher(sp_loop);
    Mdns browser_node(sp_loop);

    if (!publisher.initialize(MakeLoopbackConfig("mdns-pub")) ||
        !browser_node.initialize(MakeLoopbackConfig("mdns-browse"))) {
        publisher.cleanup();
        browser_node.cleanup();
        GTEST_SKIP() << "multicast/loopback is not available";
    }

    ServiceInfo info;
    info.instance = "SinkTest";
    info.type = "_tbox_test._tcp";
    info.port = 12345;
    info.txt = {{"k", "v"}};

    auto service_token = publisher.publish(info);
    ASSERT_FALSE(service_token.isNull());

    bool found = false;
    bool lost = false;
    ServiceInstance found_info;

    auto browse_token = browser_node.browse("_tbox_test._tcp",
        [&](Mdns::BwsToken, const ServiceInstance &instance) {
            found = true;
            found_info = instance;
        },
        [&](Mdns::BwsToken, const ServiceInstance &) {
            lost = true;
        });
    ASSERT_FALSE(browse_token.isNull());

    //! 等待发现
    sp_loop->exitLoop(std::chrono::seconds(4));
    sp_loop->runLoop();

    ASSERT_TRUE(found);
    EXPECT_EQ(found_info.instance, "SinkTest");
    EXPECT_EQ(found_info.type, "_tbox_test._tcp");
    EXPECT_EQ(found_info.domain, "local");
    EXPECT_EQ(found_info.port, 12345);
    EXPECT_FALSE(found_info.addrs.empty());
    ASSERT_EQ(found_info.txt.size(), 1u);
    EXPECT_EQ(found_info.txt[0].first, "k");
    EXPECT_EQ(found_info.txt[0].second, "v");

    //! 主动解析
    bool resolved = false;
    ServiceInstance resolved_info;
    EXPECT_TRUE(browser_node.resolve(found_info.full_name,
        [&](bool ok, const ServiceInstance &instance) {
            resolved = ok;
            resolved_info = instance;
        }));
    sp_loop->exitLoop(std::chrono::milliseconds(500));
    sp_loop->runLoop();
    EXPECT_TRUE(resolved);
    EXPECT_EQ(resolved_info.port, 12345);

    //! 撤销服务，等待 goodbye 触发 lost
    EXPECT_TRUE(publisher.withdrawService(service_token));

    sp_loop->exitLoop(std::chrono::seconds(3));
    sp_loop->runLoop();
    EXPECT_TRUE(lost);

    EXPECT_TRUE(browser_node.stopBrowse(browse_token));

    publisher.cleanup();
    browser_node.cleanup();
}

/**
 * 在 found 回调中 stopBrowse()：应延迟释放，不能 UAF（V3）
 */
TEST(Mdns, StopBrowseInsideCallback)
{
    Loop *sp_loop = Loop::New();
    SetScopeExitAction([sp_loop]{ sp_loop->cleanup(); delete sp_loop; });

    Mdns publisher(sp_loop);
    Mdns browser_node(sp_loop);

    if (!publisher.initialize(MakeLoopbackConfig("mdns-pub-cb")) ||
        !browser_node.initialize(MakeLoopbackConfig("mdns-browse-cb"))) {
        publisher.cleanup();
        browser_node.cleanup();
        GTEST_SKIP() << "multicast/loopback is not available";
    }

    ServiceInfo info;
    info.instance = "CBTest";
    info.type = "_tbox_cb._tcp";
    info.port = 4321;
    ASSERT_FALSE(publisher.publish(info).isNull());

    bool found = false;
    auto browse_token = browser_node.browse("_tbox_cb._tcp",
        [&](Mdns::BwsToken token, const ServiceInstance &) {
            found = true;
            //! 在回调内停止浏览：删除必须延迟到回调栈退出之后
            EXPECT_TRUE(browser_node.stopBrowse(token));
        });

    ASSERT_FALSE(browse_token.isNull());

    sp_loop->exitLoop(std::chrono::seconds(4));
    sp_loop->runLoop();

    EXPECT_TRUE(found);
    //! 延迟删除已执行，token 已失效
    EXPECT_FALSE(browser_node.stopBrowse(browse_token));

    publisher.cleanup();
    browser_node.cleanup();
}

/**
 * 在 found 回调中 cleanup()：应延迟到回调结束后执行（V3）
 */
TEST(Mdns, CleanupInsideCallback)
{
    Loop *sp_loop = Loop::New();
    SetScopeExitAction([sp_loop]{ sp_loop->cleanup(); delete sp_loop; });

    Mdns publisher(sp_loop);
    Mdns browser_node(sp_loop);

    if (!publisher.initialize(MakeLoopbackConfig("mdns-pub-cl")) ||
        !browser_node.initialize(MakeLoopbackConfig("mdns-browse-cl"))) {
        publisher.cleanup();
        browser_node.cleanup();
        GTEST_SKIP() << "multicast/loopback is not available";
    }

    ServiceInfo info;
    info.instance = "CleanupTest";
    info.type = "_tbox_cleanup._tcp";
    info.port = 4322;
    ASSERT_FALSE(publisher.publish(info).isNull());

    bool found = false;
    auto browse_token = browser_node.browse("_tbox_cleanup._tcp",
        [&](Mdns::BwsToken, const ServiceInstance &) {
            found = true;
            browser_node.cleanup();
        });

    ASSERT_FALSE(browse_token.isNull());

    sp_loop->exitLoop(std::chrono::seconds(4));
    sp_loop->runLoop();

    EXPECT_TRUE(found);
    EXPECT_FALSE(browser_node.isInitialized());
    EXPECT_FALSE(browser_node.stopBrowse(browse_token));

    publisher.cleanup();
}