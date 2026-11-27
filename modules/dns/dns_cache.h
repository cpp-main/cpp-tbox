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
#ifndef TBOX_DNS_DNS_CACHE_H_20261126
#define TBOX_DNS_DNS_CACHE_H_20261126

#include <chrono>
#include <cstdint>
#include <map>
#include <string>

#include "dns.h"

namespace tbox {
namespace dns {

/// DNS 结果缓存
///
/// 只负责按 key 存取与 TTL 过期，不关心 key 的语义；
/// 时间由调用方传入，便于单元测试。
class DnsCache {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    explicit DnsCache(size_t max_entries);

    /// 查找未过期记录；过期项顺手删除
    bool find(const std::string &key, TimePoint now, Result &result);

    /// 存入结果；ttl_sec 为 0 时不存
    void store(const std::string &key, const Result &result, uint32_t ttl_sec, TimePoint now);

    /// 删除所有过期项，返回删除数量
    size_t prune(TimePoint now);

    void clear();
    size_t size() const;

  private:
    struct Entry {
        Result result;
        TimePoint expire_at;
    };

    std::map<std::string, Entry> entries_;
    size_t max_entries_;
};

}
}

#endif //TBOX_DNS_DNS_CACHE_H_20261126
