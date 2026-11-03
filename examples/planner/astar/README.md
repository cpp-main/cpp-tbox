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

移植自 `behavior-planner/examples/sweeper_flash.cpp`，演示持续动作、并发资源、
`Problem::invariant`、启发式搜索与进度回调。

```bash
rm -rf .build/examples/planner
make ENABLE_ASAN=1 examples
.build/examples/planner/astar/sweeper/sweeper
```

## map_path

网格地图路径规划示例，对比：

- `Objective::kMakespan`：优先步数最少，会直接穿过高代价地形；
- `Objective::kTotalCost`：优先地形总代价最低，会绕开高代价地形。

```bash
.build/examples/planner/astar/map_path/map_path
```

预期输出中，`kMakespan` 的路径为 14 步、总代价 118；
`kTotalCost` 的路径为 16 步、总代价 16。
