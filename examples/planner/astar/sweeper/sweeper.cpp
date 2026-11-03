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

#include <tbox/planner/astar/planner.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>
#include <sstream>
#include <utility>
#include <vector>

/// 模拟家用扫拖机器人

using namespace tbox::planner::astar;

enum class Position {
  kNone,      //! 不确定位置
  kAnyWhere,  //! 移动中
  kCleanArea, //! 在清扫区域
  kChargeBase,//! 在充电桩前
  kWaterBase, //! 在水基站前
  kMax
};

//! 清扫/拖地的总面积（也是 remain_sweep_area/remain_mop_area 的初始"剩余"值）
const int total_area = 80;

//! 电量/资源模型常量：Action 与启发式共用同一份定义，改这里即可保持同步。
const int battery_cap         = 100;   //!< 电量上限
const int battery_floor       = 10;    //!< 电量钳位下限（干活/充电不会跌破）
const int work_start_battery  = 30;    //!< 扫/拖/导航去清扫区 要求的最低电量
const int sweep_battery_cost  = 30;    //!< 扫一次耗电
const int mop_battery_cost    = 20;    //!< 拖一次耗电
const int charge_gain         = 10;    //!< 充一次增加的电量
const int charge_duration     = 60;    //!< 充一次耗时(s)
const int sweep_duration      = 60;    //!< 扫一次耗时(s)
const int mop_duration        = 60;    //!< 拖一次耗时(s)
const int fill_water_duration = 30;    //!< 加水耗时(s)
const int collect_duration    = 30;    //!< 集尘耗时(s)
const int wet_mop_duration    = 30;    //!< 润湿拖布耗时(s)
const int dry_mop_duration    = 300;   //!< 烘干拖布耗时(s)
const int nav_duration        = 30;    //!< 导航耗时(s)
const int area_per_action     = 10;    //!< 每扫/拖一次处理的面积
const int mop_water_cost      = 2;     //!< 拖一次耗水
const int water_level_max     = 10;    //!< 水箱上限（加满后的水位）
const int dust_per_sweep      = 3;     //!< 扫一次产尘
const int dust_box_cap        = 10;    //!< 尘盒上限
const int dust_start_max      = dust_box_cap - dust_per_sweep; //!< 尘盒 <= 此值才可继续扫

//! 派生常量：充满电后最多能干几次（供启发式估算批次/导航下界）。
const int max_sweeps_per_session = (battery_cap - work_start_battery) / sweep_battery_cost + 1; // 3
const int max_mops_per_session   = (battery_cap - work_start_battery) / mop_battery_cost + 1;   // 4
const int mops_per_fill         = water_level_max / mop_water_cost;                            // 5

//! 机器人的状态
struct RobotStatus : Status {
  bool is_idle = true;              //!< 机器人是否空闲
  int battery = 0;                  //!< 电量：0 ~ 100
  int water_level = 0;              //!< 水箱：0 ~ 10
  int dust_box = 0;                 //!< 尘盒：0 ~ 10
  Position position = Position::kNone;  //! 当前在哪里
  bool is_contact_base = true;      //!< 是否接触到桩
  bool is_charging = true;          //!< 是否正在充电
  bool is_fill_water = false;       //!< 是否存在加水
  bool is_mop_wet = false;          //!< 拖布是不是干的
  int remain_sweep_area = total_area;  //!< 剩余清扫面积
  int remain_mop_area = total_area;    //!< 剩余拖地面积

  Status* clone() const override { return new RobotStatus(*this); }

  std::size_t hash() const override {
    std::size_t h = hashValue(battery);
    h = hashCombine(h, hashValue(water_level));
    h = hashCombine(h, hashValue(dust_box));
    h = hashCombine(h, hashValue(is_idle));
    h = hashCombine(h, hashValue(position));
    h = hashCombine(h, hashValue(is_contact_base));
    h = hashCombine(h, hashValue(is_charging));
    h = hashCombine(h, hashValue(is_fill_water));
    h = hashCombine(h, hashValue(is_mop_wet));
    h = hashCombine(h, hashValue(remain_sweep_area));
    h = hashCombine(h, hashValue(remain_mop_area));
    return h;
  }

