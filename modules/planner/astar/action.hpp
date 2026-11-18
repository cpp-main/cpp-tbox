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

#ifndef TBOX_PLANNER_ASTAR_ACTION_HPP_20261104
#define TBOX_PLANNER_ASTAR_ACTION_HPP_20261104

#include "status.hpp"

namespace tbox {
namespace planner {
namespace astar {

//! 动作（操作符）基类。规划器持有 `const Action*` 列表；
//! 用户需要保证动作对象在 plan() 执行期间存活。
//!
//! 所有虚函数都按引用接收状态并直接读写字段。
//! 这用普通代码替代 `planner_easy` 的声明式 Condition/Effect 模型，
//! 也是性能提升的来源。
class Action {
  public:
    virtual ~Action() = default;

    virtual const char* name() const = 0;

    //! 动作持续时间。0（默认）表示瞬时动作：applyStart 和
    //! applyEnd 在同一时刻触发，动作可以被批量执行。
    virtual double duration() const { return 0; }

    //! 前置条件：动作能否在状态 s 中开始？
    virtual bool canStart(const Status& s) const = 0;

    //! 开始效果（通常是借出/消耗资源）。
    virtual void applyStart(Status& /*s*/) const {}

    //! 结束效果（通常是归还资源/产生结果）。
    virtual void applyEnd(Status& /*s*/) const {}

    //! 单次动作成本。在 TotalCost 目标下它就是优化目标；
    //! 在所有目标下都会累计，以便 Problem::invariant 能限制路径总成本。
    //! 必须非负。
    virtual double cost() const { return 0; }

    //! 并发：返回 true 表示允许同一动作有多个同时运行的副本
    //! （由 canStart 限制，例如每个空闲工人/机械臂一个副本）。
    //! 默认 false 表示同一时刻最多一个副本，这也能阻止
    //! applyStart 不消耗任何资源的动作被无限重启。
    virtual bool allowConcurrent() const { return false; }
};

}  // namespace astar
}  // namespace planner
}  // namespace tbox

#endif //TBOX_PLANNER_ASTAR_ACTION_HPP_20261104
