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
 * Copyright (c) 2018 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */
#include <gtest/gtest.h>
#include <tbox/event/loop.h>
#include <tbox/eventx/timer_pool.h>
#include <tbox/base/scope_exit.hpp>
#include <tbox/base/json.hpp>

#include "parallel_action.h"
#include "function_action.h"
#include "sleep_action.h"
#include "dummy_action.h"

namespace tbox {
namespace flow {

TEST(ParallelAction, TwoSleepAction) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para_action = new ParallelAction(*loop);
    SetScopeExitAction([para_action] { delete para_action; });

    auto *sleep_action_1 = new SleepAction(*loop, std::chrono::milliseconds(300));
    auto *sleep_action_2 = new SleepAction(*loop, std::chrono::milliseconds(200));

    EXPECT_NE(para_action->addChild(sleep_action_1), -1);
    EXPECT_NE(para_action->addChild(sleep_action_2), -1);
    EXPECT_TRUE(para_action->isReady());

    para_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason&, const Action::Trace&) {
            EXPECT_TRUE(is_succ);
            loop->exitLoop();
        }
    );

    auto start_time = std::chrono::steady_clock::now();
    para_action->start();
    loop->runLoop();

    auto d = std::chrono::steady_clock::now() - start_time;
    EXPECT_GT(d, std::chrono::milliseconds(290));
    EXPECT_LT(d, std::chrono::milliseconds(310));
}

TEST(ParallelAction, SleepFunctionAction) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto para_action = new ParallelAction(*loop);
    SetScopeExitAction([para_action] { delete para_action; });

    bool nodelay_action_succ = false;
    auto sleep_action = new SleepAction(*loop, std::chrono::milliseconds(50));
    auto function_action = new FunctionAction(*loop,
        [&] {
            nodelay_action_succ = true;
            return true;
        }
    );

    EXPECT_NE(para_action->addChild(sleep_action), -1);
    EXPECT_NE(para_action->addChild(function_action), -1);
    EXPECT_TRUE(para_action->isReady());

    para_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason&, const Action::Trace&) {
            EXPECT_TRUE(is_succ);
            loop->exitLoop();
        }
    );

    auto start_time = std::chrono::steady_clock::now();
    para_action->start();
    loop->runLoop();

    auto d = std::chrono::steady_clock::now() - start_time;
    EXPECT_GT(d, std::chrono::milliseconds(45));
    EXPECT_LT(d, std::chrono::milliseconds(55));

    EXPECT_TRUE(nodelay_action_succ);
}

TEST(ParallelAction, AllFinish) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto para_action = new ParallelAction(*loop, ParallelAction::Mode::kAllFinish);
    SetScopeExitAction([para_action] { delete para_action; });

    auto ta1 = new DummyAction(*loop);
    auto ta2 = new DummyAction(*loop);
    auto ta3 = new DummyAction(*loop);
    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    para_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason&, const Action::Trace&) {
            EXPECT_TRUE(is_succ);
            loop->exitLoop();
        }
    );

    para_action->start();
    loop->runNext([ta1] { ta1->emitFinish(true); });
    loop->runNext([ta2] { ta2->emitFinish(false); });
    loop->runNext([ta3] { ta3->emitFinish(false); });
    loop->runLoop();

    EXPECT_EQ(ta1->state(), Action::State::kFinished);
    EXPECT_EQ(ta2->state(), Action::State::kFinished);
    EXPECT_EQ(ta3->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->result(), Action::Result::kSuccess);
    EXPECT_EQ(ta2->result(), Action::Result::kFail);
    EXPECT_EQ(ta2->result(), Action::Result::kFail);
}

TEST(ParallelAction, AnyFail) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });
    eventx::TimerPool timer_pool(loop);

    auto para_action = new ParallelAction(*loop, ParallelAction::Mode::kAnyFail);
    SetScopeExitAction([para_action] { delete para_action; });

    auto ta1 = new DummyAction(*loop);
    auto ta2 = new DummyAction(*loop);
    auto ta3 = new DummyAction(*loop);
    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    para_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason&, const Action::Trace&) {
            EXPECT_TRUE(is_succ);
            loop->exitLoop();
        }
    );

    para_action->start();
    loop->runNext([ta1] { ta1->emitFinish(true); });
    loop->runNext([ta2] { ta2->emitFinish(false); });
    timer_pool.doAfter(std::chrono::milliseconds(10), [ta3] { ta3->emitStopConfirm(); });
    loop->runLoop();

    EXPECT_EQ(ta1->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->result(), Action::Result::kSuccess);
    EXPECT_EQ(ta2->state(), Action::State::kFinished);
    EXPECT_EQ(ta2->result(), Action::Result::kFail);
    EXPECT_EQ(ta3->state(), Action::State::kStopped);
}

