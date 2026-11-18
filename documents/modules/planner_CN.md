# 规划模块 (planner)

## 是什么？

planner 模块提供一个基于 A* 的前向状态空间规划器，命名空间为 `tbox::planner::astar`，实现位于 `modules/planner/astar/`。它是一个 **header-only** 模块，只需包含头文件即可使用。

它解决的问题不是“如何执行一条已经写好的流程”，而是“在给定当前状态、可选动作、目标条件与约束时，如何搜索出一条可行且更优的动作序列/调度”。

与 flow 模块的区别：

- **flow**：执行业务中已经定义好的状态机或行为树；
- **planner**：根据目标与约束，自动搜索动作组合、执行顺序和并发调度。

## 为什么需要它？

在机器人、任务调度、路径规划和资源受限系统里，动作往往具有持续时间、资源占用、并发限制和成本差异。手工编写所有分支既繁琐又难以保证最优。

planner 支持：

- 持续动作（durative action）与瞬时动作；
- 同一动作的并发副本；
- 资源借用/归还模型；
- 时间上限、成本上限等路径约束；
- `kMakespan`（最短完成时间）与 `kTotalCost`（最小总成本）两种优化目标；
- 可采纳启发式搜索；
- 搜索进度上报与主动取消；
- 可选的 per-plan 状态分配器。

## 头文件

```cpp
#include <tbox/planner/astar/planner.hpp>
```

`planner.hpp` 会自动包含：

```cpp
#include <tbox/planner/astar/status.hpp>
#include <tbox/planner/astar/action.hpp>
#include <tbox/planner/astar/problem.hpp>
```

## 核心类与接口

### Status — 用户自定义世界状态

`Status` 是状态的基类。派生类建议只包含 POD 字段（`int`、`double`、`bool`、`enum class` 等），避免在搜索热路径中使用字符串或容器。

| 方法 | 说明 |
|------|------|
| `Status* clone() const` | 深拷贝，用于搜索结果与搜索状态 |
| `std::size_t hash() const` | 状态哈希，需与 `equals()` 保持一致 |
| `bool equals(const Status&) const` | 哈希冲突时判断状态是否相同 |

### Action — 动作/操作符

`Action` 表示规划器可以尝试执行的一个动作。动作对象由用户持有，其生命期必须覆盖 `plan()` 的整个执行过程。

| 方法 | 说明 |
|------|------|
| `const char* name() const` | 动作名称，用于调试和输出 |
| `double duration() const` | 持续时间；`0` 表示瞬时动作 |
| `bool canStart(const Status&) const` | 当前状态下能否开始 |
| `void applyStart(Status&) const` | 开始效果，常用于借用/消耗资源 |
| `void applyEnd(Status&) const` | 结束效果，常用于归还资源/产生结果 |
| `double cost() const` | 单次动作成本，必须非负 |
| `bool allowConcurrent() const` | 是否允许同一动作同时存在多个副本 |

### Problem — 完整规划问题

| 字段 | 说明 |
|------|------|
| `const Status* initial` | 初始状态，规划器内部会克隆 |
| `std::vector<const Action*> actions` | 可用动作列表，指针由调用方持有 |
| `StatusFactory* state_factory` | 可选，自定义搜索状态分配器 |
| `std::function<bool(const Status&)> goal` | 目标条件，必需 |
| `std::function<bool(const Status&, double time, double cost)> invariant` | 可选路径约束 |
| `std::function<double(const Status&)> heuristic` | 可选启发式，必须可采纳 |
| `Objective objective` | 优化目标，默认 `kMakespan` |

### Objective — 优化目标

| 值 | 含义 |
|----|------|
| `Objective::kMakespan` | 最小化完成所有动作所需的总时间 |
| `Objective::kTotalCost` | 最小化路径中 `Action::cost()` 的累计值 |

注意：无论选择哪种目标，`Action::cost()` 都会累计到 `Schedule::cost` 和 `invariant` 的 `cost` 参数中，因此始终可以用成本做上限剪枝。即使目标是 `kTotalCost`，`Schedule::makespan` 仍会记录实际调度总耗时。

### Planner 与 Options

```cpp
Schedule Planner::plan(const Problem& problem,
                       const Options& options = {}) const;
```

`Planner::Options` 常用字段：

| 字段 | 默认值 | 说明 |
|------|--------|------|
| `max_nodes` | `1000000` | 最大扩展节点数 |
| `time_limit_sec` | `0` | 墙钟时间上限，`0` 表示不限制 |
| `reserve_nodes` | `0` | 预分配 open/closed 容器容量 |
| `annotate_after` | `true` | 是否回放计划并填充 `Step::after` |
| `on_progress` | 空 | 搜索进度回调，返回 `false` 可取消 |
| `progress_every_nodes` | `0` | 按节点数节流进度回调 |
| `progress_every_sec` | `0` | 按时间节流进度回调 |

当两个进度节流参数都为 `0` 且设置了回调时，每个节点都会上报一次。

### Schedule 与 Step — 规划结果

`Schedule`：

