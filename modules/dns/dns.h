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
#ifndef TBOX_DNS_DNS_H_20261126
#define TBOX_DNS_DNS_H_20261126

#include <functional>

#include <tbox/base/cabinet_token.h>
#include <tbox/base/defines.h>
#include <tbox/event/forward.h>

#include "types.h"

namespace tbox {
namespace dns {

/// 域名解析
///
/// 查询顺序：hosts 文件 -> TTL 缓存 -> DNS 服务器。
/// 所有接口与回调都在构造时传入的 event::Loop 线程内执行；
class Dns {
  public:
    using Token = cabinet::Token;

    enum class Source {
        kHosts,     //!< 来自 hosts 文件
        kCache,     //!< 来自 TTL 缓存
        kDns,       //!< 来自实时 DNS 查询
    };

    using Callback = std::function<void(const Result &result, Source source)>;

    struct Config {
        IPAddressVec  servers;                   //!< 空 = 读取 /etc/resolv.conf
        std::string hosts_file = "/etc/hosts";   //!< 空 = 不启用 hosts 查询
        bool     enable_cache = true;
        uint32_t min_ttl = 1;                    //!< 缓存 TTL 下限（秒）
        uint32_t max_ttl = 86400;                //!< 缓存 TTL 上限（秒）
        uint32_t negative_ttl = 30;              //!< NXDOMAIN 负缓存（秒），0 = 关闭
        size_t   max_cache_entries = 1024;
    };

  public:
    explicit Dns(event::Loop *wp_loop);
    ~Dns();

    NONCOPYABLE(Dns);

    bool initialize();
    bool initialize(const Config &cfg);
    void cleanup();
    bool isInitialized() const;

    /// 查询 A 记录；所有回调均在 Loop 线程异步触发
    /// @return 查询凭据；空 Token 表示未初始化、域名为空或回调为空
    Token query(const std::string &domain, const Callback &cb);

    /// 取消尚未回调的查询
    bool cancel(Token token);

    /// 重新加载 hosts 文件；失败时保留旧表并返回 false
    bool reloadHosts();

    void   clearCache();
    size_t cacheSize() const;

  private:
    class Impl;
    Impl *impl_ = nullptr;
};

}
}

#endif //TBOX_DNS_DNS_H_20261126
