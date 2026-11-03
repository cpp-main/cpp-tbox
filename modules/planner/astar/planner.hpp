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

#ifndef TBOX_PLANNER_ASTAR_PLANNER_HPP_20261104
#define TBOX_PLANNER_ASTAR_PLANNER_HPP_20261104

#include "problem.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tbox {
namespace planner {
namespace astar {

//! 搜索过程中交给 Planner::Options::on_progress 的进度快照。
struct Progress {
    std::size_t expanded = 0;  //!< 已扩展节点数
    std::size_t open = 0;      //!< open 队列大小
    std::size_t closed = 0;    //!< best 代价表大小
    std::size_t pruned = 0;    //!< 被 invariant 拒绝的子转移数
    double g = 0;              //!< 当前节点累计值（Makespan 下为时间）
    double h = 0;              //!< 当前节点的启发式值
    double f = 0;              //!< g + h
    double elapsed_sec = 0;    //!< 搜索开始以来的墙钟时间
};

//! 面向用户自定义状态的事件驱动前向规划器，支持持续动作和并发。
//! Status 子类，动作是虚函数，因此热路径上没有字符串键或容器。
//!
//! invariant 语义：Problem::invariant 接收状态、路径已流逝时间以及
//! 累计 Action::cost()，并在每个动作边界检查——applyStart 之后、
//! applyEnd 之后（无论时间是否推进或动作是否瞬时完成）——以及目标处。
//! 返回 false 会使该分支不可用，因此 `time <= deadline` / `cost <= budget`
//! 可以剪掉无法再满足限制的分支。
class Planner {
  public:
    struct Options {
        std::size_t max_nodes;    //!< 搜索节点预算
        double time_limit_sec;    //!< 墙钟预算；0 表示不限制
        //! 关闭表与 open 堆的可选容量提示。当预期搜索规模已知时使用；
        //! 0 表示让容器按需增长。
        std::size_t reserve_nodes;
        //! 通过回放计划填充 Step::after。该字段便于打印和调试，
        //! 但每个步骤需要一次状态克隆；延迟敏感路径可关闭。
        bool annotate_after;
        //! 可选的进度报告。最多每 `progress_every_nodes` 次扩展或
        //! `progress_every_sec` 秒（先触发者为准）在规划线程上调用一次。
        //! 返回 false 会中止搜索，结果为 `cancelled == true` 的 Schedule。
        //! 回调不得重入 plan()。
        std::function<bool(const Progress&)> on_progress;
        std::size_t progress_every_nodes;  //!< 0 表示关闭节点节流
        double progress_every_sec;         //!< 0 表示关闭时间节流
        //! 两个节流都关闭（0/0）表示“每个节点都报告”。
        Options()
          : max_nodes(1000000)
          , time_limit_sec(0)
          , reserve_nodes(0)
          , annotate_after(true)
          , on_progress()
          , progress_every_nodes(0)
          , progress_every_sec(0.0)
        { }
    };

    Schedule plan(const Problem& p, const Options& opts = {}) const;
};

namespace detail {

//! 非拥有搜索状态指针。搜索状态由 per-plan 的 StatusFactory
//! （或兜底所有者）管理，直到搜索图不再引用它们。
using StateRef = Status*;
using RunningEntry = std::pair<const Action*, double>;  //!< (动作, 结束时间)

inline void DestroyState(StatusFactory* factory, Status* state) {
    if (!state)
        return;
    if (factory)
        factory->destroy(state);
    else
        delete state;
}

//! 用于尚未进入 open/closed 结构的状态的小型所有权守卫。
//! 当状态已转移给 `best` 或 open 队列后，调用 release() 释放守卫。
class StateGuard {
  public:
    StateGuard(Status* state, StatusFactory* factory)
      : state_(state), factory_(factory), owned_(true) {}

    ~StateGuard() {
        if (owned_)
            DestroyState(factory_, state_);
    }

    StateGuard(const StateGuard&) = delete;
    StateGuard& operator=(const StateGuard&) = delete;

    void release() { owned_ = false; }

