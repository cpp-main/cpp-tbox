# Planning Module (planner)

## What is it?

The planner module provides a forward state-space planner based on A*. The namespace is `tbox::planner::astar`, and the implementation lives in `modules/planner/astar/`. It is a **header-only** module.

It does not execute a pre-defined flow. Instead, given an initial state, available actions, a goal condition and optional constraints, it searches for a feasible and better action sequence/schedule.

Difference from the flow module:

- **flow**: executes state machines or behavior trees that are already defined;
- **planner**: automatically searches action combinations, ordering and concurrent schedules for a goal.

## Why do you need it?

In robotics, task scheduling, path planning and resource-constrained systems, actions often have durations, resource usage, concurrency limits and different costs. Writing all branches by hand is tedious and makes optimality hard to guarantee.

planner supports:

- durative and instantaneous actions;
- concurrent copies of the same action;
- resource borrow/return modeling;
- path constraints such as time and cost limits;
- `kMakespan` (minimum completion time) and `kTotalCost` (minimum total cost) objectives;
- admissible heuristic search;
- search progress reporting and cancellation;
- an optional per-plan state allocator.

## Header Files

```cpp
#include <tbox/planner/astar/planner.hpp>
```

`planner.hpp` includes:

```cpp
#include <tbox/planner/astar/status.hpp>
#include <tbox/planner/astar/action.hpp>
#include <tbox/planner/astar/problem.hpp>
```

## Core Classes and Interfaces

### Status — User-defined World State

`Status` is the base class of a world state. Derived classes should preferably contain only POD fields (`int`, `double`, `bool`, `enum class`, etc.), avoiding strings or containers on the search hot path.

| Method | Description |
|--------|-------------|
| `Status* clone() const` | Deep copy for search states and results |
| `std::size_t hash() const` | State hash; must be consistent with `equals()` |
| `bool equals(const Status&) const` | State equality, used on hash collisions |

### Action — Action/Operator

`Action` represents an action the planner may try. The action objects are owned by the caller and must outlive the `plan()` call.

| Method | Description |
|--------|-------------|
| `const char* name() const` | Action name for debugging and output |
| `double duration() const` | Duration; `0` means an instantaneous action |
| `bool canStart(const Status&) const` | Whether the action can start in the state |
| `void applyStart(Status&) const` | Start effect, often borrowing/consuming resources |
| `void applyEnd(Status&) const` | End effect, often returning resources/producing results |
| `double cost() const` | Per-action cost, must be non-negative |
| `bool allowConcurrent() const` | Whether multiple copies may run concurrently |

### Problem — Complete Planning Problem

| Field | Description |
|-------|-------------|
| `const Status* initial` | Initial state; cloned internally |
| `std::vector<const Action*> actions` | Available actions; pointers are borrowed |
| `StatusFactory* state_factory` | Optional custom search-state allocator |
| `std::function<bool(const Status&)> goal` | Goal condition, required |
| `std::function<bool(const Status&, double time, double cost)> invariant` | Optional path constraint |
| `std::function<double(const Status&)> heuristic` | Optional heuristic; must be admissible |
| `Objective objective` | Optimization objective, default `kMakespan` |

### Objective — Optimization Objective

| Value | Meaning |
|-------|---------|
| `Objective::kMakespan` | Minimize total completion time |
| `Objective::kTotalCost` | Minimize accumulated `Action::cost()` along the path |

Note: `Action::cost()` is accumulated into `Schedule::cost` and the `cost` argument of `invariant` for both objectives, so cost limits can always be used for pruning. Even with `kTotalCost`, `Schedule::makespan` still records the actual total schedule duration.

### Planner and Options

```cpp
Schedule Planner::plan(const Problem& problem,
                       const Options& options = {}) const;
```

Common `Planner::Options` fields:

