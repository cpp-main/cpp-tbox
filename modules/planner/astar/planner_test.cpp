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

#include <gtest/gtest.h>

#include "planner.hpp"

#include <memory>

using namespace tbox::planner::astar;

namespace {

struct TestStatus : Status {
    int x = 0;
    bool flag = false;

    Status* clone() const override { return new TestStatus(*this); }
    std::size_t hash() const override {
        std::size_t h = hashValue(x);
        return hashCombine(h, hashValue(flag));
    }
    bool equals(const Status& o) const override {
        const auto& r = static_cast<const TestStatus&>(o);
        return x == r.x && flag == r.flag;
    }
};

enum class Phase { A, B, C };

struct PhaseStatus : Status {
    Phase p = Phase::A;

    Status* clone() const override { return new PhaseStatus(*this); }
    std::size_t hash() const override { return hashValue(static_cast<int>(p)); }
    bool equals(const Status& o) const override {
        return p == static_cast<const PhaseStatus&>(o).p;
    }
};

struct ToB : Action {
    const char* name() const override { return "to_b"; }
    double duration() const override { return 2; }
    bool canStart(const Status& s) const override {
        return static_cast<const PhaseStatus&>(s).p == Phase::A;
    }
    void applyEnd(Status& s) const override { static_cast<PhaseStatus&>(s).p = Phase::B; }
};

struct ToC : Action {
    const char* name() const override { return "to_c"; }
    double duration() const override { return 1; }
    bool canStart(const Status& s) const override {
        return static_cast<const PhaseStatus&>(s).p == Phase::B;
    }
    void applyEnd(Status& s) const override { static_cast<PhaseStatus&>(s).p = Phase::C; }
};

struct WorkStatus : Status {
    int workers = 0;
    int done = 0;

    Status* clone() const override { return new WorkStatus(*this); }
    std::size_t hash() const override {
        return hashCombine(hashValue(workers), hashValue(done));
    }
    bool equals(const Status& o) const override {
        const auto& r = static_cast<const WorkStatus&>(o);
        return workers == r.workers && done == r.done;
    }
};

struct DoTask : Action {
    bool concurrent;
    explicit DoTask(bool c) : concurrent(c) {}
    const char* name() const override { return "task"; }
    double duration() const override { return 3; }
    bool canStart(const Status& s) const override {
        return static_cast<const WorkStatus&>(s).workers >= 1;
    }
    void applyStart(Status& s) const override { static_cast<WorkStatus&>(s).workers -= 1; }
    void applyEnd(Status& s) const override {
        auto& r = static_cast<WorkStatus&>(s);
        r.workers += 1;
        r.done += 1;
    }
    bool allowConcurrent() const override { return concurrent; }
};

struct GoldStatus : Status {
    int gold = 5;
    int stone = 0;

    Status* clone() const override { return new GoldStatus(*this); }
    std::size_t hash() const override {
        return hashCombine(hashValue(gold), hashValue(stone));
    }
    bool equals(const Status& o) const override {
        const auto& r = static_cast<const GoldStatus&>(o);
        return gold == r.gold && stone == r.stone;
    }
};

struct Craft : Action {
    const char* name() const override { return "craft"; }
    double duration() const override { return 1; }
    bool canStart(const Status&) const override { return true; }
    void applyEnd(Status& s) const override {
        auto& r = static_cast<GoldStatus&>(s);
        r.stone += 1;
        r.gold -= 10;
    }
};

struct LockStatus : Status {
    int key = 0;
    int door = 0;

    Status* clone() const override { return new LockStatus(*this); }
    std::size_t hash() const override {
        return hashCombine(hashValue(key), hashValue(door));
    }
    bool equals(const Status& o) const override {
        const auto& r = static_cast<const LockStatus&>(o);
        return key == r.key && door == r.door;
    }
};

struct Unlock : Action {
    const char* name() const override { return "unlock"; }
    bool canStart(const Status& s) const override {
        return static_cast<const LockStatus&>(s).key >= 1;
    }
    void applyEnd(Status& s) const override { static_cast<LockStatus&>(s).door = 1; }
};

// Compact robot scenario (task then charge) for the end-to-end makespan check.
enum class LegMode { Stand, Walk };
enum class BodyState { Lie, Stand };

struct RobotStatus : Status {
    int body = 1, task = 0;
    LegMode leg = LegMode::Stand;
    BodyState body_state = BodyState::Lie;
    bool reach_work = false, reach_charge = false, charging = false;