  bool equals(const Status& o) const override {
    const auto& r = static_cast<const RobotStatus&>(o);
    return \
      is_idle == r.is_idle &&
      battery == r.battery &&
      water_level == r.water_level &&
      dust_box == r.dust_box &&
      position == r.position &&
      is_contact_base == r.is_contact_base &&
      is_charging == r.is_charging &&
      is_fill_water == r.is_fill_water &&
      is_mop_wet == r.is_mop_wet &&
      remain_sweep_area == r.remain_sweep_area &&
      remain_mop_area == r.remain_mop_area &&
      true;
  }
};

//! 示例用的 per-plan arena。RobotStatus 只有 POD 字段，因此这里不需要逐个
//! 调用派生类析构；arena 析构时直接释放底层 block。
class RobotArena {
  struct Block {
    char* data;
    std::size_t size;
  };

  public:
    RobotArena() : cur_(nullptr), end_(nullptr) {}

    ~RobotArena() {
      for (std::size_t i = 0; i < blocks_.size(); ++i)
        delete[] blocks_[i].data;
    }

    template <class T, class... Args>
    T* make(Args&&... args) {
      void* mem = allocate(sizeof(T), alignof(T));
      return new (mem) T(std::forward<Args>(args)...);
    }

  private:
    void* allocate(std::size_t size, std::size_t align) {
      std::uintptr_t p = reinterpret_cast<std::uintptr_t>(cur_);
      std::uintptr_t aligned = (p + align - 1) & ~(std::uintptr_t(align) - 1);
      if (!cur_ || aligned + size > reinterpret_cast<std::uintptr_t>(end_)) {
        const std::size_t block_size =
          size + align + 1024 * 1024;
        char* data = new char[block_size];
        blocks_.push_back(Block{data, block_size});
        cur_ = data;
        end_ = data + block_size;
        p = reinterpret_cast<std::uintptr_t>(cur_);
        aligned = (p + align - 1) & ~(std::uintptr_t(align) - 1);
      }
      cur_ = reinterpret_cast<char*>(aligned + size);
      return reinterpret_cast<void*>(aligned);
    }

    std::vector<Block> blocks_;
    char* cur_;
    char* end_;
};

class RobotStatusFactory : public StatusFactory {
  public:
    Status* clone(const Status& src) override {
      return arena_.make<RobotStatus>(
          static_cast<const RobotStatus&>(src));
    }

    //! 所有搜索状态都属于 arena，并在该工厂销毁时一起释放。
    void destroy(Status*) override {}

  private:
    RobotArena arena_;
};

std::string ToString(const Status &s) {
  const auto& r = static_cast<const RobotStatus&>(s);
  std::ostringstream oss;
  oss \
    << "battery:" << r.battery
    << ", water_level:" << r.water_level
    << ", dust_box:" << r.dust_box
    << ", mop_wet:" << r.is_mop_wet
    << ", sweep_area:" << r.remain_sweep_area
    << ", mop_area:" << r.remain_mop_area;
  return oss.str();
}

//! 出桩
struct ExitBase : Action {
  const char* name() const override { return "exit_base"; }
  double duration() const override { return 5; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle && r.is_contact_base;  //! 在桩上
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
    r.is_contact_base = false;
    r.is_charging = false;
    r.is_fill_water = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
  }
};

//! 进桩
struct EnterBase : Action {
  const char* name() const override { return "enter_base"; }
  double duration() const override { return 15; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle && !r.is_contact_base &&
      //! 只有在充电桩或水基站前，才能进桩
      (r.position == Position::kChargeBase || r.position == Position::kWaterBase);
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.is_contact_base = true;
    if (r.position == Position::kChargeBase)
      r.is_charging = true;
    else if (r.position == Position::kWaterBase)
      r.is_fill_water = true;
    r.position = Position::kNone;
  }
};

//! 充电
struct Charging : Action {
  const char* name() const override { return "charging"; }
  double duration() const override { return charge_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle && r.is_charging && r.battery < battery_cap &&
      //! 如果扫拖任务都完成了，在拖布还是湿的，或者尘盒没有清空时，不允许充电
      !((r.remain_sweep_area == 0 && r.remain_mop_area == 0) && (r.is_mop_wet || r.dust_box > 0));
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.battery += charge_gain;
    if (r.battery >= battery_cap)
      r.battery = battery_cap;
  }
};

//! 加水
struct FillWater : Action {
  const char* name() const override { return "fill_water"; }
  double duration() const override { return fill_water_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle && r.is_fill_water;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.water_level = water_level_max;
  }
};