  private:
    Status* state_;
    StatusFactory* factory_;
    bool owned_;
};

inline bool RunningLess(const RunningEntry& a, const RunningEntry& b) {
    if (a.second != b.second)
        return a.second < b.second;
    return a.first < b.first;
}

inline double TimeEpsilon(double t) {
    return 1e-9 * std::max(1.0, std::abs(t));
}

inline std::size_t HashCombine(std::size_t seed, std::size_t v) {
    return seed ^ (v + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2));
}

inline std::size_t HashDouble(double v) {
    if (v == 0.0)
        v = 0.0;  //!< 归一化 -0.0
    return std::hash<double>{}(v);
}

inline double SteadyNowSec() {
    using namespace std::chrono;
    return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
}

//! 带节流的 Progress 分发器，将进度交给 Options::on_progress。
//! 每次 plan() 调用构造一次。没有回调时只多一个 `if`；
//! 只有报告到期时才会读取时钟。
class ProgressTicker {
  public:
    explicit ProgressTicker(const Planner::Options& opts)
      : cb_(opts.on_progress)
      , every_nodes_(opts.progress_every_nodes)
      , every_sec_(opts.progress_every_sec)
      , next_at_(0)
      , start_(0.0)
      , last_(0.0)
    {
        if (cb_) {
            start_ = SteadyNowSec();
            last_ = start_;
        }
    }

    bool enabled() const { return static_cast<bool>(cb_); }

    //! 到期时投递一次报告。仅当回调要求停止搜索时返回 false。
    bool tick(std::size_t expanded, std::size_t open_size, std::size_t closed_size,
              std::size_t pruned, double g, double h) {
        if (!cb_)
            return true;
        const bool both_off = every_nodes_ == 0 && every_sec_ == 0;
        bool due = both_off || (every_nodes_ > 0 && expanded >= next_at_);
        //! 在大规模搜索中，每次扩展都读取时钟的开销很高。
        //! 启用时间节流时，每 64 次扩展采样一次；
        //! 回调仍会在请求间隔的很短时间内送达。
        if (!due && every_sec_ > 0 && (expanded & 63u) == 0)
            due = SteadyNowSec() - last_ >= every_sec_;
        if (!due)
            return true;

        const double now = SteadyNowSec();
        last_ = now;
        if (every_nodes_ > 0)
            next_at_ = expanded + every_nodes_;

        Progress pr;
        pr.expanded = expanded;
        pr.open = open_size;
        pr.closed = closed_size;
        pr.pruned = pruned;
        pr.g = g;
        pr.h = h;
        pr.f = g + h;
        pr.elapsed_sec = now - start_;
        return cb_(pr);
    }

  private:
    std::function<bool(const Progress&)> cb_;
    std::size_t every_nodes_;
    double every_sec_;
    std::size_t next_at_;
    double start_;
    double last_;
};

//! 节点身份 =（状态，时间，运行中动作集合）。
//! 哈希使用状态自身的 hash()（快速路径）；仅在哈希冲突时才回退到 equals() 比较。
struct NodeKey {
    StateRef state = nullptr;
    double t = 0;
    std::vector<RunningEntry> running;  //!< 按（结束时间，动作指针）排序
    //! 缓存完整 key 的哈希。在 state/t/running 最终确定后设置；
    //! NodeKey 一旦插入关闭表就不可再修改。
    std::size_t cached_hash = 0;

