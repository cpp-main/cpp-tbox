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

#include "sequence_action.h"
#include "function_action.h"
#include "sleep_action.h"
#include "dummy_action.h"

namespace tbox {
namespace flow {

TEST(SequenceAction, FinishIfAnyFail_AllSucc) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return true;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            EXPECT_TRUE(action_run_1);
            action_run_2 = true;
            return true;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_TRUE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAnyFail);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_2);
    EXPECT_EQ(seq_action->index(), 2);
}

TEST(SequenceAction, FinishIfAnyFail_FailHead) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return false;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_2 = true;
            return false;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_FALSE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAnyFail);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_1);
    EXPECT_FALSE(action_run_2);
    EXPECT_EQ(seq_action->index(), 0);
}


TEST(SequenceAction, FinishIfAnyFail_FailTail) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return true;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            EXPECT_TRUE(action_run_1);
            action_run_2 = true;
            return false;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_FALSE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAnyFail);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_2);
    EXPECT_EQ(seq_action->index(), 1);
}

TEST(SequenceAction, TwoSleepAction) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    auto sleep_action_1 = new SleepAction(*loop, std::chrono::milliseconds(300));
    auto sleep_action_2 = new SleepAction(*loop, std::chrono::milliseconds(200));

    seq_action->addChild(sleep_action_1);
    seq_action->addChild(sleep_action_2);
    EXPECT_TRUE(seq_action->isReady());

    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_TRUE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_SLEEP_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Sleep");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );

    auto start_time = std::chrono::steady_clock::now();
    seq_action->start();
    loop->runLoop();

    auto d = std::chrono::steady_clock::now() - start_time;
    EXPECT_GT(d, std::chrono::milliseconds(490));
    EXPECT_LT(d, std::chrono::milliseconds(510));

    EXPECT_EQ(seq_action->index(), 2);
}

TEST(SequenceAction, FinishIfAnySucc_AllFail) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return false;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            EXPECT_TRUE(action_run_1);
            action_run_2 = true;
            return false;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_FALSE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAnySucc);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_2);
    EXPECT_EQ(seq_action->index(), 2);
}

TEST(SequenceAction, FinishIfAnySucc_SuccHead) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return true;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_2 = true;
            return false;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_TRUE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAnySucc);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_1);
    EXPECT_FALSE(action_run_2);
    EXPECT_EQ(seq_action->index(), 0);
}

TEST(SequenceAction, FinishIfAnySucc_SuccTail) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return false;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            EXPECT_TRUE(action_run_1);
            action_run_2 = true;
            return true;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_TRUE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAnySucc);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_2);
    EXPECT_EQ(seq_action->index(), 1);
}

TEST(SequenceAction, FinishIfAllFinish_AllFail) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return false;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            EXPECT_TRUE(action_run_1);
            action_run_2 = true;
            return false;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_FALSE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAllFinish);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_2);
    EXPECT_EQ(seq_action->index(), 2);
}

TEST(SequenceAction, FinishIfAllFinish_AllSucc) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    bool action_run_1 = false;
    bool action_run_2 = false;

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            action_run_1 = true;
            return true;
        }
    ));
    seq_action->addChild(new FunctionAction(*loop,
        [&] {
            EXPECT_TRUE(action_run_1);
            action_run_2 = true;
            return true;
        }
    ));
    EXPECT_TRUE(seq_action->isReady());
    seq_action->setFinishCallback(
        [loop](bool is_succ, const Action::Reason &r, const Action::Trace &t) {
            EXPECT_TRUE(is_succ);
            EXPECT_EQ(r.code, ACTION_REASON_FUNCTION_ACTION);
            EXPECT_EQ(t.size(), 2u);
            EXPECT_EQ(t[0].type, "Function");
            EXPECT_EQ(t[1].type, "Sequence");
            loop->exitLoop();
        }
    );
    seq_action->setMode(SequenceAction::Mode::kAllFinish);
    seq_action->start();

    loop->runLoop();
    EXPECT_TRUE(action_run_2);
    EXPECT_EQ(seq_action->index(), 2);
}

