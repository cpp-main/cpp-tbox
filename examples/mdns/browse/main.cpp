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
#include <cctype>
#include <iostream>
#include <sstream>
#include <string>

#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>
#include <tbox/event/signal_event.h>

#include <tbox/mdns/mdns.h>

using namespace tbox;
using namespace tbox::mdns;

namespace {

std::string ToLower(std::string str)
{
    for (char &ch : str)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return str;
}

/**
 * 提取服务实例的 model
 *
 * DNS-SD 没有通配符查询，只能浏览整个服务类型后在客户端过滤。
 * 这里优先读取 TXT 中的 model 字段（key 按 DNS-SD 规则大小写不敏感），
 * 退化时按 <sn>.<model> 约定取实例名最后一个 '.' 之后的部分。
 */
std::string ExtractModel(const ServiceInstance &service)
{
    for (const auto &item : service.txt) {
        if (ToLower(item.first) == "model")
            return item.second;
    }

    const auto pos = service.instance.rfind('.');
    if (pos != std::string::npos && pos + 1 < service.instance.size())
        return service.instance.substr(pos + 1);

    return std::string();
}

void PrintService(const char *prefix, const ServiceInstance &service, const std::string &model)
{
    std::ostringstream oss;
    oss << prefix << " " << service.full_name
        << " -> " << service.host << ":" << service.port << " [";
    for (size_t i = 0; i < service.addrs.size(); ++i) {
        if (i > 0)
            oss << ", ";
        oss << service.addrs[i].toString();
    }
    oss << "]";
    if (!model.empty())
        oss << " model=" << model;
    for (const auto &item : service.txt) {
        if (ToLower(item.first) == "model")    //!< 上面已单独输出
            continue;
        oss << " " << item.first << "=" << item.second;
    }
    std::cout << oss.str() << std::endl;
}

}

int main(int argc, char **argv)
{
    //! 用法: browse [service-type] [model]
    //!   browse                        # 浏览默认示例类型，不过滤
    //!   browse _ws._tcp                # 浏览全部 _ws 服务
    //!   browse _ws._tcp R2             # 只显示 model 为 R2 的服务
    const std::string service_type = (argc > 1) ? argv[1] : "_tbox-demo._tcp";
    const std::string model_filter = (argc > 2) ? argv[2] : std::string();

    auto sp_loop = event::Loop::New();
    SetScopeExitAction([sp_loop] {
        sp_loop->cleanup();
        delete sp_loop;
    });

    Mdns mdns(sp_loop);
    if (!mdns.initialize()) {
        std::cerr << "mDNS initialize fail" << std::endl;
        return 1;
    }

    auto browse_token = mdns.browse(service_type,
        [&] (Mdns::BwsToken, const ServiceInstance &service) {
            const std::string model = ExtractModel(service);
            if (!model_filter.empty() && model != model_filter)
                return;
            PrintService("found", service, model);
        },
        [&] (Mdns::BwsToken, const ServiceInstance &service) {
            const std::string model = ExtractModel(service);
            if (!model_filter.empty() && model != model_filter)
                return;
            PrintService("lost ", service, model);
        });

    if (browse_token.isNull()) {
        std::cerr << "browse fail" << std::endl;
        return 2;
    }

    std::cout << "browsing '" << service_type << "'";
    if (!model_filter.empty())
        std::cout << " (model=" << model_filter << ")";
    std::cout << ", press Ctrl+C to stop" << std::endl;

    auto sp_signal = sp_loop->newSignalEvent();
    SetScopeExitAction([sp_signal] { delete sp_signal; });
    sp_signal->initialize({SIGINT, SIGTERM}, event::Event::Mode::kOneshot);
    sp_signal->setCallback([&] (int) { sp_loop->exitLoop(); });
    sp_signal->enable();

    sp_loop->runLoop();

    mdns.cleanup();
    return 0;
}