    bool operator==(const NodeKey& o) const {
        if (t != o.t || running != o.running)
            return false;
        //! 大多数查找比较的是同一个状态对象，此时跳过虚函数 equals()。
        return state == o.state || state->equals(*o.state);
    }
};

inline std::size_t ComputeNodeKeyHash(const NodeKey& k) {
    std::size_t h = k.state->hash();
    h = HashCombine(h, HashDouble(k.t));
    for (const auto& e : k.running) {
        h = HashCombine(h, std::hash<const Action*>{}(e.first));
        h = HashCombine(h, HashDouble(e.second));
    }
    return h;
}

struct NodeKeyHash {
    std::size_t operator()(const NodeKey& k) const { return k.cached_hash; }
};

const std::size_t kNoPath = static_cast<std::size_t>(-1);

struct SearchNode {
    NodeKey key;
    std::size_t path = kNoPath;
    double g = 0;             //!< 当前目标值
    double cost = 0;          //!< 已启动动作的 Action::cost() 总和
    double h = 0;             //!< 到目标的启发式值（无启发式时为 0）
    double f = 0;             //!< 缓存的 g + h
    std::uint64_t seq = 0;    //!< 确定性 tie-break 序号
};

//! open 堆和关闭表。这里刻意不包含智能指针：Step（以及 Step::after）
//! 只在最终结果中构造。
struct PathEntry {
    std::size_t parent;
    const Action* action;
    double start;
    double end;
};

//! 关闭表条目。`state` 由该条目拥有，并在 plan 清理时销毁；
//! NodeKey::state 是指向同一对象的非拥有视图。
struct BestEntry {
    double cost;
    StateRef state;
};

struct SearchNodeCmp {
    bool operator()(const SearchNode& a, const SearchNode& b) const {
        if (a.f != b.f)
            return a.f > b.f;
        if (a.cost != b.cost)
            return a.cost > b.cost;  //!< f 相同时优先选择成本更低的路径
        return a.seq > b.seq;
    }
};

class OpenQueue {
  public:
    bool empty() const { return c_.empty(); }
    std::size_t size() const { return c_.size(); }
    void reserve(std::size_t n) { c_.reserve(n); }

    void push(SearchNode node) {
        c_.push_back(std::move(node));
        std::push_heap(c_.begin(), c_.end(), cmp_);
    }

    SearchNode pop() {
        std::pop_heap(c_.begin(), c_.end(), cmp_);
        SearchNode node = std::move(c_.back());
        c_.pop_back();
        return node;
    }

