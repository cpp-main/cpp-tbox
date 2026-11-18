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

# planner/astar 示例

本目录演示 `modules/planner/astar` 中的 `tbox::planner::astar` 规划器。

## sweeper

模拟一个具有扫地与拖地功能的机器人的工作规划。从机器人在充电桩上充电，到完成
扫地 + 拖地任务后，再去补水、集尘、充电的一系列动作。

```bash
rm -rf .build/examples/planner
make ENABLE_ASAN=1 examples
.install/bin/examples/planner/astar/sweeper
```

## map_path

网格地图路径规划示例，对比：

- `Objective::kMakespan`：优先步数最少，会直接穿过高代价地形；
- `Objective::kTotalCost`：优先地形总代价最低，会绕开高代价地形。

```bash
.install/bin/examples/planner/astar/map_path
```

预期输出中，`kMakespan` 的路径为 14 步、总代价 118；
`kTotalCost` 的路径为 16 步、总代价 16。

## game

经营类游戏示例：通过采矿、伐木、采石、卖木材、买金属积累资源，升级基地、
建造兵营并招募士兵，使用 `Objective::kMakespan` 求最短通关天数。

```bash
.install/bin/examples/planner/astar/game
```

当前模型下的最优完成天数为 16 天，最终状态为基地等级 2、农民 2、士兵 7、兵营 2。

详细规则与状态说明见 [`game/README.md`](game/README.md)。
