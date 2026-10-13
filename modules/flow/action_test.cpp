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
#include <tbox/base/scope_exit.hpp>
#include <tbox/base/json.hpp>
#include "action.h"

namespace tbox {
namespace flow {

TEST(Action, StartFinish) {
  auto loop = event::Loop::New();
  SetScopeExitAction([loop] { delete loop; });

  class TestAction : public Action {
    public:
      explicit TestAction(event::Loop &loop) : Action(loop, "Test") { }
      virtual bool isReady() const override { return true; }
      virtual void onStart() override { finish(true, 100); }
  };

  TestAction action(*loop);

  bool is_callback = false;
  action.setFinishCallback(
    [&, loop] (bool is_succ, const Action::Reason &r, const Action::Trace &t) {
      EXPECT_TRUE(is_succ);

      EXPECT_EQ(r.code, 100);
      ASSERT_EQ(t.size(), 1);
      EXPECT_EQ(t[0].type, "Test");
      is_callback = true;
    }
  );
  action.start();

  loop->exitLoop(std::chrono::milliseconds(10));
  loop->runLoop();

  EXPECT_TRUE(is_callback);
}

TEST(Action, StartBlock) {
  auto loop = event::Loop::New();
  SetScopeExitAction([loop] { delete loop; });

  class TestAction : public Action {
    public:
      explicit TestAction(event::Loop &loop) : Action(loop, "Test") { }
      virtual bool isReady() const override { return true; }
      virtual void onStart() override {
        Action::onStart();
        block(Action::Reason(100, "block_on_start"));
      }
  };

  bool is_block = false;

  TestAction action(*loop);
  action.setBlockCallback(
    [&](const Action::Reason &r, const Action::Trace &t) {
      EXPECT_EQ(r.code, 100);
      EXPECT_EQ(r.message, "block_on_start");
      ASSERT_EQ(t.size(), 1);
      EXPECT_EQ(t[0].type, "Test");
      is_block = true;
    }
  );
  action.start();

  loop->exitLoop(std::chrono::milliseconds(10));
  loop->runLoop();

  EXPECT_TRUE(is_block);
  EXPECT_EQ(action.state(), Action::State::kPaused);

  action.forceStop();
  EXPECT_EQ(action.state(), Action::State::kStopped);
}

TEST(Action, Timeout) {
  auto loop = event::Loop::New();
  SetScopeExitAction([loop] { delete loop; });

  class TestAction : public Action {
    public:
      explicit TestAction(event::Loop &loop) : Action(loop, "Test") { }
      virtual bool isReady() const override { return true; }
  };

  TestAction action(*loop);
  action.setTimeout(std::chrono::milliseconds(50));

  bool is_callback = false;
  std::chrono::steady_clock::time_point ts_start;
  std::chrono::steady_clock::time_point ts_timeout;

  action.setFinishCallback(
    [&, loop] (bool is_succ, const Action::Reason &r, const Action::Trace &t) {
      EXPECT_FALSE(is_succ);
      EXPECT_EQ(r.code, ACTION_REASON_ACTION_TIMEOUT);
      EXPECT_EQ(r.message, "ActionTimeout");
      ASSERT_EQ(t.size(), 1);
      EXPECT_EQ(t[0].type, "Test");

      is_callback = true;
      ts_timeout = std::chrono::steady_clock::now();
      loop->exitLoop();
    }
  );
  action.start();
  ts_start = std::chrono::steady_clock::now();

  loop->runLoop();
  EXPECT_TRUE(is_callback);

  auto cout_50 = std::chrono::duration_cast<std::chrono::milliseconds>(ts_timeout - ts_start).count();
  EXPECT_LE(cout_50, 51);
  EXPECT_GE(cout_50, 49);
}

TEST(Action, Process) {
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
        progress["step"] = "initializing";
        progress["progress"] = 10;
        process(progress);

        // 完成动作
        finish(true);
      }
  };

  TestAction action(*loop);

  bool is_process_callback = false;
  bool is_finish_callback = false;

  action.setProcessCallback(
    [&](const Json &js_process, const Action::Trace &t) {
      EXPECT_EQ(js_process.at("step"), "initializing");
      EXPECT_EQ(js_process.at("progress"), 10);
      ASSERT_EQ(t.size(), 1);
      EXPECT_EQ(t[0].type, "Test");
      is_process_callback = true;
    }
  );

  action.setFinishCallback(
    [&](bool is_succ, const Action::Reason &, const Action::Trace &) {
      EXPECT_TRUE(is_succ);
      is_finish_callback = true;
    }
  );

  action.start();

  loop->exitLoop(std::chrono::milliseconds(10));
  loop->runLoop();

  EXPECT_TRUE(is_process_callback);
  EXPECT_TRUE(is_finish_callback);
}

//! 测试 requestStop()：叶子动作同步确认停止，并通过 stoped_cb_ 通知上层
TEST(Action, RequestStop) {
  auto loop = event::Loop::New();
  SetScopeExitAction([loop] { delete loop; });

  class TestAction : public Action {
    public:
      explicit TestAction(event::Loop &loop) : Action(loop, "Test") { }
      virtual bool isReady() const override { return true; }
      virtual void onStart() override {
        Action::onStart();
        block(Action::Reason(100, "block_on_start"));
      }
      virtual void onRequestStop() override {
        Action::onRequestStop();
        confirmStopped();
      }
  };

  bool is_stoped_cb = false;
  TestAction action(*loop);
  action.setStopedCallback([&] { is_stoped_cb = true; });
  action.start();

  loop->exitLoop(std::chrono::milliseconds(10));
  loop->runLoop();

  EXPECT_EQ(action.state(), Action::State::kPaused);

  action.requestStop();
  EXPECT_EQ(action.state(), Action::State::kStopped);  //! 叶子同步确认停止

  //! stoped_cb_ 经 runNext 延迟派发，需要再跑一轮 Loop
  EXPECT_FALSE(is_stoped_cb);
  loop->exitLoop(std::chrono::milliseconds(10));
  loop->runLoop();
  EXPECT_TRUE(is_stoped_cb);
}

//! 测试 setStateChangedCallback()：状态变更时触发回调
TEST(Action, StateChangedCallback) {
  auto loop = event::Loop::New();
  SetScopeExitAction([loop] { delete loop; });

  class TestAction : public Action {
    public:
      explicit TestAction(event::Loop &loop) : Action(loop, "Test") { }
      virtual bool isReady() const override { return true; }
      virtual void onStart() override {
        Action::onStart();
        finish(true);
      }
  };

  TestAction action(*loop);

  std::vector<std::pair<Action::State, Action::State>> state_changes;
  action.setStateChangedCallback(
    [&](Action::State old_state, Action::State new_state) {
      state_changes.emplace_back(old_state, new_state);
    }
  );

  action.start();

  loop->exitLoop(std::chrono::milliseconds(10));
  loop->runLoop();

  //! 验证状态变更记录
  ASSERT_EQ(state_changes.size(), 2);
  EXPECT_EQ(state_changes[0].first, Action::State::kIdle);
  EXPECT_EQ(state_changes[0].second, Action::State::kRunning);
  EXPECT_EQ(state_changes[1].first, Action::State::kRunning);
  EXPECT_EQ(state_changes[1].second, Action::State::kFinished);
}

}
}
