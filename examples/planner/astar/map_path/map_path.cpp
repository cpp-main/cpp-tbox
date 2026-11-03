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

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

/// 地图路径规划示例：演示 Objective::kTotalCost 与 Objective::kMakespan 的区别。
///
/// 地图中：
///   '.' 表示普通道路，通行代价为 1
///   '1' ~ '9' 表示不同地形的通行代价
///   '#' 表示障碍物
///   'S' / 'G' 表示起点与终点
///
/// 每一步的 duration 都是 1，所以：
///   kMakespan   会优先选择步数最少的路（直线穿过高代价地形）
///   kTotalCost  会优先选择地形总代价最低的路（绕开高代价地形）
///
/// 输出中的 '*' 表示规划出的路径。

using namespace tbox::planner::astar;

namespace {

struct Map {
    std::vector<std::string> rows;
    int start_x = 0;
    int start_y = 0;
    int goal_x = 0;
    int goal_y = 0;

    int width() const { return static_cast<int>(rows.front().size()); }
    int height() const { return static_cast<int>(rows.size()); }

    bool inside(int x, int y) const {
        return x >= 0 && x < width() && y >= 0 && y < height();
    }

    bool passable(int x, int y) const {
        return inside(x, y) && rows[y][x] != '#';
    }

    int cost(int x, int y) const {
        if (!inside(x, y))
            return -1;
        const char c = rows[y][x];
        if (c == '#')
            return -1;
        if (c == 'S' || c == 'G' || c == '.')
            return 1;
        return c - '0';
    }
};

Map MakeMap() {
    Map map;
    map.rows = {
        "...............",
        "..###...###....",
        "...............",
        "...............",
        "S9999999999999G",
        "...............",
        "...............",
        "..###...###....",
        "...............",
    };

    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            if (map.rows[y][x] == 'S') {
                map.start_x = x;
                map.start_y = y;
            } else if (map.rows[y][x] == 'G') {
                map.goal_x = x;
                map.goal_y = y;
            }
        }
    }
    return map;
}

const Map& GetMap() {
    static const Map map = MakeMap();
    return map;
}

struct MapStatus : Status {
    int x = 0;
    int y = 0;

    Status* clone() const override { return new MapStatus(*this); }

    std::size_t hash() const override {
        std::size_t h = hashValue(x);
        return hashCombine(h, hashValue(y));
    }

    bool equals(const Status& other) const override {
        const auto& r = static_cast<const MapStatus&>(other);
        return x == r.x && y == r.y;
    }
};

//! Action::cost() 没有状态参数，所以每种地形代价与方向组合成一个动作。
//! canStart() 负责检查目标格子的地形是否与该动作的代价一致。
struct MoveAction : Action {
    const Map& map;
    int dx;
    int dy;
    int move_cost;
    std::string label;

    MoveAction(const Map& m, int x_step, int y_step, int terrain_cost,
               const std::string& direction)
      : map(m)
      , dx(x_step)
      , dy(y_step)
      , move_cost(terrain_cost)
      , label(direction + "_" + std::to_string(terrain_cost))
    { }

    const char* name() const override { return label.c_str(); }
    double duration() const override { return 1; }
    double cost() const override { return move_cost; }

    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const MapStatus&>(s);
        const int nx = r.x + dx;
        const int ny = r.y + dy;
        return map.passable(nx, ny) && map.cost(nx, ny) == move_cost;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<MapStatus&>(s);
        r.x += dx;
        r.y += dy;
    }
};

//! 可采纳启发式：每一步至少耗时 1 秒、至少花费 1 代价，
//! 因此曼哈顿距离同时是 makespan 与 total-cost 的下界。
double ManhattanHeuristic(const Status& s) {
    const auto& r = static_cast<const MapStatus&>(s);
    const Map& map = GetMap();
    return std::abs(r.x - map.goal_x) + std::abs(r.y - map.goal_y);
}

std::vector<std::string> BuildRouteMap(const Map& map, const Schedule& schedule) {
    std::vector<std::string> grid = map.rows;
    for (std::size_t i = 0; i < schedule.steps.size(); ++i) {
        const Step& step = schedule.steps[i];
        if (!step.after)
            continue;
        const auto& r = static_cast<const MapStatus&>(*step.after);
        grid[r.y][r.x] = '*';
    }
    grid[map.start_y][map.start_x] = 'S';
    grid[map.goal_y][map.goal_x] = 'G';
    return grid;
}

void RunAndPrint(const Map& map, const std::vector<const Action*>& actions,
                 Objective objective, const char* title) {
    MapStatus initial;
    initial.x = map.start_x;
    initial.y = map.start_y;

    Problem problem;
    problem.initial = &initial;
    problem.actions = actions;
    problem.goal = [](const Status& s) {
        const auto& r = static_cast<const MapStatus&>(s);
        const Map& m = GetMap();
        return r.x == m.goal_x && r.y == m.goal_y;
    };
    problem.heuristic = ManhattanHeuristic;
    problem.objective = objective;

    Planner::Options options;
    options.reserve_nodes = 256;

    const Schedule schedule = Planner{}.plan(problem, options);

    std::cout << "=== " << title << " ===\n";
    if (!schedule.found) {
        std::cout << "No path found.\n\n";
        return;
    }

    std::cout << "cost=" << schedule.cost
              << "  makespan=" << schedule.makespan
              << "  steps=" << schedule.steps.size() << '\n';

    const std::vector<std::string> route = BuildRouteMap(map, schedule);
    for (std::size_t y = 0; y < route.size(); ++y)
        std::cout << route[y] << '\n';
    std::cout << '\n';
}

}  // namespace

int main() {
    const Map& map = GetMap();

    const int directions[4][2] = {
        { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 }
    };
    const char* direction_names[4] = { "up", "down", "left", "right" };

    std::vector<std::unique_ptr<MoveAction>> owned_actions;
    std::vector<const Action*> actions;
    owned_actions.reserve(9 * 4);
    actions.reserve(9 * 4);

    for (int terrain_cost = 1; terrain_cost <= 9; ++terrain_cost) {
        for (int i = 0; i < 4; ++i) {
            owned_actions.emplace_back(new MoveAction(
                map, directions[i][0], directions[i][1], terrain_cost,
                direction_names[i]));
            actions.push_back(owned_actions.back().get());
        }
    }

    RunAndPrint(map, actions, Objective::kMakespan,
                "Objective::kMakespan (fewest steps)");
    RunAndPrint(map, actions, Objective::kTotalCost,
                "Objective::kTotalCost (lowest terrain cost)");

    return 0;
}