| Field | Default | Description |
|-------|---------|-------------|
| `max_nodes` | `1000000` | Maximum expanded nodes |
| `time_limit_sec` | `0` | Wall-clock limit; `0` means unlimited |
| `reserve_nodes` | `0` | Pre-reserve open/closed container capacity |
| `annotate_after` | `true` | Replay the plan and fill `Step::after` |
| `on_progress` | empty | Progress callback; return `false` to cancel |
| `progress_every_nodes` | `0` | Throttle progress reports by node count |
| `progress_every_sec` | `0` | Throttle progress reports by time |

When both throttle values are `0` and a callback is set, every node is reported.

### Schedule and Step — Planning Result

`Schedule`:

| Field | Description |
|-------|-------------|
| `bool found` | Whether a feasible plan was found |
| `bool cancelled` | Whether the search was cancelled by the progress callback |
| `double makespan` | Total plan duration |
| `double cost` | Sum of action costs in the plan |
| `std::vector<Step> steps` | Steps sorted by start time |
| `std::unique_ptr<Status> final_state` | Final state |

`Step`:

| Field | Description |
|-------|-------------|
| `const Action* action` | Action of this step |
| `double start` | Start time |
| `double end` | End time |
| `std::shared_ptr<const Status> after` | State after the action, for debugging/printing |

## Time and Search Model

The planner performs event-driven forward search. A search node contains:

1. the current state;
2. the current time;
3. the set of running actions and their end times.

Action semantics:

- `duration() == 0`: instantaneous, `applyStart()` and `applyEnd()` happen at the same time;
- `duration() > 0`: the action starts now and `applyEnd()` runs at its end time;
- `allowConcurrent() == false`: at most one copy of this action at the same time;
- `allowConcurrent() == true`: multiple copies may run concurrently, usually limited by `canStart()` and resource fields.

`Problem::invariant(status, time, cost)` is checked at action boundaries:

- after `applyStart()` of a durative action;
- after `applyEnd()` of an instantaneous action;
- when running actions complete;
- when checking the goal.

Returning `false` prunes the branch, so constraints such as `time <= deadline` and `cost <= budget` can be expressed directly.

## Usage Examples

### Minimal Example: Advance Two Stages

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

### Concurrency and Resource Borrowing

```cpp
struct TaskStatus : Status {
    int idle_workers = 2;
    int finished = 0;

    //! clone/hash/equals omitted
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

With `allowConcurrent()` returning `true`, multiple `DoTask` copies may start while `canStart()` still holds. If there is only one resource, `canStart()` naturally blocks the second copy after `applyStart()` consumes it.

### `Objective::kTotalCost` Map Path Planning

Example source:

```text
examples/planner/astar/map_path/map_path.cpp
```

Core setting:

```cpp
Problem problem;
problem.objective = Objective::kTotalCost;
```

In this example every step has `duration() == 1`, but `Action::cost()` differs by terrain:

- `kMakespan` takes the 14-step straight route with total cost 118;
- `kTotalCost` takes the 16-step detour with total cost 16.

Because `Action::cost()` has no state argument, if the traversal cost depends on the target cell, create separate actions for each “direction + terrain cost” combination as the example does, or encode the cost in the action itself.

### Durative Actions, Resources and Heuristics

```text
examples/planner/astar/sweeper/sweeper.cpp
```

This example simulates a home sweeping/mopping robot and demonstrates:

- durative actions for charging, adding water, dust collection, sweeping and mopping;
- resource constraints for battery, water and dust box;
- `Problem::invariant` for battery limits and execution order;
- a custom admissible heuristic;
- progress reporting and node budget.

### Business Game: Base Building and Army Expansion

```text
examples/planner/astar/game/game.cpp
```

This example applies the planner to a business game: gather resources by mining, logging and quarrying, sell wood, buy metal, upgrade the base, build barracks and recruit soldiers. It demonstrates:

- multiple farmers gathering in parallel and consuming resources;
- construction actions occupying all farmers;
- resource conversion among gold, wood, metal and stone;
- using `Objective::kMakespan` to find the shortest completion time;
- using `Problem::invariant` to cap resources and avoid meaningless state growth.

## Constraints, Heuristics and Pruning

`Problem::invariant` expresses hard constraints, for example:

```cpp
problem.invariant = [](const Status& s, double time, double cost) {
    return time <= 3600.0 && cost <= 200.0;
};
```

`Problem::heuristic` must be admissible (it must not overestimate the true remaining cost), otherwise A* may lose optimality:

```cpp
problem.heuristic = [](const Status& s) -> double {
    //! Return a lower bound of the remaining makespan or total cost
    return 0.0;
};
```

Without a heuristic, `h = 0`; the search remains correct but usually expands more nodes.

## Progress, Cancellation and Node Budget

```cpp
Planner::Options options;
options.max_nodes = 5000000;
options.progress_every_sec = 0.5;
options.on_progress = [](const Progress& p) {
    std::cerr << "expanded=" << p.expanded
              << " open=" << p.open
              << " f=" << p.f << '\n';
    return true;  //! Return false to cancel the search
};
```

After cancellation:

```cpp
schedule.found == false;
schedule.cancelled == true;
```

`Progress` contains `expanded/open/closed/pruned/g/h/f/elapsed_sec`, suitable for logging, progress bars or deadline control from an upper-layer scheduler.

## State Memory Management

By default, search states are created by `Status::clone()` and released with `delete`. For large searches, provide a `StatusFactory`:

```cpp
class MyFactory : public StatusFactory {
  public:
    Status* clone(const Status& src) override {
        return arena_.make<MyStatus>(static_cast<const MyStatus&>(src));
    }