    Status* clone() const override { return new RobotStatus(*this); }
    std::size_t hash() const override {
        std::size_t h = hashValue(body);
        h = hashCombine(h, hashValue(task));
        h = hashCombine(h, hashValue(static_cast<int>(leg)));
        h = hashCombine(h, hashValue(static_cast<int>(body_state)));
        h = hashCombine(h, hashValue(reach_work));
        h = hashCombine(h, hashValue(reach_charge));
        return hashCombine(h, hashValue(charging));
    }
    bool equals(const Status& o) const override {
        const auto& r = static_cast<const RobotStatus&>(o);
        return body == r.body && task == r.task && leg == r.leg &&
               body_state == r.body_state && reach_work == r.reach_work &&
               reach_charge == r.reach_charge && charging == r.charging;
    }
};

#define BORROW_BODY \
    void applyStart(Status& s) const override { static_cast<RobotStatus&>(s).body -= 1; }

struct RStandUp : Action {
    const char* name() const override { return "stand_up"; }
    double duration() const override { return 1; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.body_state == BodyState::Lie && r.leg == LegMode::Stand;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.body_state = BodyState::Stand;
    }
};

struct RSwitchWalk : Action {
    const char* name() const override { return "switch_walk"; }
    double duration() const override { return 1; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.leg == LegMode::Stand;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.leg = LegMode::Walk;
    }
};

struct RSwitchStand : Action {
    const char* name() const override { return "switch_stand"; }
    double duration() const override { return 1; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.leg == LegMode::Walk;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.leg = LegMode::Stand;
    }
};

struct RNavWork : Action {
    const char* name() const override { return "nav_work"; }
    double duration() const override { return 5; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.leg == LegMode::Walk && r.body_state == BodyState::Stand;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.reach_work = true;
        r.reach_charge = false;
    }
};

struct RNavCharge : Action {
    const char* name() const override { return "nav_charge"; }
    double duration() const override { return 5; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.leg == LegMode::Walk && r.body_state == BodyState::Stand;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.reach_charge = true;
        r.reach_work = false;
    }
};

struct RWorking : Action {
    const char* name() const override { return "working"; }
    double duration() const override { return 1; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.reach_work && r.leg == LegMode::Stand &&
               r.body_state == BodyState::Stand;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.task += 1;
    }
};

struct RDocking : Action {
    const char* name() const override { return "docking"; }
    double duration() const override { return 1; }
    bool canStart(const Status& s) const override {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.body >= 1 && r.reach_charge && r.leg == LegMode::Walk &&
               r.body_state == BodyState::Stand;
    }
    BORROW_BODY
    void applyEnd(Status& s) const override {
        auto& r = static_cast<RobotStatus&>(s);
        r.body += 1;
        r.charging = true;
    }
};

// ---- path-bound invariants -------------------------------------------------

struct BoundStatus : Status {
    int stage = 0;
    int done = 0;
    int ticks = 0;
    int alt = 0;
    int wood = 0;

    Status* clone() const override { return new BoundStatus(*this); }
    std::size_t hash() const override {
        std::size_t h = hashValue(stage);
        h = hashCombine(h, hashValue(done));
        h = hashCombine(h, hashValue(ticks));
        h = hashCombine(h, hashValue(alt));
        return hashCombine(h, hashValue(wood));
    }
    bool equals(const Status& o) const override {
        const auto& r = static_cast<const BoundStatus&>(o);
        return stage == r.stage && done == r.done && ticks == r.ticks &&
               alt == r.alt && wood == r.wood;
    }
};

// Zero-cost durative loops: with TotalCost the objective stays 0 forever.
// Two durations keep the search tree branching, so prunes during the final
// layer are still visible to a later Progress report.
struct IdleTen : Action {
    const char* name() const override { return "idle_10"; }
    double duration() const override { return 10; }
    bool canStart(const Status&) const override { return true; }
};

struct IdleTwenty : Action {
    const char* name() const override { return "idle_20"; }
    double duration() const override { return 20; }
    bool canStart(const Status&) const override { return true; }
};

// Instant actions that only accumulate cost (and distinct counters, so keys
// differ and the tree branches instead of collapsing).
struct TickInstant : Action {
    const char* name() const override { return "tick"; }
    double cost() const override { return 1; }
    bool canStart(const Status&) const override { return true; }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).ticks += 1;
    }
};

