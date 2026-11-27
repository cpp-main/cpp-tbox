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
#ifndef TBOX_MDNS_BROWSER_H_20261118
#define TBOX_MDNS_BROWSER_H_20261118

#include <chrono>
#include <functional>
#include <map>
#include <string>

#include <tbox/base/cabinet.hpp>
#include <tbox/base/defines.h>

#include "query_sender.h"
#include "record_cache.h"
#include "service_info.h"

namespace tbox {
namespace mdns {

/**
 * 单个浏览会话
 *
 * 按服务类型查询 PTR，并从缓存中聚合 SRV/TXT/A，拼装出 ServiceInstance。
 * 发现（found）只在首次拼装完整时回调一次；缓存中 PTR 消失（TTL 到期或
 * goodbye）时回调 lost。
 */
class Browser {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using Token = cabinet::Token;

    using FoundCallback = std::function<void(Token, const ServiceInstance&)>;
    using LostCallback  = std::function<void(Token, const ServiceInstance&)>;
    using SendQueries   = std::function<void(const std::vector<QuerySender::QueryId> &queries)>;

    Browser(Token token, const DnsName &type_fqdn,
            const FoundCallback &on_found, const LostCallback &on_lost,
            const RecordCache *cache,
            std::chrono::milliseconds start_interval,
            std::chrono::milliseconds max_interval);

    NONCOPYABLE(Browser);

    void start(TimePoint now);
    void stop();

    //! 发送到期查询，并从缓存重新计算结果
    void tick(TimePoint now, const SendQueries &send);

    //! 仅根据缓存刷新结果（响应到达后调用）
    void reconcile(TimePoint now);

    bool isRunning() const { return running_; }
    size_t foundCount() const;
    Token token() const { return token_; }
    const DnsName& typeFqdn() const { return type_fqdn_; }

  private:
    struct InstanceState {
        ServiceInstance info;
        bool found = false;
    };

  private:
    Token token_;
    DnsName type_fqdn_;
    FoundCallback on_found_;
    LostCallback on_lost_;
    const RecordCache *cache_;
    QuerySender sender_;
    bool running_ = false;
    std::map<std::string, InstanceState> instances_;    //!< key: 实例完整名的 canonical
};

}
}

#endif //TBOX_MDNS_BROWSER_H_20261118