    void destroy(Status* state) override {
        //! Released by the arena
    }

  private:
    MyArena arena_;
};
```

The planner guarantees that every search state is destroyed exactly once. `Schedule::final_state` and `Step::after` are always produced through `Status::clone()`, so they remain valid after the factory or its arena is destroyed.

## Common Scenarios

1. **Robot task planning**: ordering and concurrency of sweeping, charging, water filling and docking;
2. **Map path planning**: optimal paths under obstacles, terrain costs and time limits;
3. **Resource-constrained scheduling**: multiple workers/robots sharing limited resources;
4. **Game AI behavior planning**: search action combinations from the world state;
5. **Automation flow planning**: generate executable steps under time, cost and inventory constraints.

## Important Notes

1. **Status hash and equality must agree**: if `a.equals(b)` is `true`, then `a.hash()` must equal `b.hash()`.
2. **Action objects must outlive plan()**: `Problem::actions` stores borrowed pointers.
3. **`Action::cost()` must be non-negative**: the total-cost objective and cost-limit pruning rely on it.
4. **The heuristic must be admissible**: overestimation breaks optimality.
5. **`Step::after` may be approximate for concurrent plans**: replay cannot fully reconstruct interleaving; `makespan`, `cost` and `final_state` are unaffected.
6. **Zero-cost loops need constraints**: use a time limit, `max_nodes` or `invariant` to prune zero-cost durative loops.
7. **Do not re-enter plan() from the progress callback**: the callback runs on the planning thread and should be lightweight.
8. **Prefer POD fields in Status**: this reduces clone, hash and comparison overhead.

## Build and Tests

planner is integrated into both Make and CMake builds. The CMake target is `tbox::tbox_planner` (an INTERFACE header-only library):

```bash
# Build and run planner unit tests
rm -rf .build/planner
make ENABLE_ASAN=1 test MODULES=planner
.build/planner/test

# Build examples
make ENABLE_ASAN=1 examples
```

Example sources:

```text
examples/planner/astar/sweeper/sweeper.cpp
examples/planner/astar/map_path/map_path.cpp
examples/planner/astar/game/game.cpp
```

See `examples/planner/astar/README.md` and `examples/planner/astar/game/README.md` for details.

## Related Modules

- **flow**: executes defined flows; planner searches for action sequences/schedules. They can be used together.
- **base**: logging, assertions and other infrastructure.
- **event**: use the event loop to execute planning results asynchronously if needed.

planner itself is header-only and has no dependency on other cpp-tbox modules.
