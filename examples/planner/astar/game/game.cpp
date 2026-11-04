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
#include <iostream>
#include <string>

/// 经营类游戏示例：最短天数内完成基地升级、兵营建设与部队扩张。
///
/// 注：题目中的“采扩”按“采矿”处理，“采石”的产出按“石材 +10”处理，
/// 否则目标状态中的石材需求无法满足。

using namespace tbox::planner::astar;

namespace {

const int kTargetBaseLevel = 2;
const int kTargetSoldiers = 7;    //!< 目标要求士兵 > 6
const int kTargetBarracks = 2;    //!< 目标要求兵营 > 1
const int kMaxSoldiersPerBarracks = 5;

struct GameStatus : Status {
    int metal = 0;          //!< 金属
    int wood = 0;           //!< 木材
    int stone = 0;          //!< 石材
    int base_level = 1;     //!< 基地等级
    int farmers = 2;        //!< 当前可用农民数
    int soldiers = 0;       //!< 士兵数
    int barracks = 0;       //!< 兵营数
    int gold = 1;           //!< 金币

    Status* clone() const override { return new GameStatus(*this); }

    std::size_t hash() const override {
        std::size_t h = hashValue(metal);
        h = hashCombine(h, hashValue(wood));
        h = hashCombine(h, hashValue(stone));
        h = hashCombine(h, hashValue(base_level));
        h = hashCombine(h, hashValue(farmers));
        h = hashCombine(h, hashValue(soldiers));
        h = hashCombine(h, hashValue(barracks));
        return hashCombine(h, hashValue(gold));
    }

    bool equals(const Status& other) const override {
        const auto& r = static_cast<const GameStatus&>(other);
        return metal == r.metal &&
               wood == r.wood &&
               stone == r.stone &&
               base_level == r.base_level &&
               farmers == r.farmers &&
               soldiers == r.soldiers &&
               barracks == r.barracks &&
               gold == r.gold;
    }
};

int SoldierCapacity(const GameStatus& s) {
    return s.barracks * kMaxSoldiersPerBarracks;
}

int Power(const GameStatus& s) {
    //! 示例用的武力值公式；目标条件仍然以士兵数与兵营数为准。
    return s.soldiers * 10 + s.barracks * 5 + s.base_level * 20;
}

bool MeetsGoal(const GameStatus& s) {
    return s.base_level >= kTargetBaseLevel &&
           s.farmers == 2 &&
           s.soldiers > 6 &&
           s.barracks > 1;
}

//! 通用采集动作：占用 1 个农民，耗时 1 天，结束时获得资源。
struct GatherAction : Action {
    const char* action_name;
    int metal_gain;
    int wood_gain;
    int stone_gain;

    GatherAction(const char* name, int metal, int wood, int stone)
      : action_name(name)
      , metal_gain(metal)
      , wood_gain(wood)
      , stone_gain(stone)
    { }

    const char* name() const override { return action_name; }
    double duration() const override { return 1; }

    bool canStart(const Status& s) const override {
        return static_cast<const GameStatus&>(s).farmers >= 1;
    }

    void applyStart(Status& s) const override {
        --static_cast<GameStatus&>(s).farmers;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        ++r.farmers;
        r.metal += metal_gain;
        r.wood += wood_gain;
        r.stone += stone_gain;
    }

    //! 两个农民可以同时做相同或不同的采集动作。
    bool allowConcurrent() const override { return true; }
};

struct SellWood : Action {
    const char* name() const override { return "卖木材"; }

    bool canStart(const Status& s) const override {
        return static_cast<const GameStatus&>(s).wood >= 7;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        r.wood -= 7;
        r.gold += 1;
    }
};

struct BuyMetal : Action {
    const char* name() const override { return "买金属"; }

    bool canStart(const Status& s) const override {
        return static_cast<const GameStatus&>(s).gold >= 1;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        r.gold -= 1;
        r.metal += 5;
    }
};

struct UpgradeBase : Action {
    const char* name() const override { return "升级基地"; }
    double duration() const override { return 2; }

    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const GameStatus&>(s);
        return r.base_level < kTargetBaseLevel &&
               r.farmers >= 2 &&
               r.wood >= 10 &&
               r.metal >= 10 &&
               r.stone >= 10;
    }

    void applyStart(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        r.farmers -= 2;
        r.wood -= 10;
        r.metal -= 10;
        r.stone -= 10;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        r.farmers += 2;
        ++r.base_level;
    }
};

struct BuildBarracks : Action {
    const char* name() const override { return "建兵营"; }
    double duration() const override { return 3; }

    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const GameStatus&>(s);
        return r.base_level > 1 &&
               r.barracks < kTargetBarracks &&
               r.farmers >= 2 &&
               r.wood >= 5 &&
               r.metal >= 2 &&
               r.stone >= 3;
    }

    void applyStart(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        r.farmers -= 2;
        r.wood -= 5;
        r.metal -= 2;
        r.stone -= 3;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<GameStatus&>(s);
        r.farmers += 2;
        ++r.barracks;
    }
};

struct RecruitSoldier : Action {
    const char* name() const override { return "招兵"; }
    double duration() const override { return 1; }

    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const GameStatus&>(s);
        return r.gold >= 1 &&
               r.barracks > 0 &&
               r.soldiers < SoldierCapacity(r);
    }

    void applyStart(Status& s) const override {
        --static_cast<GameStatus&>(s).gold;
    }

    void applyEnd(Status& s) const override {
        ++static_cast<GameStatus&>(s).soldiers;
    }

    //! 为保持状态模型简单，招兵是全局串行动作：同一时刻只训练 1 名士兵。
    //! 兵营数量决定士兵总上限：每个兵营最多 5 名。
    bool allowConcurrent() const override { return false; }
};

