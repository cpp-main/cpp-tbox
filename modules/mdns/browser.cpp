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
#include "browser.h"

#include <set>

namespace tbox {
namespace mdns {

Browser::Browser(Token token, const DnsName &type_fqdn,
                 const FoundCallback &on_found, const LostCallback &on_lost,
                 const RecordCache *cache,
                 std::chrono::milliseconds start_interval,
                 std::chrono::milliseconds max_interval) :
    token_(token),
    type_fqdn_(type_fqdn),
    on_found_(on_found),
    on_lost_(on_lost),
    cache_(cache),
    sender_(start_interval, max_interval)
{ }

void Browser::start(TimePoint now)
{
    running_ = true;
    sender_.add(type_fqdn_, kRRTypePTR, now);
}

void Browser::stop()
{
    running_ = false;
    sender_.clear();
    instances_.clear();
}

size_t Browser::foundCount() const
{
    size_t count = 0;
    for (const auto &item : instances_) {
        if (item.second.found)
            ++count;
    }
    return count;
}

void Browser::tick(TimePoint now, const SendQueries &send)
{
    if (!running_)
        return;

    sender_.tick(now, send);
    reconcile(now);
}

void Browser::reconcile(TimePoint now)
{
    (void)now;
    if (!running_ || cache_ == nullptr)
        return;

    const auto ptr_records = cache_->find(type_fqdn_, kRRTypePTR);

    std::set<std::string> alive;
    for (const auto &ptr_rr : ptr_records) {
        const DnsName &target = ptr_rr.target;
        if (!target.isSubDomainOf(type_fqdn_))
            continue;
        if (target.labelCount() != type_fqdn_.labelCount() + 1)
            continue;

        const std::string key = target.toCanonical();
        alive.insert(key);

        InstanceState &state = instances_[key];
        if (state.info.full_name.empty()) {
            state.info.instance = target.label(0);
            state.info.type = type_fqdn_.prefix(type_fqdn_.labelCount() - 1).toString();
            state.info.domain = type_fqdn_.label(type_fqdn_.labelCount() - 1);
            state.info.full_name = target.toString();
        }
        state.info.ttl = ptr_rr.ttl;

        const auto srv_records = cache_->find(target, kRRTypeSRV);
        if (srv_records.empty())
            continue;

        const auto &srv = srv_records.front();
        state.info.host = srv.target.toString();
        state.info.port = srv.srv_port;

        const auto a_records = cache_->find(srv.target, kRRTypeA);
        state.info.addrs.clear();
        for (const auto &a_rr : a_records)
            state.info.addrs.push_back(a_rr.ip);

        const auto txt_records = cache_->find(target, kRRTypeTXT);
        if (!txt_records.empty())
            state.info.txt = txt_records.front().txt;

        if (!state.info.addrs.empty() && !state.found) {
            state.found = true;
            if (on_found_)
                on_found_(token_, state.info);
        }
    }

    //! PTR 消失的实例 → lost
    for (auto iter = instances_.begin(); iter != instances_.end(); ) {
        if (alive.find(iter->first) == alive.end()) {
            if (iter->second.found && on_lost_)
                on_lost_(token_, iter->second.info);
            iter = instances_.erase(iter);
        } else {
            ++iter;
        }
    }

    //! 查询节奏：有结果就停止激进重发；没有结果则保持/恢复重发
    if (!ptr_records.empty())
        sender_.remove(type_fqdn_, kRRTypePTR);
    else if (!sender_.has(type_fqdn_, kRRTypePTR))
        sender_.add(type_fqdn_, kRRTypePTR, now);
}

}
}