  private:
    std::vector<SearchNode> c_;
    SearchNodeCmp cmp_;
};

}  // namespace detail

inline Schedule Planner::plan(const Problem& p, const Options& opts) const {
    if (!p.initial || !p.goal)
        return Schedule{};

    const auto& actions = p.actions;
    const std::size_t n = actions.size();

    auto invariant_holds_func = [&](const Status& s, double time, double cost) {
        return !p.invariant || p.invariant(s, time, cost);
    };

    auto is_goal_func = [&](const Status& s, double time, double cost) {
        return p.goal(s) && invariant_holds_func(s, time, cost);
    };

    auto heuristic_func = [&](const Status& s) -> double {
        return p.heuristic ? p.heuristic(s) : 0.0;
    };

    //! 回放计划，为每个 Step 填入“该动作完成后的状态”（供打印/调试）。
    //! 串行计划（同一时刻至多一个动作）下按序 applyStart+applyEnd 即可精确还原；
    //! 并发计划下该回放可能不精确，但不影响 makespan/steps/final_state。
    auto annotate_after_func = [&](std::vector<Step>& steps) {
        std::unique_ptr<Status> st(p.initial->clone());
        for (auto& step : steps) {
            step.action->applyStart(*st);
            step.action->applyEnd(*st);
            step.after = std::shared_ptr<const Status>(st->clone());
        }
    };

    if (is_goal_func(*p.initial, 0.0, 0.0)) {
        Schedule result;
        result.found = true;
        result.makespan = 0;
        result.final_state.reset(p.initial->clone());
        return result;
    }

    const double deadline = (opts.time_limit_sec > 0) ?  (detail::SteadyNowSec() + opts.time_limit_sec) : 0.0;

    //! 最优 A* 搜索
    using KeyBest = std::unordered_map<detail::NodeKey, detail::BestEntry, detail::NodeKeyHash>;
    KeyBest best; //! 已到达的状态 --> 代价表
    detail::OpenQueue open;
    if (opts.reserve_nodes > 0) {
        best.reserve(opts.reserve_nodes);
        open.reserve(opts.reserve_nodes);
    }

    std::vector<detail::PathEntry> paths;

    //! plan() 退出时仍位于 best/open 中的状态在这里统一释放。
    //! cleanup 对象在这些容器之后声明，因此会先于它们的（非拥有）析构函数执行。
    struct StateCleanup {
        KeyBest* best;
        detail::OpenQueue* open;
        StatusFactory* factory;

        StateCleanup(KeyBest* b, detail::OpenQueue* o, StatusFactory* f)
          : best(b), open(o), factory(f) {}

        ~StateCleanup() {
            for (KeyBest::iterator it = best->begin(); it != best->end(); ++it)
                detail::DestroyState(factory, it->second.state);
            while (!open->empty()) {
                detail::SearchNode node = open->pop();
                detail::DestroyState(factory, node.key.state);
            }
        }
    } cleanup(&best, &open, p.state_factory);

    auto clone_for_search = [&](const Status& src) -> Status* {
        return p.state_factory ? p.state_factory->clone(src) : src.clone();
    };

    std::uint64_t seq = 0;
    detail::SearchNode start;
    start.key.state = clone_for_search(*p.initial);
    detail::StateGuard start_guard(start.key.state, p.state_factory);
    start.key.t = 0;
    start.key.cached_hash = detail::ComputeNodeKeyHash(start.key);
    start.g = 0;
    start.cost = 0;
    start.h = heuristic_func(*start.key.state);
    start.f = start.g + start.h;
    start.seq = seq++;
    const double start_h = start.h;
    open.push(std::move(start));
    start_guard.release();

    detail::ProgressTicker ticker(opts);
    std::size_t expanded = 0;
    std::size_t pruned = 0;

    //! 搜索开始时的报告；也是第一个取消检查点。
    if (!ticker.tick(0, open.size(), best.size(), pruned, 0.0, start_h)) {
        Schedule r;
        r.cancelled = true;
        return r;
    }

    while (!open.empty()) {
        if (expanded >= opts.max_nodes)
            break;
        if (opts.time_limit_sec > 0 && detail::SteadyNowSec() > deadline)
            break;

        //! 弹出当前最优的节点进行延展
        detail::SearchNode cur = open.pop();
        //! 只有当前节点真正插入下面的关闭表时，关闭表才接管状态所有权。
        //! 在此之前，guard 会在所有退出路径（包括异常）上正确释放
        //! 被跳过节点的状态。
        detail::StateGuard cur_guard(cur.key.state, p.state_factory);

        //! 检查当前状态是否已经通过其它路径到达过
        auto inserted = best.emplace(cur.key, detail::BestEntry{cur.cost, cur.key.state});
        if (!inserted.second) {
            //! 如果当前路径还不如原有的路径，就直接抛弃
            if (inserted.first->second.cost <= cur.cost)
                continue;
            //! 否则，就用当前的路径替代原有的路径
            inserted.first->second.cost = cur.cost;
        } else {
            //! 所有权已转移给 best；表中的 key 持有同一个非拥有状态指针。
            cur_guard.release();
        }

        //! 反馈进度
        ++expanded;
        if (!ticker.tick(expanded, open.size(), best.size(), pruned, cur.g, cur.h)) {
            Schedule r;
            r.cancelled = true;
            return r;
        }

        //! 检查是否已经达到目标状态
        if (is_goal_func(*cur.key.state, cur.key.t, cur.cost)) {
            //! 如果到达，则终止搜索流程
            Schedule result;
            result.found = true;
            result.makespan = cur.key.t;
            result.cost = cur.cost;
            //! 生成路径
            for (std::size_t i = cur.path; i != detail::kNoPath; i = paths[i].parent) {
                const detail::PathEntry& entry = paths[i];
                Step step;
                step.action = entry.action;
                step.start = entry.start;
                step.end = entry.end;
                result.steps.push_back(std::move(step));
            }
            std::reverse(result.steps.begin(), result.steps.end());
            result.final_state.reset(cur.key.state->clone());
            //! 生成每一步的状态
            if (opts.annotate_after)
                annotate_after_func(result.steps);
            //! 退出
            return result;
        }

        //! 运行到这里，就是还没有到达目标状态
        //! 则继续延展当前状态下所有可能的路径
        for (std::size_t i = 0; i < n; ++i) {
            const Action& a = *actions[i];
            const bool concurrent = a.allowConcurrent();

            //! 如果 a 是串行动作，则不允许同一时刻再出现该动作
            if (!concurrent) {
                bool already_running = false;
                for (const auto& re : cur.key.running)
                    if (re.first == &a) {
                        already_running = true;
                        break;
                    }
                if (already_running)
                    continue;
            }

            //! 如果 a 路径不可行，则跳过
            if (!a.canStart(*cur.key.state))
                continue;

            const double action_cost = a.cost();
            const double next_cost = cur.cost + action_cost;
            const double duration = a.duration();

            Status* next = clone_for_search(*cur.key.state);
            detail::StateGuard next_guard(next, p.state_factory);
            a.applyStart(*next);

            detail::SearchNode child;
            child.key.t = cur.key.t;
            child.key.running = cur.key.running;
            double end_time = cur.key.t;

            //! 检查当前的动作是否是耗时的动作
            if (duration > 0) {
                //! 动作开始时的硬约束；路径成本已包含当前动作。
                if (!invariant_holds_func(*next, cur.key.t, next_cost)) {
                    ++pruned;
                    continue;
                }
                child.key.running.push_back({&a, cur.key.t + duration});
                std::sort(child.key.running.begin(), child.key.running.end(), detail::RunningLess);
                end_time = cur.key.t + duration;
            } else {
                //! 如果是瞬时的动作，则立即完成
                a.applyEnd(*next);
                if (!invariant_holds_func(*next, cur.key.t, next_cost)) {
                    ++pruned;
                    continue;
                }
            }

            child.key.state = next;
            child.key.cached_hash = detail::ComputeNodeKeyHash(child.key);
            child.path = paths.size();
            paths.push_back(detail::PathEntry{cur.path, &a, cur.key.t, end_time});
            child.g = cur.g + (p.objective == Objective::kTotalCost ? action_cost : 0.0);
            child.cost = next_cost;
            child.h = heuristic_func(*child.key.state);
            child.f = child.g + child.h;
            child.seq = seq++;
            open.push(std::move(child));
            next_guard.release(); //! 子节点已进入 open 队列；本轮循环结束时不能再由 guard 释放。
        }

        //! 2) 将时间推进到下一个动作完成时刻（仅当有动作正在运行）。
        if (!cur.key.running.empty()) {
            const double t_next = cur.key.running.front().second;
            const double eps = detail::TimeEpsilon(t_next);

            Status* next = clone_for_search(*cur.key.state);
            detail::StateGuard next_guard(next, p.state_factory);
            std::vector<detail::RunningEntry> still;
            //! running 已按结束时间排序，因此在 t_next 完成动作构成前缀。
            std::size_t finished = 0;
            while (finished < cur.key.running.size() && cur.key.running[finished].second <= t_next + eps) {
                cur.key.running[finished].first->applyEnd(*next);
                ++finished;
            }
            still.reserve(cur.key.running.size() - finished);
            for (std::size_t i = finished; i < cur.key.running.size(); ++i)
                still.push_back(cur.key.running[i]);

            //! 动作完成时的硬约束；路径时间现在为 t_next。
            if (invariant_holds_func(*next, t_next, cur.cost)) {
                detail::SearchNode child;
                child.key.state = next;
                child.key.t = t_next;
                child.key.running = std::move(still);
                child.key.cached_hash = detail::ComputeNodeKeyHash(child.key);
                //! 步骤在动作启动时记录；动作完成不会新增步骤，
                //! 因此复用父节点的路径。
                child.path = cur.path;
                child.g = cur.g + (p.objective == Objective::kMakespan ? (t_next - cur.key.t) : 0.0);
                child.cost = cur.cost;
                child.h = heuristic_func(*child.key.state);
                child.f = child.g + child.h;
                child.seq = seq++;
                open.push(std::move(child));
                next_guard.release(); //! 子节点已进入 open 队列；本轮循环结束时不能再由 guard 释放。
            } else {
                ++pruned;
            }
        }
    }

    return Schedule{};
}

}  // namespace astar
}  // namespace planner
}  // namespace tbox

#endif //TBOX_PLANNER_ASTAR_PLANNER_HPP_20261104
