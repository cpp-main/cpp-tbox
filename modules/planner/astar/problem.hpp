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

#ifndef TBOX_PLANNER_ASTAR_PROBLEM_HPP_20261104
#define TBOX_PLANNER_ASTAR_PROBLEM_HPP_20261104

#include "action.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace tbox {
namespace planner {
namespace astar {

//! 规划策略
enum class Objective {
    kMakespan,  //!< 尽快完成
    kTotalCost  //!< 最小代价
};

//! 一个已调度动作的出现，包含开始/结束时间。`action` 指针
//! 指向被规划的 Problem::actions 列表。
struct Step {
    const Action* action = nullptr;
    double start = 0;
    double end = 0;
    //! 该动作完成后的状态（plan() 返回时回放计划填充；供打印/调试）。
    //! 串行计划下精确；并发计划下回放可能不精确，但不影响其余字段。
    std::shared_ptr<const Status> after;
};

//! 规划结果：并发调度（带时间的步骤），而不只是动作序列。
//! final_state 由调用方拥有（!found 时为空）。
struct Schedule {
    bool found = false;
    //! 搜索被进度回调停止时为 true（Options::on_progress 返回 false）。
    //! 这样的 Schedule 一定为空（!found）。
    bool cancelled = false;
    double makespan = 0;             //!< 调度总耗时
    double cost = 0;                 //!< 调度中各动作 Action::cost() 之和
    std::vector<Step> steps;         //!< 按开始时间排序
    std::unique_ptr<Status> final_state;
};

//! 完整的规划问题。initial 和 actions 指针是借用的：
//! initial 会在内部克隆，动作对象必须比 plan() 活得更久。
//! goal 必需；invariant 和 heuristic 可选。
//!
//! invariant 接收状态、路径已流逝时间以及目前已启动动作的
//! Action::cost() 总和。返回 false 会使该分支不可用，
//! 因此 `time <= deadline` / `cost <= budget` 可以剪掉无法满足上限的分支。
//! 可以在同一个可调用对象中用 `&&` 组合多个约束。
struct Problem {
    const Status* initial = nullptr;
    std::vector<const Action*> actions;
    //! 可选的 per-plan 状态分配器。为空时，搜索状态通过
    //! Status::clone() 创建，并用 delete 释放。
    StatusFactory* state_factory = nullptr;
    std::function<bool(const Status&)> goal;
    //! 可选；接收（状态，已流逝时间，累计成本）
    std::function<bool(const Status&, double, double)> invariant;
    //! 可选；必须可采纳
    std::function<double(const Status&)> heuristic;
    Objective objective = Objective::kMakespan;
};

}  // namespace astar
}  // namespace planner
}  // namespace tbox

#endif //TBOX_PLANNER_ASTAR_PROBLEM_HPP_20261104