TEST(ParallelAction, AnySucc) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });
    eventx::TimerPool timer_pool(loop);

    auto para_action = new ParallelAction(*loop, ParallelAction::Mode::kAnySucc);
    SetScopeExitAction([para_action] { delete para_action; });

    auto ta1 = new DummyAction(*loop);
    auto ta2 = new DummyAction(*loop);
    auto ta3 = new DummyAction(*loop);
    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    para_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason&, const Action::Trace&) {
            EXPECT_TRUE(is_succ);
            loop->exitLoop();
        }
    );

    para_action->start();
    loop->runNext([ta1] { ta1->emitFinish(false); });
    loop->runNext([ta2] { ta2->emitFinish(true); });
    timer_pool.doAfter(std::chrono::milliseconds(10), [ta3] { ta3->emitStopConfirm(); });
    loop->runLoop();

    EXPECT_EQ(ta1->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->result(), Action::Result::kFail);
    EXPECT_EQ(ta2->state(), Action::State::kFinished);
    EXPECT_EQ(ta2->result(), Action::Result::kSuccess);
    EXPECT_EQ(ta3->state(), Action::State::kStopped);
}

TEST(ParallelAction, Block) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });
    eventx::TimerPool timer_pool(loop);

    auto para_action = new ParallelAction(*loop, ParallelAction::Mode::kAnySucc);
    SetScopeExitAction([para_action] { delete para_action; });

    auto ta1 = new DummyAction(*loop);
    auto ta2 = new DummyAction(*loop);
    auto ta3 = new DummyAction(*loop);
    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    para_action->setBlockCallback(
        [=] (const Action::Reason &r, const Action::Trace &t) {
            EXPECT_EQ(r.code, 111);
            ASSERT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].id, ta2->id());
            loop->exitLoop();
        }
    );

    para_action->start();
    loop->runNext([ta1] { ta1->emitFinish(false); });
    loop->runNext([ta2] { ta2->emitBlock(Action::Reason(111)); });
    timer_pool.doAfter(std::chrono::milliseconds(10), [ta3] { ta3->emitPauseConfirm(); });
    loop->runLoop();

    EXPECT_EQ(ta1->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->result(), Action::Result::kFail);
    EXPECT_EQ(ta2->state(), Action::State::kPaused);
    EXPECT_EQ(ta3->state(), Action::State::kPaused);
}

TEST(ParallelAction, ProcessForwarding) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    class TestAction : public Action {
      public:
        explicit TestAction(event::Loop &loop, const std::string &name) : Action(loop, "Test"), name_(name) { }
        virtual bool isReady() const override { return true; }
        virtual void onStart() override {
            Action::onStart();

            // 上报进度
            nlohmann::json progress;
            progress["task"] = name_;
            progress["status"] = "completed";
            process(progress);

            // 完成动作
            finish(true);
        }
      private:
        std::string name_;
    };

    ParallelAction para_action(*loop, ParallelAction::Mode::kAllFinish);

    bool is_process_callback = false;
    bool is_finish_callback = false;

    auto ta1 = new TestAction(*loop, "Task1");
    auto ta2 = new TestAction(*loop, "Task2");
    para_action.addChild(ta1);
    para_action.addChild(ta2);

    int process_count = 0;
    para_action.setProcessCallback(
        [&](const Json &js_process, const Action::Trace &t) {
            process_count++;
            EXPECT_EQ(js_process.at("status"), "completed");

            // Trace应该包含TestAction -> ParallelAction
            ASSERT_GE(t.size(), 2);
            EXPECT_EQ(t[t.size()-1].type, "Parallel");
            is_process_callback = true;
        }
    );

    para_action.setFinishCallback(
        [&](bool is_succ, const Action::Reason &, const Action::Trace &) {
            EXPECT_TRUE(is_succ);
            is_finish_callback = true;
            loop->exitLoop();
        }
    );

    EXPECT_TRUE(para_action.isReady());
    para_action.start();

    loop->runLoop();

    EXPECT_TRUE(is_process_callback);
    EXPECT_TRUE(is_finish_callback);
    EXPECT_EQ(process_count, 2);  // 两个子Action都应该上报进度
}