struct TickAlt : Action {
    const char* name() const override { return "tick_alt"; }
    double cost() const override { return 1; }
    bool canStart(const Status&) const override { return true; }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).alt += 1;
    }
};

struct ExpensivePath : Action {
    const char* name() const override { return "expensive"; }
    double cost() const override { return 5; }
    bool canStart(const Status& s) const override {
        return static_cast<const BoundStatus&>(s).stage == 0;
    }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).stage = 1;
    }
};

struct CheapPath : Action {
    const char* name() const override { return "cheap"; }
    double cost() const override { return 1; }
    bool canStart(const Status& s) const override {
        return static_cast<const BoundStatus&>(s).stage == 0;
    }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).stage = 1;
    }
};

struct FinishStage : Action {
    const char* name() const override { return "finish"; }
    double cost() const override { return 4; }
    bool canStart(const Status& s) const override {
        return static_cast<const BoundStatus&>(s).stage == 1;
    }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).done = 1;
    }
};

struct SlowPath : Action {
    const char* name() const override { return "slow"; }
    double duration() const override { return 100; }
    bool canStart(const Status& s) const override {
        return static_cast<const BoundStatus&>(s).stage == 0;
    }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).stage = 1;
    }
};

struct FastPath : Action {
    const char* name() const override { return "fast"; }
    double duration() const override { return 10; }
    double cost() const override { return 5; }
    bool canStart(const Status& s) const override {
        return static_cast<const BoundStatus&>(s).stage == 0;
    }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).stage = 1;
    }
};

struct SellWood : Action {
    const char* name() const override { return "sell_wood"; }
    bool canStart(const Status& s) const override {
        return static_cast<const BoundStatus&>(s).wood >= 50;
    }
    void applyEnd(Status& s) const override {
        static_cast<BoundStatus&>(s).wood -= 50;
    }
};

}  // namespace

TEST(AstarPlanner, status_clone_hash_equals) {
    TestStatus a;
    a.x = 5;
    a.flag = true;
    std::unique_ptr<Status> b(a.clone());
    EXPECT_TRUE(a.equals(*b));
    EXPECT_EQ(a.hash(), b->hash());
    static_cast<TestStatus*>(b.get())->x = 7;
    EXPECT_TRUE(!a.equals(*b));
    EXPECT_EQ(a.x, 5);  // deep copy: original untouched
}

TEST(AstarPlanner, enum_chain) {
    PhaseStatus init;
    const ToB to_b;
    const ToC to_c;
    Problem p;
    p.initial = &init;
    p.actions = { &to_b, &to_c };
    p.goal = [](const Status& s) { return static_cast<const PhaseStatus&>(s).p == Phase::C; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 3.0);  // to_b (2) then to_c (1)
    EXPECT_TRUE(static_cast<const PhaseStatus&>(*s.final_state).p == Phase::C);
}

TEST(AstarPlanner, resource_borrow_concurrent) {
    WorkStatus init;
    init.workers = 2;
    const DoTask task(true);  // allowConcurrent
    Problem p;
    p.initial = &init;
    p.actions = { &task };
    p.goal = [](const Status& s) { return static_cast<const WorkStatus&>(s).done >= 2; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 3.0);  // both tasks in parallel
}

TEST(AstarPlanner, allow_concurrent_false_is_serial) {
    WorkStatus init;
    init.workers = 2;
    const DoTask task(false);  // default: one concurrent copy
    Problem p;
    p.initial = &init;
    p.actions = { &task };
    p.goal = [](const Status& s) { return static_cast<const WorkStatus&>(s).done >= 2; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 6.0);  // two tasks serial
}

