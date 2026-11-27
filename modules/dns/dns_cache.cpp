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
#include "dns_cache.h"

namespace tbox {
namespace dns {

DnsCache::DnsCache(size_t max_entries) :
    max_entries_(max_entries)
{
}

bool DnsCache::find(const std::string &key, TimePoint now, Result &result)
{
    auto iter = entries_.find(key);
    if (iter == entries_.end())
        return false;

    if (now >= iter->second.expire_at) {
        entries_.erase(iter);
        return false;
    }

    result = iter->second.result;
    return true;
}

void DnsCache::store(const std::string &key, const Result &result, uint32_t ttl_sec, TimePoint now)
{
    if (ttl_sec == 0 || max_entries_ == 0)
        return;

    prune(now);

    auto iter = entries_.find(key);
    if (iter == entries_.end() && entries_.size() >= max_entries_) {
        //! 淘汰最早到期的记录
        auto victim = entries_.begin();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->second.expire_at < victim->second.expire_at)
                victim = it;
        }
        entries_.erase(victim);
    }

    Entry &entry = entries_[key];
    entry.result = result;
    entry.expire_at = now + std::chrono::seconds(ttl_sec);
}

size_t DnsCache::prune(TimePoint now)
{
    size_t count = 0;
    for (auto iter = entries_.begin(); iter != entries_.end(); ) {
        if (now >= iter->second.expire_at) {
            iter = entries_.erase(iter);
            ++count;
        } else {
            ++iter;
        }
    }
    return count;
}

void DnsCache::clear()
{
    entries_.clear();
}

size_t DnsCache::size() const
{
    return entries_.size();
}

}
}