TEST(ParallelAction, RequestStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para_action = new ParallelAction(*loop, ParallelAction::Mode::kAllFinish);
    SetScopeExitAction([para_action] { delete para_action; });

    auto *ta1 = new DummyAction(*loop);
    auto *ta2 = new DummyAction(*loop);
    auto *ta3 = new DummyAction(*loop);

    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    bool para_stoped_cb = false;
    para_action->setStopedCallback([&] {
        para_stoped_cb = true;
        loop->exitLoop();
    });

    para_action->start();

    EXPECT_EQ(para_action->state(), Action::State::kRunning);
    EXPECT_EQ(ta1->state(), Action::State::kRunning);
    EXPECT_EQ(ta2->state(), Action::State::kRunning);
    EXPECT_EQ(ta3->state(), Action::State::kRunning);

    //! 请求停止：容器与所有子动作都进入 stoping，而不是立即 stoped
    EXPECT_TRUE(para_action->requestStop());
    EXPECT_EQ(para_action->state(), Action::State::kStopping);
    EXPECT_EQ(ta1->state(), Action::State::kStopping);
    EXPECT_EQ(ta2->state(), Action::State::kStopping);
    EXPECT_EQ(ta3->state(), Action::State::kStopping);
    EXPECT_FALSE(para_stoped_cb);

    //! 子动作逐个确认停止，容器等全部确认后才进入 stoped
    loop->runNext([ta1] { ta1->emitStopConfirm(); });
    loop->runNext([ta2] { ta2->emitStopConfirm(); });
    loop->runNext([ta3] { ta3->emitStopConfirm(); });

    loop->runLoop();

    EXPECT_EQ(ta1->state(), Action::State::kStopped);
    EXPECT_EQ(ta2->state(), Action::State::kStopped);
    EXPECT_EQ(ta3->state(), Action::State::kStopped);
    EXPECT_EQ(para_action->state(), Action::State::kStopped);

    EXPECT_TRUE(para_stoped_cb);
}

TEST(ParallelAction, RequestStopSkipFinished) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para_action = new ParallelAction(*loop, ParallelAction::Mode::kAllFinish);
    SetScopeExitAction([para_action] { delete para_action; });

    //! finish_action 在 onStart 中同步结束
    auto *finish_action = new FunctionAction(*loop, [] { return true; });
    auto *ta1 = new DummyAction(*loop);
    auto *ta2 = new DummyAction(*loop);

    para_action->addChild(finish_action);
    para_action->addChild(ta1);
    para_action->addChild(ta2);

    bool para_stoped_cb = false;
    para_action->setStopedCallback([&] {
        para_stoped_cb = true;
        loop->exitLoop();
    });

    para_action->start();

    EXPECT_EQ(finish_action->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->state(), Action::State::kRunning);
    EXPECT_EQ(ta2->state(), Action::State::kRunning);

    EXPECT_TRUE(para_action->requestStop());
    EXPECT_EQ(para_action->state(), Action::State::kStopping);

    //! 已结束的子动作不受影响，仍在运行的子动作进入 stoping
    EXPECT_EQ(finish_action->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->state(), Action::State::kStopping);
    EXPECT_EQ(ta2->state(), Action::State::kStopping);

    loop->runNext([ta1] { ta1->emitStopConfirm(); });
    loop->runNext([ta2] { ta2->emitStopConfirm(); });

    loop->runLoop();

    EXPECT_EQ(finish_action->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->state(), Action::State::kStopped);
    EXPECT_EQ(ta2->state(), Action::State::kStopped);
    EXPECT_EQ(para_action->state(), Action::State::kStopped);

    EXPECT_TRUE(para_stoped_cb);
}