int CeilDiv(int value, int divisor) {
    return (value + divisor - 1) / divisor;
}

//! 可采纳启发式：
//! - 基地升级、建兵营必须占用全部农民，因此这些时间可以累加；
//! - 剩余木材/石材至少需要的采集动作数，按 2 个农民并行估算；
//! - 金属可能通过“买金属”获得，招兵也可以与采集/建造并行，故不计入下界。
double Heuristic(const Status& s) {
    const auto& r = static_cast<const GameStatus&>(s);

    double h = 0;

    if (r.base_level < kTargetBaseLevel)
        h += 2;  //! 升级基地耗时

    const int missing_barracks = std::max(0, kTargetBarracks - r.barracks);
    h += missing_barracks * 3;  //! 每个兵营耗时

    const int building_wood =
        (r.base_level < kTargetBaseLevel ? 10 : 0) + missing_barracks * 5;
    const int building_stone =
        (r.base_level < kTargetBaseLevel ? 10 : 0) + missing_barracks * 3;

    const int need_soldiers = std::max(0, kTargetSoldiers - r.soldiers);
    const int need_gold = std::max(0, need_soldiers - r.gold);
    const int wood_for_gold = need_gold * 7;

    const int missing_wood = std::max(0, building_wood + wood_for_gold - r.wood);
    const int missing_stone = std::max(0, building_stone - r.stone);

    const int gather_actions =
        CeilDiv(missing_wood, 10) + CeilDiv(missing_stone, 10);
    h += CeilDiv(gather_actions, 2);  //! 2 个农民并行采集

    return h;
}

void PrintStatus(const GameStatus& r) {
    std::cout << "  金属=" << r.metal
              << "  木材=" << r.wood
              << "  石材=" << r.stone
              << "  金币=" << r.gold << '\n';
    std::cout << "  基地等级=" << r.base_level
              << "  农民=" << r.farmers
              << "  士兵=" << r.soldiers
              << "  兵营=" << r.barracks << '\n';
    std::cout << "  武力值=" << Power(r) << '\n';
}

}  // namespace

int main() {
    const GatherAction mine("采矿", 5, 0, 0);
    const GatherAction lumber("伐木", 0, 10, 0);
    const GatherAction quarry("采石", 0, 0, 10);
    const SellWood sell_wood;
    const BuyMetal buy_metal;
    const UpgradeBase upgrade_base;
    const BuildBarracks build_barracks;
    const RecruitSoldier recruit_soldier;

    GameStatus initial;
    initial.metal = 0;
    initial.wood = 0;
    initial.stone = 0;
    initial.base_level = 1;
    initial.farmers = 2;
    initial.soldiers = 0;
    initial.barracks = 0;
    initial.gold = 1;

    Problem problem;
    problem.initial = &initial;
    problem.actions = {
        &mine, &lumber, &quarry,
        &sell_wood, &buy_metal,
        &upgrade_base, &build_barracks, &recruit_soldier
    };
    problem.goal = [](const Status& s) {
        return MeetsGoal(static_cast<const GameStatus&>(s));
    };
    problem.heuristic = Heuristic;
    problem.objective = Objective::kMakespan;

    //! 避免采集资源无限增长；上限均高于达成目标所需的最大值。
    problem.invariant = [](const Status& s, double time, double) {
        const auto& r = static_cast<const GameStatus&>(s);
        return time <= 50 &&
               r.metal <= 15 &&
               r.wood <= 50 &&
               r.stone <= 15 &&
               r.gold <= 5;
    };

    Planner::Options options;
    options.max_nodes = 2000000;
    options.reserve_nodes = 200000;
    options.progress_every_sec = 0.5;
    options.on_progress = [](const Progress& p) {
        std::cerr << "[progress] expanded=" << p.expanded
                  << " open=" << p.open
                  << " elapsed=" << p.elapsed_sec << "s" << '\n';
        return true;
    };

    const auto begin = std::chrono::steady_clock::now();
    const Schedule schedule = Planner{}.plan(problem, options);
    const auto end = std::chrono::steady_clock::now();

    std::cout << "plan time: "
              << std::chrono::duration<double, std::milli>(end - begin).count()
              << " ms\n";

    if (!schedule.found) {
        std::cout << (schedule.cancelled ? "搜索被取消。\n" : "没有找到可行计划。\n");
        return 1;
    }

    std::cout << "\n=== 最优经营计划 ===\n";
    std::cout << "完成天数: " << schedule.makespan << " 天"
              << "  步骤数: " << schedule.steps.size() << '\n';

    for (std::size_t i = 0; i < schedule.steps.size(); ++i) {
        const Step& step = schedule.steps[i];
        const double duration = step.end - step.start;
        std::cout << "  Day " << step.start + 1;
        if (duration > 1.0 + 1e-9)
            std::cout << " ~ Day " << step.end;
        std::cout << "  " << step.action->name() << '\n';
    }

    const auto& final_state = static_cast<const GameStatus&>(*schedule.final_state);
    std::cout << "\n=== 最终状态 ===\n";
    PrintStatus(final_state);

    std::cout << "\n目标检查:\n";
    std::cout << "  基地等级 >= " << kTargetBaseLevel << ": "
              << (final_state.base_level >= kTargetBaseLevel ? "满足" : "不满足") << '\n';
    std::cout << "  农民个数 == 2: "
              << (final_state.farmers == 2 ? "满足" : "不满足") << '\n';
    std::cout << "  士兵个数 > 6: "
              << (final_state.soldiers > 6 ? "满足" : "不满足") << '\n';
    std::cout << "  兵营个数 > 1: "
              << (final_state.barracks > 1 ? "满足" : "不满足") << '\n';

    return 0;
}