| 字段 | 说明 |
|------|------|
| `bool found` | 是否找到可行计划 |
| `bool cancelled` | 是否被进度回调取消 |
| `double makespan` | 计划总耗时 |
| `double cost` | 计划中各动作成本之和 |
| `std::vector<Step> steps` | 按开始时间排序的动作步骤 |
| `std::unique_ptr<Status> final_state` | 最终状态 |

`Step`：

| 字段 | 说明 |
|------|------|
| `const Action* action` | 该步骤对应的动作 |
| `double start` | 开始时间 |
| `double end` | 结束时间 |
| `std::shared_ptr<const Status> after` | 动作完成后的状态，供调试/打印 |

## 时间与搜索模型

规划器采用事件驱动的前向搜索。一个搜索节点包含：

1. 当前状态；
2. 当前时间；
3. 正在运行的动作集合及其结束时间。

动作语义：

- `duration() == 0`：瞬时动作，`applyStart()` 和 `applyEnd()` 在同一时刻完成；
- `duration() > 0`：动作从当前时刻开始，在结束时刻执行 `applyEnd()`；
- `allowConcurrent() == false`：同一动作同一时刻最多一个副本；
- `allowConcurrent() == true`：允许同一动作有多个并发副本，通常由 `canStart()` 和资源字段控制数量。

`Problem::invariant(status, time, cost)` 会在动作边界检查：

- 持续动作 `applyStart()` 之后；
- 瞬时动作 `applyEnd()` 之后；
- 运行中的动作完成之后；
- 目标检查时。

返回 `false` 会剪掉该分支，因此可以实现 `time <= deadline`、`cost <= budget` 等约束。

## 使用示例

### 最小示例：推进两个阶段

```cpp
#include <tbox/planner/astar/planner.hpp>

#include <iostream>

using namespace tbox::planner::astar;

struct World : Status {
    int stage = 0;

    Status* clone() const override { return new World(*this); }

    std::size_t hash() const override {
        return hashValue(stage);
    }

    bool equals(const Status& other) const override {
        return stage == static_cast<const World&>(other).stage;
    }
};

struct Advance : Action {
    int from;

    explicit Advance(int value) : from(value) { }

    const char* name() const override {
        return from == 0 ? "stage_0_to_1" : "stage_1_to_2";
    }

    double duration() const override { return 1; }

    bool canStart(const Status& s) const override {
        return static_cast<const World&>(s).stage == from;
    }

    void applyEnd(Status& s) const override {
        ++static_cast<World&>(s).stage;
    }
};

int main() {
    World initial;
    const Advance first(0);
    const Advance second(1);

    Problem problem;
    problem.initial = &initial;
    problem.actions = { &first, &second };
    problem.goal = [](const Status& s) {
        return static_cast<const World&>(s).stage >= 2;
    };
    problem.heuristic = [](const Status& s) {
        return 2.0 - static_cast<const World&>(s).stage;
    };

    Schedule schedule = Planner{}.plan(problem);
    if (!schedule.found)
        return 1;

    std::cout << "makespan: " << schedule.makespan << '\n';
    for (const Step& step : schedule.steps) {
        std::cout << step.start << " .. " << step.end
                  << "  " << step.action->name() << '\n';
    }
}
```

### 并发与资源借用

```cpp
struct TaskStatus : Status {
    int idle_workers = 2;
    int finished = 0;

    //! clone/hash/equals 省略
};

struct DoTask : Action {
    const char* name() const override { return "do_task"; }
    double duration() const override { return 3; }

    bool canStart(const Status& s) const override {
        return static_cast<const TaskStatus&>(s).idle_workers > 0;
    }

    void applyStart(Status& s) const override {
        --static_cast<TaskStatus&>(s).idle_workers;
    }

    void applyEnd(Status& s) const override {
        auto& r = static_cast<TaskStatus&>(s);
        ++r.idle_workers;
        ++r.finished;
    }

    bool allowConcurrent() const override { return true; }
};
```

`allowConcurrent()` 返回 `true` 后，只要 `canStart()` 仍然成立，就可以同时启动多个 `DoTask`。如果资源只有一个，`canStart()` 会在 `applyStart()` 扣减资源后自然阻止第二个副本。

### `Objective::kTotalCost` 地图路径规划

示例代码位于：

```text
examples/planner/astar/map_path/map_path.cpp
```

核心设置：

```cpp
Problem problem;
problem.objective = Objective::kTotalCost;
```

该示例中每一步 `duration()` 都是 `1`，但不同地形的 `Action::cost()` 不同：

- `kMakespan` 选择 14 步直线路径，总代价为 118；
- `kTotalCost` 选择 16 步绕行路径，总代价为 16。

由于 `Action::cost()` 没有状态参数，如果通行代价取决于目标格子，可以像示例一样为“方向 + 地形代价”组合创建不同动作，或把代价编码进动作本身。

### 持续动作、资源与启发式完整示例

```text
examples/planner/astar/sweeper/sweeper.cpp
```

该示例模拟家用扫拖机器人，演示了：

