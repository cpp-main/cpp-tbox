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
#include "record_cache.h"

#include <set>

namespace tbox {
namespace mdns {

RecordCache::RecordCache(uint32_t max_ttl, size_t max_keys, size_t max_records_per_key) :
    max_ttl_(max_ttl)
{
    setLimits(max_keys, max_records_per_key);
}

void RecordCache::setLimits(size_t max_keys, size_t max_records_per_key)
{
    max_keys_ = max_keys > 0 ? max_keys : 1;
    max_records_per_key_ = max_records_per_key > 0 ? max_records_per_key : 1;
}

RecordCache::Key RecordCache::MakeKey(const DnsName &name, uint16_t type)
{
    return Key(name.toCanonical(), type);
}

std::vector<ResourceRecord> RecordCache::onResponse(const std::vector<ResourceRecord> &records, TimePoint now)
{
    std::vector<ResourceRecord> removed;

    //! 先处理 cache-flush：同一响应中带清理位的键，先删除旧记录
    std::set<Key> flush_keys;
    for (const auto &rr : records) {
        if (rr.ttl > 0 && rr.isFlushCache())
            flush_keys.insert(MakeKey(rr.name, rr.type));
    }
    for (const auto &key : flush_keys)
        entries_.erase(key);

    for (const auto &rr : records) {
        const Key key = MakeKey(rr.name, rr.type);

        if (rr.ttl == 0) {
            //! goodbye：删除相同 rdata 的记录
            auto iter = entries_.find(key);
            if (iter == entries_.end())
                continue;

            auto &list = iter->second;
            const std::string rdata_key = rr.rdataKey();
            for (auto it = list.begin(); it != list.end(); ) {
                if (it->rr.rdataKey() == rdata_key) {
                    removed.push_back(it->rr);
                    it = list.erase(it);
                } else {
                    ++it;
                }
            }
            if (list.empty())
                entries_.erase(iter);
            continue;
        }

        const uint32_t ttl = (rr.ttl < max_ttl_) ? rr.ttl : max_ttl_;
        const std::string rdata_key = rr.rdataKey();

        auto iter = entries_.find(key);
        if (iter == entries_.end()) {
            //! 达到键数量上限后丢弃新键，避免远端无限增长缓存
            if (entries_.size() >= max_keys_)
                continue;
            iter = entries_.emplace(key, std::vector<Entry>()).first;
        }

        auto &list = iter->second;
        bool updated = false;
        for (auto &entry : list) {
            if (entry.rr.rdataKey() == rdata_key) {
                entry.rr = rr;
                entry.ttl = ttl;
                entry.expire_at = now + std::chrono::seconds(ttl);
                entry.refresh_stage = 0;
                updated = true;
                break;
            }
        }

        if (!updated) {
            //! 同一键下也限制记录数，避免单一名称被塞入海量 rdata
            if (list.size() >= max_records_per_key_)
                continue;

            Entry entry;
            entry.rr = rr;
            entry.ttl = ttl;
            entry.expire_at = now + std::chrono::seconds(ttl);
            list.push_back(std::move(entry));
        }
    }

    return removed;
}

std::vector<ResourceRecord> RecordCache::find(const DnsName &name, uint16_t type) const
{
    std::vector<ResourceRecord> result;
    auto iter = entries_.find(MakeKey(name, type));
    if (iter == entries_.end())
        return result;

    result.reserve(iter->second.size());
    for (const auto &entry : iter->second)
        result.push_back(entry.rr);
    return result;
}

void RecordCache::clear()
{
    entries_.clear();
}

void RecordCache::tick(TimePoint now, const RefreshCallback &on_refresh, const ExpireCallback &on_expire)
{
    std::set<Key> refreshed_keys;

    for (auto iter = entries_.begin(); iter != entries_.end(); ) {
        auto &list = iter->second;

        for (auto it = list.begin(); it != list.end(); ) {
            Entry &entry = *it;

            if (now >= entry.expire_at) {
                if (on_expire)
                    on_expire(entry.rr);
                it = list.erase(it);
                continue;
            }

            const int64_t ttl_ms = static_cast<int64_t>(entry.ttl) * 1000;
            const TimePoint start = entry.expire_at - std::chrono::milliseconds(ttl_ms);
            const int64_t elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count();

            int target_stage = 0;
            if (elapsed_ms * 100 >= ttl_ms * 95)
                target_stage = 4;
            else if (elapsed_ms * 100 >= ttl_ms * 90)
                target_stage = 3;
            else if (elapsed_ms * 100 >= ttl_ms * 85)
                target_stage = 2;
            else if (elapsed_ms * 100 >= ttl_ms * 80)
                target_stage = 1;

            if (target_stage > entry.refresh_stage) {
                entry.refresh_stage = target_stage;
                if (on_refresh && refreshed_keys.insert(iter->first).second) {
                    RefreshRequest request;
                    request.name = entry.rr.name;
                    request.type = entry.rr.type;
                    on_refresh(request);
                }
            }

            ++it;
        }

        if (list.empty())
            iter = entries_.erase(iter);
        else
            ++iter;
    }
}

}
}