TEST(ParallelAction, RequestPause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para_action = new ParallelAction(*loop, ParallelAction::Mode::kAllFinish);
    SetScopeExitAction([para_action] { delete para_action; });

    auto *ta1 = new DummyAction(*loop);
    auto *ta2 = new DummyAction(*loop);
    auto *ta3 = new DummyAction(*loop);

    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    bool para_paused_cb = false;
    para_action->setPausedCallback([&] {
        para_paused_cb = true;
        loop->exitLoop();
    });

    para_action->start();

    EXPECT_EQ(para_action->state(), Action::State::kRunning);

    //! 请求暂停：容器与所有子动作都进入 pausing，而不是立即 paused
    EXPECT_TRUE(para_action->requestPause());
    EXPECT_EQ(para_action->state(), Action::State::kPausing);
    EXPECT_EQ(ta1->state(), Action::State::kPausing);
    EXPECT_EQ(ta2->state(), Action::State::kPausing);
    EXPECT_EQ(ta3->state(), Action::State::kPausing);
    EXPECT_FALSE(para_paused_cb);

    //! 子动作逐个确认暂停，容器等全部确认后才进入 paused
    loop->runNext([ta1] { ta1->emitPauseConfirm(); });
    loop->runNext([ta2] { ta2->emitPauseConfirm(); });
    loop->runNext([ta3] { ta3->emitPauseConfirm(); });

    loop->runLoop();

    EXPECT_EQ(ta1->state(), Action::State::kPaused);
    EXPECT_EQ(ta2->state(), Action::State::kPaused);
    EXPECT_EQ(ta3->state(), Action::State::kPaused);
    EXPECT_EQ(para_action->state(), Action::State::kPaused);

    EXPECT_TRUE(para_paused_cb);

    //! 恢复：容器与所有子动作回到 running
    para_action->resume();
    EXPECT_EQ(para_action->state(), Action::State::kRunning);
    EXPECT_EQ(ta1->state(), Action::State::kRunning);
    EXPECT_EQ(ta2->state(), Action::State::kRunning);
    EXPECT_EQ(ta3->state(), Action::State::kRunning);
}

TEST(ParallelAction, RequestPauseSkipFinished) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para_action = new ParallelAction(*loop, ParallelAction::Mode::kAllFinish);
    SetScopeExitAction([para_action] { delete para_action; });

    //! finish_action 在 onStart 中同步结束
    auto *finish_action = new FunctionAction(*loop, [] { return true; });
    auto *ta1 = new DummyAction(*loop);
    auto *ta2 = new DummyAction(*loop);

    para_action->addChild(finish_action);
    para_action->addChild(ta1);
    para_action->addChild(ta2);

    bool para_paused_cb = false;
    para_action->setPausedCallback([&] {
        para_paused_cb = true;
        loop->exitLoop();
    });

    para_action->start();

    EXPECT_EQ(finish_action->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->state(), Action::State::kRunning);
    EXPECT_EQ(ta2->state(), Action::State::kRunning);

    EXPECT_TRUE(para_action->requestPause());
    EXPECT_EQ(para_action->state(), Action::State::kPausing);

    //! 已结束的子动作不受影响，仍在运行的子动作进入 pausing
    EXPECT_EQ(finish_action->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->state(), Action::State::kPausing);
    EXPECT_EQ(ta2->state(), Action::State::kPausing);

    loop->runNext([ta1] { ta1->emitPauseConfirm(); });
    loop->runNext([ta2] { ta2->emitPauseConfirm(); });

    loop->runLoop();

    EXPECT_EQ(finish_action->state(), Action::State::kFinished);
    EXPECT_EQ(ta1->state(), Action::State::kPaused);
    EXPECT_EQ(ta2->state(), Action::State::kPaused);
    EXPECT_EQ(para_action->state(), Action::State::kPaused);

    EXPECT_TRUE(para_paused_cb);
}

//! 子动作 block 时，其它子动作应被 requestPause（进入 pausing），等它们都 paused 之后再上报 block
TEST(ParallelAction, BlockRequestPause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });
    eventx::TimerPool timer_pool(loop);

    auto *para_action = new ParallelAction(*loop, ParallelAction::Mode::kAllFinish);
    SetScopeExitAction([para_action] { delete para_action; });

    auto *ta1 = new DummyAction(*loop);
    auto *ta2 = new DummyAction(*loop);
    auto *ta3 = new DummyAction(*loop);
    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    bool is_blocked = false;
    bool ta2_request_pause = false;
    bool ta3_request_pause = false;

    para_action->setBlockCallback([&](const Action::Reason &r, const Action::Trace &t) {
        is_blocked = true;
        EXPECT_EQ(r.code, 111);
        ASSERT_EQ(t.size(), 2u);
        EXPECT_EQ(t[0].id, ta1->id());
        loop->exitLoop();
    });

    //! 其它子动作应被 requestPause（进入 pausing），而非 forcePause（立即 paused）
    ta2->setRequestPauseCallback([&] {
        ta2_request_pause = true;
        EXPECT_EQ(ta2->state(), Action::State::kPausing);
        timer_pool.doAfter(std::chrono::milliseconds(5), [ta2] { ta2->emitPauseConfirm(); });
    });
    ta3->setRequestPauseCallback([&] {
        ta3_request_pause = true;
        EXPECT_EQ(ta3->state(), Action::State::kPausing);
        timer_pool.doAfter(std::chrono::milliseconds(2), [ta3] { ta3->emitPauseConfirm(); });
    });

    para_action->start();
    EXPECT_EQ(para_action->state(), Action::State::kRunning);

    //! ta1 阻塞，其它子动作被温和地 requestPause，容器暂不上报 block
    loop->runNext([ta1] { ta1->emitBlock(Action::Reason(111)); });

    loop->runLoop();

    EXPECT_TRUE(ta2_request_pause);
    EXPECT_TRUE(ta3_request_pause);
    EXPECT_EQ(ta1->state(), Action::State::kPaused);
    EXPECT_EQ(ta2->state(), Action::State::kPaused);
    EXPECT_EQ(ta3->state(), Action::State::kPaused);
    EXPECT_EQ(para_action->state(), Action::State::kPaused);
    EXPECT_TRUE(is_blocked);
}