TEST(AstarPlanner, invariant_enforced_at_completion) {
    GoldStatus init;
    const Craft craft;
    Problem p;
    p.initial = &init;
    p.actions = { &craft };
    p.invariant = [](const Status& s, double, double) {
        return static_cast<const GoldStatus&>(s).gold >= 0;
    };
    p.goal = [](const Status& s) { return static_cast<const GoldStatus&>(s).stone >= 1; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(!s.found);  // the only action would drive gold negative
}

TEST(AstarPlanner, goal_already_satisfied) {
    WorkStatus init;
    init.done = 1;
    const DoTask task(false);
    Problem p;
    p.initial = &init;
    p.actions = { &task };
    p.goal = [](const Status& s) { return static_cast<const WorkStatus&>(s).done >= 1; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 0.0);
    EXPECT_TRUE(s.steps.empty());
}

TEST(AstarPlanner, unreachable_goal) {
    LockStatus init;  // key == 0
    const Unlock unlock;
    Problem p;
    p.initial = &init;
    p.actions = { &unlock };
    p.goal = [](const Status& s) { return static_cast<const LockStatus&>(s).door >= 1; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(!s.found);
}

TEST(AstarPlanner, progress_callback_reports_and_preserves_result) {
    WorkStatus init;
    init.workers = 2;
    const DoTask task(true);
    Problem p;
    p.initial = &init;
    p.actions = { &task };
    p.goal = [](const Status& s) { return static_cast<const WorkStatus&>(s).done >= 2; };

    std::vector<Progress> reports;
    Planner::Options opts;
    opts.progress_every_nodes = 1;  // report on every expansion
    opts.on_progress = [&](const Progress& pr) {
        reports.push_back(pr);
        return true;
    };

    Schedule s = Planner{}.plan(p, opts);
    EXPECT_TRUE(s.found);
    EXPECT_TRUE(!s.cancelled);
    EXPECT_EQ(s.makespan, 3.0);  // same result as without a callback

    EXPECT_FALSE(reports.empty());
    EXPECT_EQ(reports.front().expanded, 0u);  // start-of-search report
    for (std::size_t i = 0; i < reports.size(); ++i) {
        EXPECT_TRUE(reports[i].elapsed_sec >= 0.0);
        if (i > 0) {
            EXPECT_TRUE(reports[i - 1].expanded <= reports[i].expanded);
        }
    }
    EXPECT_TRUE(reports.back().expanded > 0);
    EXPECT_TRUE(reports.back().closed > 0);
}

TEST(AstarPlanner, progress_callback_can_cancel) {
    WorkStatus init;
    init.workers = 2;
    const DoTask task(true);
    Problem p;
    p.initial = &init;
    p.actions = { &task };
    p.goal = [](const Status& s) { return static_cast<const WorkStatus&>(s).done >= 2; };

    int calls = 0;
    Planner::Options opts;
    opts.progress_every_nodes = 1;
    opts.on_progress = [&](const Progress&) {
        ++calls;
        return false;  // stop at the very first report
    };

    Schedule s = Planner{}.plan(p, opts);
    EXPECT_TRUE(!s.found);
    EXPECT_TRUE(s.cancelled);
    EXPECT_EQ(calls, 1);
}

TEST(AstarPlanner, progress_callback_throttled_by_nodes) {
    WorkStatus init;
    init.workers = 2;
    const DoTask task(true);
    Problem p;
    p.initial = &init;
    p.actions = { &task };
    p.goal = [](const Status& s) { return static_cast<const WorkStatus&>(s).done >= 2; };

    int calls = 0;
    Planner::Options opts;
    opts.progress_every_nodes = 1000000;  // never reached at this problem size
    opts.progress_every_sec = 0.0;        // time throttle disabled
    opts.on_progress = [&](const Progress&) {
        ++calls;
        return true;
    };

    Schedule s = Planner{}.plan(p, opts);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(calls, 1);  // only the start-of-search report
}

TEST(AstarPlanner, robot_task_then_charge) {
    RobotStatus init;
    const RStandUp stand_up;
    const RSwitchWalk switch_walk;
    const RSwitchStand switch_stand;
    const RNavWork nav_work;
    const RNavCharge nav_charge;
    const RWorking working;
    const RDocking docking;
    Problem p;
    p.initial = &init;
    p.actions = { &stand_up, &switch_walk, &nav_work, &switch_stand,
                  &working, &nav_charge, &docking };
    p.goal = [](const Status& s) {
        const auto& r = static_cast<const RobotStatus&>(s);
        return r.task >= 1 && r.charging;
    };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 15.0);  // all 7 single-body actions serial: 1+1+5+1+5+1+1
    const auto& f = static_cast<const RobotStatus&>(*s.final_state);
    EXPECT_TRUE(f.task >= 1);
    EXPECT_TRUE(f.charging);
}

TEST(AstarPlanner, time_cap_prunes_zero_cost_loops) {
    BoundStatus init;
    const IdleTen ten;
    const IdleTwenty twenty;
    Problem p;
    p.initial = &init;
    p.actions = { &ten, &twenty };
    p.goal = [](const Status&) { return false; };
    p.objective = Objective::kTotalCost;  // g stays 0; only time grows

    Planner::Options opts;
    opts.max_nodes = 1000;
    opts.progress_every_nodes = 1;

    // Without a bound the zero-cost loops consume the whole node budget.
    std::size_t unbounded_expanded = 0;
    opts.on_progress = [&](const Progress& pr) {
        unbounded_expanded = pr.expanded;
        return true;
    };
    Schedule s = Planner{}.plan(p, opts);
    EXPECT_TRUE(!s.found);
    EXPECT_EQ(unbounded_expanded, 1000u);

    // With a time cap the search stops at the cap instead.
    p.invariant = [](const Status&, double time, double) { return time <= 50.0; };
    std::size_t bounded_expanded = 0;
    std::size_t max_pruned = 0;
    std::size_t last_pruned = 0;
    bool monotone = true;
    opts.on_progress = [&](const Progress& pr) {
        bounded_expanded = pr.expanded;
        if (pr.pruned < last_pruned)
            monotone = false;
        last_pruned = pr.pruned;
        if (pr.pruned > max_pruned)
            max_pruned = pr.pruned;
        return true;
    };
    Schedule b = Planner{}.plan(p, opts);
    EXPECT_TRUE(!b.found);
    EXPECT_TRUE(bounded_expanded < 1000u);
    EXPECT_TRUE(monotone);
    // The final prune may happen during the last expansion (Progress is
    // reported at the start of an expansion), so check the maximum seen.
    EXPECT_TRUE(max_pruned > 0u);
}

TEST(AstarPlanner, instant_actions_respect_cost_cap) {
    BoundStatus init;
    const TickInstant tick;
    const TickAlt tick_alt;
    Problem p;
    p.initial = &init;
    p.actions = { &tick, &tick_alt };
    p.goal = [](const Status&) { return false; };

    Planner::Options opts;
    opts.max_nodes = 1000;
    opts.progress_every_nodes = 1;

    std::size_t unbounded_expanded = 0;
    opts.on_progress = [&](const Progress& pr) {
        unbounded_expanded = pr.expanded;
        return true;
    };
    Schedule s = Planner{}.plan(p, opts);
    EXPECT_TRUE(!s.found);
    EXPECT_EQ(unbounded_expanded, 1000u);

    // A cost cap must not be bypassed by a batch of instant actions.
    p.invariant = [](const Status&, double, double cost) { return cost <= 3.0; };
    std::size_t bounded_expanded = 0;
    std::size_t max_pruned = 0;
    opts.on_progress = [&](const Progress& pr) {
        bounded_expanded = pr.expanded;
        if (pr.pruned > max_pruned)
            max_pruned = pr.pruned;
        return true;
    };
    Schedule b = Planner{}.plan(p, opts);
    EXPECT_TRUE(!b.found);
    EXPECT_TRUE(bounded_expanded < 1000u);
    EXPECT_TRUE(max_pruned > 0u);
}

TEST(AstarPlanner, cost_cap_keeps_cheaper_makespan_path) {
    BoundStatus init;  // stage 0
    const ExpensivePath expensive;  // instant, cost 5, listed first
    const CheapPath cheap;          // instant, cost 1, same resulting state
    const FinishStage finish;       // instant, cost 4
    Problem p;
    p.initial = &init;
    p.actions = { &expensive, &cheap, &finish };
    p.goal = [](const Status& s) {
        return static_cast<const BoundStatus&>(s).done == 1;
    };
    p.objective = Objective::kMakespan;
    p.invariant = [](const Status&, double, double cost) { return cost <= 5.0; };

    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 0.0);
    EXPECT_EQ(s.cost, 5.0);  // 1 (cheap) + 4 (finish); the cost-9 route is pruned
    EXPECT_EQ(s.steps.size(), 2u);
    EXPECT_TRUE(s.steps[0].action == &cheap);
    EXPECT_TRUE(s.steps[1].action == &finish);
}