- 充电、加水、集尘、清扫、拖地等持续动作；
- 电量、水量、尘盒等资源约束；
- `Problem::invariant` 限制电量与执行顺序；
- 自定义可采纳启发式；
- 搜索进度回调与节点预算。

### 经营类游戏：基地建设与扩军

```text
examples/planner/astar/game/game.cpp
```

该示例把 planner 用于经营类游戏：通过采矿、伐木、采石、卖木材、买金属等行动积累资源，升级基地、建造兵营并招募士兵。它演示了：

- 多农民并行采集与资源消耗；
- 建筑动作占用全部农民；
- 金币/木材/金属/石材之间的资源转换；
- 用 `Objective::kMakespan` 求最短通关天数；
- 用 `Problem::invariant` 限制资源上限，避免无意义的状态膨胀。

## 约束、启发式与剪枝

`Problem::invariant` 适合表达硬约束，例如：

```cpp
problem.invariant = [](const Status& s, double time, double cost) {
    return time <= 3600.0 && cost <= 200.0;
};
```

`Problem::heuristic` 必须可采纳（不能高估真实剩余代价），否则 A* 不保证最优：

```cpp
problem.heuristic = [](const Status& s) -> double {
    //! 返回剩余 makespan 或剩余 total cost 的下界
    return 0.0;
};
```

没有启发式时等价于使用 `h = 0`，搜索仍然正确，但扩展节点通常更多。

## 进度、取消与节点预算

```cpp
Planner::Options options;
options.max_nodes = 5000000;
options.progress_every_sec = 0.5;
options.on_progress = [](const Progress& p) {
    std::cerr << "expanded=" << p.expanded
              << " open=" << p.open
              << " f=" << p.f << '\n';
    return true;  //! 返回 false 会取消搜索
};
```

取消后：

```cpp
schedule.found == false;
schedule.cancelled == true;
```

`Progress` 包含 `expanded/open/closed/pruned/g/h/f/elapsed_sec` 等字段，适合做日志、进度条或上层调度器的截止控制。

## 状态内存管理

默认情况下，规划器通过 `Status::clone()` 创建搜索状态，并用 `delete` 释放。若搜索规模较大，可以提供 `StatusFactory`：

```cpp
class MyFactory : public StatusFactory {
  public:
    Status* clone(const Status& src) override {
        return arena_.make<MyStatus>(static_cast<const MyStatus&>(src));
    }

    void destroy(Status* state) override {
        //! arena 统一释放
    }

  private:
    MyArena arena_;
};
```

规划器会保证每个搜索状态恰好 `destroy()` 一次。`Schedule::final_state` 和 `Step::after` 始终通过 `Status::clone()` 生成，因此即使工厂或 arena 在 `plan()` 返回后销毁，结果仍然有效。

## 常见场景

1. **机器人任务规划**：清扫、充电、加水、回桩等动作的顺序与并发；
2. **地图路径规划**：在障碍物、地形代价、时间限制下寻找最优路径；
3. **资源受限调度**：多个工人/机械臂共享有限资源；
4. **游戏 AI 行为规划**：根据世界状态搜索动作组合；
5. **自动化流程规划**：在时间、成本、库存等约束下生成可执行步骤。

## 注意事项

1. **Status 的哈希与相等性必须一致**：`a.equals(b)` 为 `true` 时，`a.hash()` 必须等于 `b.hash()`。
2. **Action 对象必须比 plan() 活得更久**：`Problem::actions` 只保存借用指针。
3. **`Action::cost()` 必须非负**：总成本目标与成本上限剪枝依赖该约定。
4. **启发式必须可采纳**：高估会破坏最优性。
5. **并发计划的 `Step::after` 可能不精确**：并发回放无法完全还原交错执行；`makespan`、`cost`、`final_state` 不受影响。
6. **零成本循环需要约束**：例如持续动作成本为 0 时，应使用时间上限、`max_nodes` 或 `invariant` 剪枝。
7. **进度回调不要重入 plan()**：回调在规划线程上执行，只应做轻量操作。
8. **`Status` 建议使用 POD 字段**：减少克隆、哈希和比较开销。

## 构建与测试

planner 已接入工程的 Make 与 CMake 构建。CMake 中的目标为 `tbox::tbox_planner`（INTERFACE 头文件库）：

```bash
# 构建并运行 planner 单元测试
rm -rf .build/planner
make ENABLE_ASAN=1 test MODULES=planner
.build/planner/test

# 构建示例
make ENABLE_ASAN=1 examples
```

示例源码：

```text
examples/planner/astar/sweeper/sweeper.cpp
examples/planner/astar/map_path/map_path.cpp
examples/planner/astar/game/game.cpp
```

示例说明见 `examples/planner/astar/README.md` 与 `examples/planner/astar/game/README.md`。

## 相关模块

- **flow**：负责执行既定流程；planner 负责搜索流程/动作序列，两者可以配合使用。
- **base**：日志、断言等基础设施。
- **event**：若需要把规划结果异步执行，可结合事件循环调度。

planner 本身是 header-only，不依赖其它 cpp-tbox 模块。
