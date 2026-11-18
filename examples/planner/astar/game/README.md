<!--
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
-->

# planner/astar/游戏经营示例

基于 `tbox::planner::astar` 的经营类游戏示例：在最短天数内升级基地、建造兵营并招募士兵。

## 游戏规则

状态包括金属、木材、石材、金币、基地等级、可用农民、士兵和兵营。

可用行动：

- 采矿：占用 1 个农民，耗时 1 天，金属 +5；
- 伐木：占用 1 个农民，耗时 1 天，木材 +10；
- 采石：占用 1 个农民，耗时 1 天，石材 +10；
- 卖木材：消耗 7 个木材，获得 1 个金币；
- 买金属：消耗 1 个金币，获得 5 个金属；
- 升级基地：占用 2 个农民，消耗 10 木材/金属/石材，耗时 2 天，基地等级 +1；
- 建兵营：基地等级 > 1，占用 2 个农民，消耗 5 木材/2 金属/3 石材，耗时 3 天；
- 招兵：消耗 1 个金币，耗时 1 天，士兵 +1，每个兵营最多支持 5 名士兵。

说明：原始需求中的“采扩”按“采矿”处理；“采石”的产出按“石材 +10”处理，否则无法满足基地升级所需的石材。

## 目标

- 基地等级 >= 2
- 农民个数 == 2
- 士兵个数 > 6
- 兵营个数 > 1

## 构建与运行

```bash
rm -rf .build/examples/planner/astar/game
make ENABLE_ASAN=1 examples
.install/bin/examples/planner/astar/game
```

示例使用 `Objective::kMakespan` 求最短完成天数，并输出完整行动日程、最终状态与目标检查结果。当前模型下的最优完成天数为 16 天。