TEST(AstarPlanner, makespan_cap_under_total_cost_selects_fast_path) {
    BoundStatus init;  // stage 0
    const SlowPath slow;  // duration 100, cost 0
    const FastPath fast;  // duration 10, cost 5
    Problem p;
    p.initial = &init;
    p.actions = { &slow, &fast };
    p.goal = [](const Status& s) {
        return static_cast<const BoundStatus&>(s).stage == 1;
    };
    p.objective = Objective::kTotalCost;

    // Without a cap TotalCost prefers the free, slow route.
    {
        Schedule u = Planner{}.plan(p);
        EXPECT_TRUE(u.found);
        EXPECT_EQ(u.makespan, 100.0);
        EXPECT_EQ(u.cost, 0.0);
    }

    // The deadline rejects the slow completion at t=100 and keeps the fast one.
    p.invariant = [](const Status&, double time, double) { return time <= 50.0; };
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);
    EXPECT_EQ(s.makespan, 10.0);
    EXPECT_EQ(s.cost, 5.0);
    EXPECT_EQ(s.steps.size(), 1u);
    EXPECT_TRUE(s.steps[0].action == &fast);
}

TEST(AstarPlanner, instant_actions_are_checked_too) {
    BoundStatus init;
    init.wood = 400;  // violates the cap below
    const SellWood sell;
    Problem p;
    p.initial = &init;
    p.actions = { &sell };
    p.goal = [](const Status& s) {
        return static_cast<const BoundStatus&>(s).wood <= 300;
    };
    p.invariant = [](const Status& s, double, double) {
        return static_cast<const BoundStatus&>(s).wood <= 300;
    };

    // Every sale goes 400 -> 350 (still out of bounds), so the first instant
    // step is pruned: the invariant is checked after instant actions too.
    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(!s.found);
}