//! 集尘
struct CollectDust : Action {
  const char* name() const override { return "collect_dust"; }
  double duration() const override { return collect_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle && r.is_charging;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.dust_box = 0;
  }
};

//! 润湿拖布
struct WetMopPad : Action {
  const char* name() const override { return "wet_mop_pad"; }
  double duration() const override { return wet_mop_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      !r.is_contact_base &&
      r.water_level >= 2;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.is_mop_wet = true;
  }
};

//! 烘干拖布
struct DryMopPad : Action {
  const char* name() const override { return "dry_mop_pad"; }
  double duration() const override { return dry_mop_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle && r.is_charging && r.is_mop_wet;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.is_mop_wet = false;
  }
};

//! 重定位
struct Relocate : Action {
  const char* name() const override { return "relocate"; }
  double duration() const override { return 5; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      r.position == Position::kNone &&
      !r.is_contact_base;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.position = Position::kAnyWhere;
  }
};

//! 导航到清扫点
struct NavToCleanArea : Action {
  const char* name() const override { return "nav_to_clean_area"; }
  double duration() const override { return nav_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      !r.is_contact_base &&
      r.position != Position::kCleanArea &&
      r.position != Position::kNone &&
      r.battery >= work_start_battery;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.position = Position::kCleanArea;
  }
};

//! 导航到充电桩
struct NavToCharge : Action {
  const char* name() const override { return "nav_to_charge_base"; }
  double duration() const override { return nav_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      !r.is_contact_base &&
      r.position != Position::kChargeBase &&
      r.position != Position::kNone;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.position = Position::kChargeBase;
  }
};

//! 导航到水基站
struct NavToWater: Action {
  const char* name() const override { return "nav_to_water_base"; }
  double duration() const override { return nav_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      !r.is_contact_base &&
      r.battery >= 20 &&
      r.position != Position::kWaterBase &&
      r.position != Position::kNone;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.position = Position::kWaterBase;
  }
};

//! 扫地
struct Sweeping : Action {
  const char* name() const override { return "sweeping"; }
  double duration() const override { return sweep_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      !r.is_contact_base &&
      !r.is_mop_wet &&
      r.position == Position::kCleanArea &&
      r.remain_sweep_area > 0 &&       // 还有剩余清扫面积
      r.dust_box <= dust_start_max &&
      r.battery >= work_start_battery;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.remain_sweep_area -= area_per_action;
    if (r.remain_sweep_area < 0)
      r.remain_sweep_area = 0;
    r.dust_box += dust_per_sweep;
    r.battery -= sweep_battery_cost;
    if (r.battery < battery_floor)
      r.battery = battery_floor;
  }
};

//! 拖地
struct Mopping : Action {
  const char* name() const override { return "mopping"; }
  double duration() const override { return mop_duration; }
  bool canStart(const Status& s) const override {
    auto& r = static_cast<const RobotStatus&>(s);
    return r.is_idle &&
      !r.is_contact_base &&
      r.is_mop_wet &&
      r.position == Position::kCleanArea &&
      r.remain_mop_area > 0 &&        // 还有剩余拖地面积
      r.water_level >= 1 &&   // 保留缺水前置
      r.battery >= work_start_battery;
  }
  void applyStart(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = false;
  }
  void applyEnd(Status& s) const override {
    auto& r = static_cast<RobotStatus&>(s);
    r.is_idle = true;
    r.remain_mop_area -= area_per_action;
    if (r.remain_mop_area < 0)
      r.remain_mop_area = 0;
    r.water_level -= mop_water_cost;
    if (r.water_level < 0)
      r.water_level = 0;
    r.battery -= mop_battery_cost;
    if (r.battery < battery_floor)
      r.battery = battery_floor;
  }
};

//! 目标电量下限（与 goal 里的 battery >= goal_battery 保持一致）。
//! 电量只会以 10 的倍数变化（充电 +10、扫 -30、拖 -20，且都钳到 >=10），
//! 所以"严格 >80"等价于 >=90；若真要 >80，请把这里和 goal 一起改成 90。
const int goal_battery = 80;