//! 两个子动作，第一个子动作出现了finish与pause
//! 观察第二个子动作有没有正常执行
TEST(SequenceAction, FinishPause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });
    eventx::TimerPool timer_pool(loop);

    SequenceAction seq_action(*loop, SequenceAction::Mode::kAnyFail);

    bool is_dummy_action_run = false;
    bool is_function_action_run = false;
    bool do_resume = false;

    auto dummy_action = new DummyAction(*loop);
    dummy_action->setStartCallback([&] {
        is_dummy_action_run = true;
        timer_pool.doAfter(std::chrono::milliseconds(1), [&] {
            //! 同时发生动作结束与动作暂停的事件
            dummy_action->emitFinish(true);
            seq_action.forcePause();
        });
        timer_pool.doAfter(std::chrono::milliseconds(10), [&] {
            do_resume = true;
            seq_action.resume();
        });
    });

    EXPECT_EQ(seq_action.addChild(dummy_action), 0);
    auto index = seq_action.addChild(new FunctionAction(*loop, [&] { is_function_action_run = true; return true; }));
    EXPECT_EQ(index, 1);
    EXPECT_TRUE(seq_action.isReady());

    bool is_finished = false;
    seq_action.setFinishCallback(
        [&] (bool is_succ, const Action::Reason &, const Action::Trace &) {
            EXPECT_TRUE(is_succ);
            is_finished = true;
        }
    );

    seq_action.start();
    loop->exitLoop(std::chrono::milliseconds(15));
    loop->runLoop();

    EXPECT_TRUE(is_dummy_action_run);
    EXPECT_TRUE(is_function_action_run);
    EXPECT_TRUE(is_finished);
    EXPECT_TRUE(do_resume);
}

TEST(SequenceAction, ProcessForwarding) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    class TestAction : public Action {
      public:
        explicit TestAction(event::Loop &loop) : Action(loop, "Test") { }
        virtual bool isReady() const override { return true; }
        virtual void onStart() override {
            Action::onStart();

            // 上报进度
            auto progress = Json::object();
            progress["step"] = "working";
            progress["value"] = 42;
            process(progress);

            // 完成动作
            finish(true);
        }
    };

    SequenceAction seq_action(*loop);
    auto child_action = new TestAction(*loop);
    seq_action.addChild(child_action);

    bool is_process_callback = false;
    bool is_finish_callback = false;

    seq_action.setProcessCallback(
        [&](const Json &js_process, const Action::Trace &t) {
            EXPECT_EQ(js_process.at("step"), "working");
            EXPECT_EQ(js_process.at("value"), 42);
            ASSERT_EQ(t.size(), 2);  // TestAction -> SequenceAction
            EXPECT_EQ(t[0].type, "Test");
            EXPECT_EQ(t[1].type, "Sequence");
            is_process_callback = true;
        }
    );

    seq_action.setFinishCallback(
        [&](bool is_succ, const Action::Reason &, const Action::Trace &) {
            EXPECT_TRUE(is_succ);
            is_finish_callback = true;
        }
    );

    EXPECT_TRUE(seq_action.isReady());
    seq_action.start();

    loop->exitLoop(std::chrono::milliseconds(10));
    loop->runLoop();

    EXPECT_TRUE(is_process_callback);
    EXPECT_TRUE(is_finish_callback);
}