TEST(AstarPlanner, cap_equal_to_optimum_is_accepted) {
    PhaseStatus init;
    const ToB to_b;
    const ToC to_c;
    Problem p;
    p.initial = &init;
    p.actions = { &to_b, &to_c };
    p.goal = [](const Status& s) {
        return static_cast<const PhaseStatus&>(s).p == Phase::C;
    };
    p.invariant = [](const Status&, double time, double) { return time <= 3.0; };

    Schedule s = Planner{}.plan(p);
    EXPECT_TRUE(s.found);  // the cap is inclusive: exactly 3 is allowed
    EXPECT_EQ(s.makespan, 3.0);
    EXPECT_EQ(s.cost, 0.0);
}

TEST(AstarPlanner, annotate_after_and_reserve_options) {
    PhaseStatus init;
    const ToB to_b;
    const ToC to_c;
    Problem p;
    p.initial = &init;
    p.actions = { &to_b, &to_c };
    p.goal = [](const Status& s) {
        return static_cast<const PhaseStatus&>(s).p == Phase::C;
    };

    // Default: Step::after is filled for every scheduled action.
    Schedule a = Planner{}.plan(p);
    EXPECT_TRUE(a.found);
    EXPECT_EQ(a.steps.size(), 2u);
    for (const Step& step : a.steps)
        EXPECT_TRUE(static_cast<bool>(step.after));

    // Opting out skips the replay/clone work; the schedule itself is unchanged.
    Planner::Options opts;
    opts.annotate_after = false;
    opts.reserve_nodes = 8;
    Schedule b = Planner{}.plan(p, opts);
    EXPECT_TRUE(b.found);
    EXPECT_EQ(b.steps.size(), 2u);
    for (const Step& step : b.steps)
        EXPECT_TRUE(!step.after);
}

namespace {

struct CountingFactory : StatusFactory {
    int clones = 0;
    int destroys = 0;

    Status* clone(const Status& src) override {
        ++clones;
        return src.clone();
    }

    void destroy(Status* p) override {
        ++destroys;
        delete p;
    }
};

}  // namespace

TEST(AstarPlanner, state_factory_owns_search_states_and_result_is_detached) {
    PhaseStatus init;
    const ToB to_b;
    const ToC to_c;
    Problem p;
    p.initial = &init;
    p.actions = { &to_b, &to_c };
    p.goal = [](const Status& s) {
        return static_cast<const PhaseStatus&>(s).p == Phase::C;
    };

    Schedule s;
    {
        CountingFactory factory;
        p.state_factory = &factory;
        s = Planner{}.plan(p);

        EXPECT_TRUE(s.found);
        EXPECT_EQ(s.makespan, 3.0);
        EXPECT_TRUE(factory.clones > 0);
        // Every search-state clone must be released exactly once, even though
        // the factory itself is about to go out of scope.
        EXPECT_EQ(factory.clones, factory.destroys);
    }

    // The factory (and any arena it might own) is gone, but the result was
    // produced through Status::clone() and must still be valid.
    EXPECT_TRUE(s.final_state);
    EXPECT_TRUE(static_cast<const PhaseStatus&>(*s.final_state).p == Phase::C);
    EXPECT_EQ(s.steps.size(), 2u);
    for (const Step& step : s.steps)
        EXPECT_TRUE(static_cast<bool>(step.after));
}
