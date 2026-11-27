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
#include <chrono>
#include <iostream>
#include <string>

#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>
#include <tbox/dns/dns.h>

using namespace tbox;

namespace {

const char* SourceName(dns::Dns::Source source)
{
    switch (source) {
        case dns::Dns::Source::kHosts: return "hosts";
        case dns::Dns::Source::kCache: return "cache";
        case dns::Dns::Source::kDns:   return "dns";
    }
    return "unknown";
}

const char* StatusName(dns::Result::Status status)
{
    switch (status) {
        case dns::Result::Status::kSuccess:     return "success";
        case dns::Result::Status::kDomainError: return "domain-error";
        case dns::Result::Status::kAllDnsFail:  return "all-dns-fail";
        case dns::Result::Status::kTimeout:     return "timeout";
        case dns::Result::Status::kFail:        return "fail";
    }
    return "unknown";
}

void PrintResult(const dns::Result &result, dns::Dns::Source source)
{
    std::cout << "source=" << SourceName(source)
              << " status=" << StatusName(result.status) << std::endl;

    for (const auto &a : result.a_vec)
        std::cout << "  A " << a.ip.toString() << " ttl=" << a.ttl << std::endl;

    for (const auto &cname : result.cname_vec)
        std::cout << "  CNAME " << cname.cname
                  << " ttl=" << cname.ttl << std::endl;
}

}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " <domain>" << std::endl;
        return 0;
    }

    const std::string domain = argv[1];

    event::Loop *loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    dns::Dns dns(loop);
    if (!dns.initialize()) {
        std::cerr << "dns initialize fail" << std::endl;
        return 1;
    }

    //! 连续查询两次：第二次通常会命中缓存，可直接观察 Source 的变化
    dns.query(domain, [&](const dns::Result &result, dns::Dns::Source source) {
        PrintResult(result, source);

        dns.query(domain, [&](const dns::Result &result2, dns::Dns::Source source2) {
            PrintResult(result2, source2);
            loop->exitLoop();
        });
    });

    loop->exitLoop(std::chrono::seconds(5));
    loop->runLoop();

    return 0;
}