//! 子动作完成（其它子动作不再需要工作时），其它子动作应被 requestStop（进入 stopping），等它们都停下来之后再上报 finish
TEST(ParallelAction, FinishRequestStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });
    eventx::TimerPool timer_pool(loop);

    auto *para_action = new ParallelAction(*loop, ParallelAction::Mode::kAnySucc);
    SetScopeExitAction([para_action] { delete para_action; });

    auto *ta1 = new DummyAction(*loop);
    auto *ta2 = new DummyAction(*loop);
    auto *ta3 = new DummyAction(*loop);
    para_action->addChild(ta1);
    para_action->addChild(ta2);
    para_action->addChild(ta3);

    bool is_finished = false;
    bool ta2_request_stop = false;
    bool ta3_request_stop = false;

    para_action->setFinishCallback([&](bool is_succ, const Action::Reason &, const Action::Trace &) {
        is_finished = true;
        EXPECT_TRUE(is_succ);
        loop->exitLoop();
    });

    //! 其它子动作应被 requestStop（进入 stopping），而非 forceStop（立即 stopped）
    ta2->setRequestStopCallback([&] {
        ta2_request_stop = true;
        EXPECT_EQ(ta2->state(), Action::State::kStopping);
        timer_pool.doAfter(std::chrono::milliseconds(4), [ta2] { ta2->emitStopConfirm(); });
    });
    ta3->setRequestStopCallback([&] {
        ta3_request_stop = true;
        EXPECT_EQ(ta3->state(), Action::State::kStopping);
        timer_pool.doAfter(std::chrono::milliseconds(2), [ta3] { ta3->emitStopConfirm(); });
    });

    para_action->start();
    EXPECT_EQ(para_action->state(), Action::State::kRunning);

    //! ta1 成功结束，其它子动作被温和地 requestStop，容器暂不上报 finish
    loop->runNext([ta1] { ta1->emitFinish(true); });

    loop->runLoop();

    EXPECT_TRUE(ta2_request_stop);
    EXPECT_TRUE(ta3_request_stop);
    EXPECT_EQ(ta1->state(), Action::State::kFinished);
    EXPECT_EQ(ta2->state(), Action::State::kStopped);
    EXPECT_EQ(ta3->state(), Action::State::kStopped);
    EXPECT_EQ(para_action->state(), Action::State::kFinished);
    EXPECT_TRUE(is_finished);
}

//! 观察 DummyAction 的 onForceStop/onRequestStop/onForcePause/onRequestPause/onResume 是否被回调
struct ChildCallbacks {
    bool force_stop = false;
    bool request_stop = false;
    bool force_pause = false;
    bool request_pause = false;
    bool resume = false;
};

static void WatchChild(DummyAction *child, ChildCallbacks &cb) {
    child->setForceStopCallback([&cb] { cb.force_stop = true; });
    child->setRequestStopCallback([&cb] { cb.request_stop = true; });
    child->setForcePauseCallback([&cb] { cb.force_pause = true; });
    child->setRequestPauseCallback([&cb] { cb.request_pause = true; });
    child->setResumeCallback([&cb] { cb.resume = true; });
}

static void ExpectCallbacks(const ChildCallbacks &cb,
                            bool force_stop, bool request_stop, bool force_pause,
                            bool request_pause, bool resume) {
    EXPECT_EQ(cb.force_stop, force_stop);
    EXPECT_EQ(cb.request_stop, request_stop);
    EXPECT_EQ(cb.force_pause, force_pause);
    EXPECT_EQ(cb.request_pause, request_pause);
    EXPECT_EQ(cb.resume, resume);
}

