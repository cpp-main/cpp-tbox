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
#include "query_sender.h"

#include <algorithm>
#include <cstdlib>

namespace tbox {
namespace mdns {

QuerySender::QuerySender(Duration start_interval, Duration max_interval) :
    start_interval_(start_interval),
    max_interval_(max_interval)
{ }

void QuerySender::setIntervals(Duration start_interval, Duration max_interval)
{
    start_interval_ = start_interval;
    max_interval_ = max_interval;
}

void QuerySender::setJitterPercent(int percent)
{
    if (percent < 0)
        percent = 0;
    if (percent > 50)
        percent = 50;
    jitter_percent_ = percent;
}

QuerySender::Key QuerySender::MakeKey(const DnsName &name, uint16_t type)
{
    std::string key = name.toCanonical();
    key.push_back(static_cast<char>(type >> 8));
    key.push_back(static_cast<char>(type & 0xFF));
    return key;
}

void QuerySender::add(const DnsName &name, uint16_t type, TimePoint now)
{
    const Key key = MakeKey(name, type);
    if (jobs_.find(key) != jobs_.end())
        return;

    Job job;
    job.id.name = name;
    job.id.type = type;
    job.next_send = now;
    job.interval = start_interval_;
    jobs_.emplace(key, std::move(job));
}

void QuerySender::remove(const DnsName &name, uint16_t type)
{
    jobs_.erase(MakeKey(name, type));
}

bool QuerySender::has(const DnsName &name, uint16_t type) const
{
    return jobs_.find(MakeKey(name, type)) != jobs_.end();
}

void QuerySender::clear()
{
    jobs_.clear();
}

namespace {
std::chrono::milliseconds ApplyJitter(std::chrono::milliseconds interval, int percent)
{
    if (percent <= 0)
        return interval;

    const int range = percent * 2 + 1;
    const int delta = std::rand() % range - percent;
    return interval + std::chrono::milliseconds(interval.count() * delta / 100);
}
}

void QuerySender::tick(TimePoint now, const SendCallback &send)
{
    std::vector<QueryId> due_queries;

    for (auto &item : jobs_) {
        Job &job = item.second;
        if (now < job.next_send)
            continue;

        due_queries.push_back(job.id);

        job.next_send = now + ApplyJitter(job.interval, jitter_percent_);
        job.interval = std::min(job.interval * 2, max_interval_);
        ++job.attempts;
    }

    if (!due_queries.empty() && send)
        send(due_queries);
}

}
}