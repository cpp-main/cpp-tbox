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
#ifndef TBOX_MDNS_QUERY_SENDER_H_20261118
#define TBOX_MDNS_QUERY_SENDER_H_20261118

#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "dns_name.h"
#include "dns_record.h"

namespace tbox {
namespace mdns {

/**
 * 查询重发调度器
 *
 * 为每个 (name, type) 维护一个重发任务：首次立即发送，之后按
 * start_interval 起、逐次翻倍、上限 max_interval 的间隔重发。
 * 收到应答后由上层调用 remove() 停止。
 */
class QuerySender {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using Duration = std::chrono::milliseconds;

    struct QueryId {
        DnsName name;
        uint16_t type = 0;
    };
    using SendCallback = std::function<void(const std::vector<QueryId> &queries)>;

    explicit QuerySender(Duration start_interval = Duration(1000),
                         Duration max_interval = Duration(60000));

    void setIntervals(Duration start_interval, Duration max_interval);
    void setJitterPercent(int percent);     //!< 0~50，默认 0

    //! 添加查询任务（已存在则忽略），首次在 now 立即发送
    void add(const DnsName &name, uint16_t type, TimePoint now);
    void remove(const DnsName &name, uint16_t type);
    bool has(const DnsName &name, uint16_t type) const;
    bool empty() const { return jobs_.empty(); }
    void clear();

    //! 驱动到期的查询；同一时刻到期的多个查询会合并为一次回调
    void tick(TimePoint now, const SendCallback &send);

  private:
    using Key = std::string;
    static Key MakeKey(const DnsName &name, uint16_t type);

    struct Job {
        QueryId id;
        TimePoint next_send;
        Duration interval;
        int attempts = 0;
    };

  private:
    Duration start_interval_;
    Duration max_interval_;
    int jitter_percent_ = 0;
    std::map<Key, Job> jobs_;
};

}
}

#endif //TBOX_MDNS_QUERY_SENDER_H_20261118