//! 可采纳的 makespan 启发式：对"剩余必须花费的时间"给下界。
//! 每项都是可证明的下界（见下方注释），故 h <= 真实剩余时间，A* 仍最优。
//! 有意忽略：进出桩 15/5s、重定位 5s、忽略只会让 h 更小，仍可采纳。
double sweeper_heuristic(const Status& s) {
  const auto& r = static_cast<const RobotStatus&>(s);

  // 剩余清扫/拖地次数（每次清 area_per_action，向上取整）
  const int rem_sweep = (std::max(0, r.remain_sweep_area) + area_per_action - 1) / area_per_action;
  const int rem_mop   = (std::max(0, r.remain_mop_area) + area_per_action - 1) / area_per_action;

  // 加水：目标水位==water_level_max。当前水可支撑 ceil(water/mop_water_cost) 次拖地（拖一次 -mop_water_cost），
  // 之后每加满一次最多再拖 mops_per_fill 次，最后必须补满到 water_level_max。
  const int mops_from_water = (r.water_level + mop_water_cost - 1) / mop_water_cost; // ceil(water/2)
  const int min_fills =
      (std::max(0, rem_mop - mops_from_water) + mops_per_fill - 1) / mops_per_fill  // 支持剩余拖地需要的加满次数
      + (rem_mop > 0 || r.water_level != water_level_max ? 1 : 0);                 // 最后补满到 water_level_max

  // 充电：扫 -sweep_battery_cost / 拖 -mop_battery_cost，钳到 >=battery_floor；且扫/拖要求
  // battery>=work_start_battery 才能启动，因此每个动作至少实耗 min(cost, work_start_battery-battery_floor)。
  // 总实耗下界 = max( min(名义耗电, 当前电量-battery_floor), 每动作至少实耗*剩余动作数 )。
  // 充电一次 +charge_gain、耗时 charge_duration s；最少充电次数 = ceil(max(0, 目标-当前+总实耗下界) / charge_gain)。
  const int work_cost = sweep_battery_cost * rem_sweep + mop_battery_cost * rem_mop; // 干活名义耗电
  const int min_per_sweep = std::min(sweep_battery_cost, work_start_battery - battery_floor);
  const int min_per_mop   = std::min(mop_battery_cost, work_start_battery - battery_floor);
  const int min_consumption = std::max(
      std::min(work_cost, std::max(0, r.battery - battery_floor)),   // 单段连续干活至少实耗
      min_per_sweep * rem_sweep + min_per_mop * rem_mop);            // 每动作至少实耗
  const int min_charges =
      (std::max(0, goal_battery - r.battery + min_consumption) + charge_gain - 1) / charge_gain;

  // 集尘：目标尘盒==0，扫一次 +dust_per_sweep、尘盒上限 dust_box_cap，
  // 故至少 ceil((已有+将产)/dust_box_cap) 次。
  const int min_collects =
      (std::max(0, r.dust_box + dust_per_sweep * rem_sweep) + dust_box_cap - 1) / dust_box_cap;

  // 干活批次：电量干到 <work_start_battery 就得回桩充电，一批最多扫 max_sweeps_per_session 次
  // 或拖 max_mops_per_session 次。
  const int sessions =
      (rem_sweep + max_sweeps_per_session - 1) / max_sweeps_per_session
      + (rem_mop + max_mops_per_session - 1) / max_mops_per_session;

  double h = 0;
  h += static_cast<double>(sweep_duration * rem_sweep + mop_duration * rem_mop); // 必须逐次干完
  h += static_cast<double>(charge_duration) * min_charges;                       // 必须补够电
  h += static_cast<double>(fill_water_duration) * min_fills;                      // 必须补够水
  h += static_cast<double>(collect_duration) * min_collects;                     // 必须集够尘
  if (rem_mop > 0 && !r.is_mop_wet)                                             // 要拖且拖布干：先润湿一次
    h += wet_mop_duration;
  if (rem_mop > 0 || r.is_mop_wet)                                              // 目标 !is_mop_wet：必烘干
    h += dry_mop_duration;

  // 导航 nav_duration s/次（下界）：每批至少"到场 + 离场"各一次，加水另需往返，最终回桩。
  h += static_cast<double>(nav_duration) * sessions;  // 每批至少到场清扫区一次
  h += static_cast<double>(nav_duration) * sessions;  // 每批结束至少离场去充电/加水一次
  h += static_cast<double>(nav_duration) * min_fills; // 加水额外往返（单程下界）
  if (!r.is_charging && r.position != Position::kChargeBase)
    h += nav_duration;                                // 最终必须回充电桩落桩(is_charging)

  return h;
}