//! 测试 requestStop()：容器温和停止，等子动作停止后才确认停止
TEST(SequenceAction, RequestStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto seq_action = new SequenceAction(*loop);
    SetScopeExitAction([seq_action] { delete seq_action; });

    auto dummy_action = new DummyAction(*loop);
    seq_action->addChild(dummy_action);

    bool seq_stoped_cb = false;
    bool child_request_stop_cb = false;
    seq_action->setStopedCallback([&] { seq_stoped_cb = true; });
    dummy_action->setRequestStopCallback([&] { child_request_stop_cb = true; });

    EXPECT_TRUE(seq_action->isReady());
    seq_action->start();
    EXPECT_EQ(seq_action->state(), Action::State::kRunning);
    EXPECT_EQ(dummy_action->state(), Action::State::kRunning);

    seq_action->requestStop();

    //! 容器先进入 stoping，等待子动作确认停止
    EXPECT_EQ(seq_action->state(), Action::State::kStopping);
    EXPECT_EQ(dummy_action->state(), Action::State::kStopping);

    dummy_action->emitStopConfirm();

    EXPECT_EQ(seq_action->state(), Action::State::kStopping);
    EXPECT_EQ(dummy_action->state(), Action::State::kStopped);

    EXPECT_TRUE(child_request_stop_cb);
    EXPECT_FALSE(seq_stoped_cb);

    //! 跑一轮 Loop，子动作的 stoped_cb_ 回传，容器确认停止
    loop->exitLoop(std::chrono::milliseconds(10));
    loop->runLoop();

    EXPECT_EQ(seq_action->state(), Action::State::kStopped);
    EXPECT_TRUE(seq_stoped_cb);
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
TEST(SequenceAction, RequestPauseThenResume) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    seq->requestPause();
    EXPECT_EQ(seq->state(), Action::State::kPausing);
    EXPECT_EQ(child->state(), Action::State::kPausing);

    seq->resume();
    EXPECT_EQ(seq->state(), Action::State::kRunning);
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, false, false, true, true);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestPause()，未完全切换 paused 时又 forcePause()，子动作在 onForcePause() 时立即进入已暂停
TEST(SequenceAction, RequestPauseThenForcePause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    seq->requestPause();
    EXPECT_EQ(child->state(), Action::State::kPausing);

    seq->forcePause();
    EXPECT_EQ(seq->state(), Action::State::kPaused);
    EXPECT_EQ(child->state(), Action::State::kPaused);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, false, true, true, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestPause()，未完全切换 paused 时又 requestStop()，子动作进入 stopping，最后能正常停止
TEST(SequenceAction, RequestPauseThenRequestStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestPause();
    EXPECT_EQ(child->state(), Action::State::kPausing);

    seq->requestStop();
    EXPECT_EQ(seq->state(), Action::State::kStopping);
    EXPECT_EQ(child->state(), Action::State::kStopping);

    //! 确认停止，容器最终也停止
    child->emitStopConfirm();
    EXPECT_EQ(child->state(), Action::State::kStopped);
    loop->exitLoop(std::chrono::milliseconds(10));
    loop->runLoop();
    EXPECT_EQ(seq->state(), Action::State::kStopped);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, true, false, true, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestPause()，未完全切换 paused 时又 forceStop()，子动作进入 stopped
TEST(SequenceAction, RequestPauseThenForceStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestPause();
    EXPECT_EQ(child->state(), Action::State::kPausing);

    seq->forceStop();
    EXPECT_EQ(seq->state(), Action::State::kStopped);
    EXPECT_EQ(child->state(), Action::State::kStopped);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, true, false, false, true, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 forcePause()，期望不响应
TEST(SequenceAction, RequestStopThenForcePause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);

    seq->forcePause();   //! 不响应
    EXPECT_EQ(seq->state(), Action::State::kStopping);
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 requestPause()，期望不响应
TEST(SequenceAction, RequestStopThenRequestPause) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);

    EXPECT_FALSE(seq->requestPause());   //! 不响应
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 resume()，期望不响应
TEST(SequenceAction, RequestStopThenResume) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);

    EXPECT_FALSE(seq->resume());   //! 不响应
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 start()，期望不响应
TEST(SequenceAction, RequestStopThenStart) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);

    EXPECT_FALSE(seq->start());   //! 不响应
    EXPECT_EQ(seq->state(), Action::State::kStopping);
    EXPECT_EQ(child->state(), Action::State::kStopping);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, false, true, false, false, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

//! 先 requestStop()，未完全切换 stoped 时又 forceStop()，子动作进入 stopped
TEST(SequenceAction, RequestStopThenForceStop) {
    auto loop = event::Loop::New();
    SetScopeExitAction([loop] { delete loop; });

    auto *seq = new SequenceAction(*loop);
    SetScopeExitAction([seq] { delete seq; });
    auto *child = new DummyAction(*loop);
    auto *child2 = new DummyAction(*loop);
    seq->addChild(child);
    seq->addChild(child2);

    ChildCallbacks cb, cb2;
    WatchChild(child, cb);
    WatchChild(child2, cb2);

    seq->start();
    EXPECT_EQ(child->state(), Action::State::kRunning);

    seq->requestStop();
    EXPECT_EQ(child->state(), Action::State::kStopping);

    seq->forceStop();
    EXPECT_EQ(seq->state(), Action::State::kStopped);
    EXPECT_EQ(child->state(), Action::State::kStopped);
    EXPECT_EQ(child2->state(), Action::State::kIdle);

    ExpectCallbacks(cb, true, true, false, false, false);
    ExpectCallbacks(cb2, false, false, false, false, false);
}

}
}