//! 先 requestPause()，未完全切换 paused 时又 resume()，子动作应收到 onResume() 恢复
TEST(ParallelAction, RequestPauseThenResume) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestPause();
    EXPECT_EQ(para->state(), Action::State::kPausing);
    EXPECT_EQ(child->state(), Action::State::kPausing);
    EXPECT_EQ(child2->state(), Action::State::kPausing);

    para->resume();
    EXPECT_EQ(para->state(), Action::State::kRunning);
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    ExpectCallbacks(cb, false, false, false, true, true);
    ExpectCallbacks(cb2, false, false, false, true, true);
}

//! 先 requestPause()，未完全切换 paused 时又 forcePause()，子动作在 onForcePause() 时立即进入已暂停
TEST(ParallelAction, RequestPauseThenForcePause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestPause();
    EXPECT_EQ(child->state(), Action::State::kPausing);
    EXPECT_EQ(child2->state(), Action::State::kPausing);

    para->forcePause();
    EXPECT_EQ(para->state(), Action::State::kPaused);
    EXPECT_EQ(child->state(), Action::State::kPaused);
    EXPECT_EQ(child2->state(), Action::State::kPaused);

    ExpectCallbacks(cb, false, false, true, true, false);
    ExpectCallbacks(cb2, false, false, true, true, false);
}

//! 先 requestPause()，未完全切换 paused 时又 requestStop()，子动作进入 stopping，最后能正常停止
TEST(ParallelAction, RequestPauseThenRequestStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestPause();
    EXPECT_EQ(child->state(), Action::State::kPausing);
    EXPECT_EQ(child2->state(), Action::State::kPausing);

    para->requestStop();
    EXPECT_EQ(para->state(), Action::State::kStopping);
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    //! 确认停止，容器最终也停止
    child->emitStopConfirm();
    child2->emitStopConfirm();
    EXPECT_EQ(child->state(), Action::State::kStopped);
    EXPECT_EQ(child2->state(), Action::State::kStopped);
    loop->exitLoop(std::chrono::milliseconds(10));
    loop->runLoop();
    EXPECT_EQ(para->state(), Action::State::kStopped);

    ExpectCallbacks(cb, false, true, false, true, false);
    ExpectCallbacks(cb2, false, true, false, true, false);
}

//! 先 requestPause()，未完全切换 paused 时又 forceStop()，子动作进入 stopped
TEST(ParallelAction, RequestPauseThenForceStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestPause();
    EXPECT_EQ(child->state(), Action::State::kPausing);
    EXPECT_EQ(child2->state(), Action::State::kPausing);

    para->forceStop();
    EXPECT_EQ(para->state(), Action::State::kStopped);
    EXPECT_EQ(child->state(), Action::State::kStopped);
    EXPECT_EQ(child2->state(), Action::State::kStopped);

    ExpectCallbacks(cb, true, false, false, true, false);
    ExpectCallbacks(cb2, true, false, false, true, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 forcePause()，期望不响应
TEST(ParallelAction, RequestStopThenForcePause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    para->forcePause();   //! 不响应
    EXPECT_EQ(para->state(), Action::State::kStopping);
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, true, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 requestPause()，期望不响应
TEST(ParallelAction, RequestStopThenRequestPause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    EXPECT_FALSE(para->requestPause());   //! 不响应
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, true, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 resume()，期望不响应
TEST(ParallelAction, RequestStopThenResume) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    EXPECT_FALSE(para->resume());   //! 不响应
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, true, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 start()，期望不响应
TEST(ParallelAction, RequestStopThenStart) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    EXPECT_FALSE(para->start());   //! 不响应
    EXPECT_EQ(para->state(), Action::State::kStopping);
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, true, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 forceStop()，子动作进入 stopped
TEST(ParallelAction, RequestStopThenForceStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *para = new ParallelAction(*loop);
    SetScopeExitAction([para] { delete para; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    para->addChild(child);
    para->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    para->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kRunning);

    para->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kStopping);

    para->forceStop();
    EXPECT_EQ(para->state(), Action::State::kStopped);
    EXPECT_EQ(child->state(), Action::State::kStopped);
    EXPECT_EQ(child2->state(), Action::State::kStopped);

    ExpectCallbacks(cb, true, true, false, false, false);
    ExpectCallbacks(cb2, true, true, false, false, false);
}

}
}
