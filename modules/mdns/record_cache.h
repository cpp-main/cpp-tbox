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
#ifndef TBOX_MDNS_RECORD_CACHE_H_20261118
#define TBOX_MDNS_RECORD_CACHE_H_20261118

#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "dns_record.h"

namespace tbox {
namespace mdns {

/**
 * mDNS 记录缓存
 *
 * - 按 (name, type) 维护一组记录，同一键下的多条 rdata 会同时保留（多网卡多地址）；
 * - 支持 cache-flush（同一响应中带清理位的记录会替换旧值）；
 * - TTL 为 0 视为 goodbye，立即失效；
 * - 在 TTL 的 80/85/90/95% 各触发一次刷新请求，100% 时过期；
 * - 键总数与每键记录数均有上限，防止远端通过大量应答耗尽内存。
 */
class RecordCache {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    struct RefreshRequest {
        DnsName name;
        uint16_t type = 0;
    };
    using RefreshCallback = std::function<void(const RefreshRequest&)>;
    using ExpireCallback  = std::function<void(const ResourceRecord&)>;

    explicit RecordCache(uint32_t max_ttl = 4500,
                         size_t max_keys = 1024,
                         size_t max_records_per_key = 8);

    //! 设置容量上限；max_keys / max_records_per_key 至少为 1
    void setLimits(size_t max_keys, size_t max_records_per_key);

    //! 处理一次响应中的记录；返回其中因 goodbye(TTL=0) 而删除的记录
    std::vector<ResourceRecord> onResponse(const std::vector<ResourceRecord> &records, TimePoint now);

    //! 查找某键当前的全部记录
    std::vector<ResourceRecord> find(const DnsName &name, uint16_t type) const;
    bool empty() const { return entries_.empty(); }
    size_t keyCount() const { return entries_.size(); }
    void clear();

    //! 驱动 TTL 刷新/过期
    void tick(TimePoint now, const RefreshCallback &on_refresh, const ExpireCallback &on_expire);

  private:
    struct Entry {
        ResourceRecord rr;
        TimePoint expire_at;
        uint32_t ttl = 0;
        int refresh_stage = 0;  //!< 0: 未刷新；1~4 对应 80/85/90/95%
    };
    using Key = std::pair<std::string, uint16_t>;   //!< (canonical name, type)

    static Key MakeKey(const DnsName &name, uint16_t type);

  private:
    uint32_t max_ttl_;
    size_t max_keys_ = 1024;
    size_t max_records_per_key_ = 8;
    std::map<Key, std::vector<Entry>> entries_;
};

}
}

#endif //TBOX_MDNS_RECORD_CACHE_H_20261118