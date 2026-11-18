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

#ifndef TBOX_PLANNER_ASTAR_STATUS_HPP_20261104
#define TBOX_PLANNER_ASTAR_STATUS_HPP_20261104

#include <cstddef>
#include <functional>
#include <string>

namespace tbox {
namespace planner {
namespace astar {

//! 用户自定义世界状态的基类。派生类的成员应为普通 POD 字段
//! （int/double/bool/enum class），不要使用 std 容器或字符串，
//! 这样 clone 和比较只需复制几个寄存器宽度的数据，而不是查表。
//!
//! 规划器只需要状态提供三项能力：
//!   clone()  —— 生成可独立删除的深拷贝，用于最终结果，
//!               也用于 Problem::state_factory 为空时的兜底。
//!   hash()   —— 关闭/访问集合的快速路径键。
//!   equals() —— 仅在哈希冲突时用于消除冲突。
//!
//! 如果设置了 Problem::state_factory，搜索状态会通过工厂分配，
//! 而不是 clone()；clone() 仍用于 Schedule::final_state 和
//! Step::after，使这些结果的生命周期长于搜索过程。
class Status {
  public:
    virtual ~Status() = default;
    virtual Status* clone() const = 0;
    virtual std::size_t hash() const = 0;
    virtual bool equals(const Status& other) const = 0;
};

//! 用于简洁实现 hash() 的辅助函数。按固定顺序组合字段：
//!
//!     std::size_t h = hashValue(body);
//!     h = hashCombine(h, hashValue(task));
//!     h = hashCombine(h, hashValue(static_cast<int>(leg)));
//!     return h;
inline std::size_t hashCombine(std::size_t seed, std::size_t v) {
    return seed ^ (v + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2));
}

template <class T>
std::size_t hashValue(const T& v) {
    return std::hash<T>{}(v);
}

//! 可选分配器，用于只在一次 plan() 调用期间存活的状态。
//! 规划器为每个搜索状态调用 clone()，并在该状态不再被 open/closed
//! 搜索结构引用时恰好调用一次 destroy()。
//! 工厂以借用方式传入，生命周期必须覆盖 plan()。
//!
//! 搜索状态不得通过 Schedule 逃逸：final_state 和 Step::after
//! 由 Status::clone() 生成，因此在工厂（或其 arena）销毁后仍然有效。
class StatusFactory {
  public:
    virtual ~StatusFactory() = default;

    virtual Status* clone(const Status& src) = 0;
    virtual void destroy(Status* state) = 0;
};

}  // namespace astar
}  // namespace planner
}  // namespace tbox

#endif //TBOX_PLANNER_ASTAR_STATUS_HPP_20261104