int main() {
  const ExitBase exit_base;
  const EnterBase enter_base;
  const FillWater fill_water;
  const Charging charging;
  const CollectDust collect_dust;
  const Relocate relocate;
  const NavToCleanArea nav_to_clean;
  const NavToCharge nav_to_charge;
  const NavToWater nav_to_water;
  const Sweeping sweeping;
  const Mopping mopping;
  const WetMopPad wet_mop_pad;
  const DryMopPad dry_mop_pad;

  RobotStatus init;
  init.is_charging = true;      //! 在充电桩上
  init.is_contact_base = true;  //! 充着电
  init.battery = 5;             //! 当前电量为0%
  init.water_level = 2;         //! 当前水量为2
  init.dust_box = 0;            //! 当前尘盒为空

  RobotStatusFactory state_factory;

  Problem p;
  p.initial = &init;
  p.state_factory = &state_factory;
  p.actions = {
    &exit_base, &enter_base, &fill_water, &charging, &collect_dust, &relocate,
    &nav_to_clean, &nav_to_charge, &nav_to_water, &sweeping, &mopping, &wet_mop_pad, &dry_mop_pad
  };
  double deadline = 1e18;
  if (const char* env_deadline = std::getenv("SWEEPER_DEADLINE"))
    deadline = std::atof(env_deadline);
  p.invariant = [deadline](const Status &s, double time, double) {
    auto& r = static_cast<const RobotStatus&>(s);
    return time <= deadline && \
      r.battery >= 5 && //! 电量要保证有5%
      !(r.remain_mop_area < total_area && r.remain_sweep_area > 0) && //! 先扫后拖
      true;
  };
  p.goal = [](const Status& s) {
    const auto& r = static_cast<const RobotStatus&>(s);
    return \
      r.remain_sweep_area == 0 &&   //!< 扫完
      r.remain_mop_area == 0 &&     //!< 拖完
      r.water_level == water_level_max &&  //!< 加满水
      r.dust_box == 0 &&            //!< 清空尘盒
      !r.is_mop_wet &&              //!< 拖布要烘干
      r.battery >= goal_battery &&  //!< 电量在充到80
      r.position == Position::kNone &&  //!< 关闭定位
      r.is_charging &&              //!< 在充电桩上
      true;
  };
  p.heuristic = sweeper_heuristic;

  auto t0 = std::chrono::steady_clock::now();
  // 电量钳位降到 10（仍要求 >=30 才能开工）后，最优计划更深、节点数超过默认 100 万，
  // 故把节点预算调大到 500 万。
  Planner::Options opts;
  opts.max_nodes = 5000000;
  //! 进度回调：每 10000 个扩展节点把搜索进度打到 stderr（不污染 stdout 的计划输出）。
  opts.progress_every_sec = 0.5;
  Progress last_progress;
  opts.on_progress = [&last_progress](const Progress& pr) {
    last_progress = pr;
    std::cerr << "[progress] expanded=" << pr.expanded
              << " open=" << pr.open
              << " closed=" << pr.closed
              << " elapsed=" << pr.elapsed_sec << "s"
              << " g=" << pr.g << " h=" << pr.h << " f=" << pr.f << '\n';
    return true;  // 返回 false 可立即中止搜索（Schedule::cancelled == true）
  };
  Schedule s = Planner{}.plan(p, opts);
  auto t1 = std::chrono::steady_clock::now();
  std::cout << "plan time: "
    << std::chrono::duration<double, std::milli>(t1 - t0).count()
    << " ms\n";
  std::cout << "final progress: expanded=" << last_progress.expanded
            << " open=" << last_progress.open
            << " closed=" << last_progress.closed
            << " pruned=" << last_progress.pruned << '\n';

  if (!s.found) {
    if (s.cancelled)
      std::cout << "搜索被进度回调中止（Schedule::cancelled）。\n";
    std::cout << "No plan found.\n";
    return 1;
  }

  std::cout << "Optimal makespan: " << s.makespan << " s\n";
  for (const auto& step : s.steps) {
    std::cout << "  t=" << step.start << " .. " << step.end << "  "
      << step.action->name();
    if (step.after)
      std::cout << "  ->  " << ToString(*step.after);
    std::cout << '\n';
  }

  return 0;
}

