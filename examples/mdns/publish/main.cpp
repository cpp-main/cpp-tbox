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
#include <cstdlib>
#include <iostream>
#include <string>

#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>
#include <tbox/event/signal_event.h>

#include <tbox/mdns/mdns.h>

using namespace tbox;
using namespace tbox::mdns;

int main(int argc, char **argv)
{
    //! 用法: publish [instance] [service-type] [port]
    //!   publish                               # 默认示例服务
    //!   publish "SN1.R2" _ws._tcp 12345       # 模拟一台 model 为 R2 的机器人
    const std::string instance = (argc > 1) ? argv[1] : "cpp-tbox demo";
    const std::string service_type = (argc > 2) ? argv[2] : "_tbox-demo._tcp";
    const int port = (argc > 3) ? std::atoi(argv[3]) : 12345;

    if (port <= 0 || port > 65535) {
        std::cerr << "invalid port: " << port << std::endl;
        return 3;
    }

    auto sp_loop = event::Loop::New();
    SetScopeExitAction([sp_loop] {
        sp_loop->cleanup();
        delete sp_loop;
    });

    Mdns mdns(sp_loop);

    Mdns::Config cfg;
    //!< 如需指定网卡：cfg.interfaces = {"eth0"};
    if (!mdns.initialize(cfg)) {
        std::cerr << "mDNS initialize fail" << std::endl;
        return 1;
    }

    ServiceInfo service;
    service.instance = instance;
    service.type = service_type;
    service.port = static_cast<uint16_t>(port);
    service.txt = {{"path", "/"}, {"version", "1.0"}};

    //! 若实例名形如 <sn>.<model>，补充 TXT model 便于客户端按型号过滤
    const auto dot_pos = service.instance.rfind('.');
    if (dot_pos != std::string::npos && dot_pos + 1 < service.instance.size())
        service.txt.emplace_back("model", service.instance.substr(dot_pos + 1));

    if (mdns.publish(service).isNull()) {
        std::cerr << "publish service fail" << std::endl;
        return 2;
    }

    std::cout << "publishing '" << service.instance << "." << service.type
              << "' on host '" << mdns.hostname() << ".local', port " << service.port << std::endl;
    std::cout << "press Ctrl+C to stop" << std::endl;

    auto sp_signal = sp_loop->newSignalEvent();
    SetScopeExitAction([sp_signal] { delete sp_signal; });
    sp_signal->initialize({SIGINT, SIGTERM}, event::Event::Mode::kOneshot);
    sp_signal->setCallback([&] (int) { sp_loop->exitLoop(); });
    sp_signal->enable();

    sp_loop->runLoop();

    //!< 发送 goodbye（也可以在析构时自动清理）
    mdns.cleanup();
    return 0;
}