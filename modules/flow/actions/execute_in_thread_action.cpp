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
 * Copyright (c) 2025 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */

#include "execute_in_thread_action.h"

#include <tbox/base/log.h>
#include <tbox/base/lifetime_tag.hpp>
#include <tbox/base/json.hpp>
#include <tbox/util/execute_cmd.h>

namespace tbox {
namespace flow {

ExecuteInThreadAction::ExecuteInThreadAction(event::Loop &loop, eventx::ThreadExecutor &thread_executor)
  : Action(loop, "ExecuteInThread")
  , thread_executor_(thread_executor)
{ }

ExecuteInThreadAction::ExecuteInThreadAction(event::Loop &loop, eventx::ThreadExecutor &thread_executor, Func &&func)
  : Action(loop, "ExecuteInThread")
  , thread_executor_(thread_executor)
  , func_(std::move(func))
{ }

void ExecuteInThreadAction::onStart() {
    Action::onStart();

    if (func_) {
        struct Tmp {
            Func func;
            bool succ;
            Reason reason;
        };
        auto tmp = std::make_shared<Tmp>();
        tmp->func = func_;

        auto ltw = ltt_.get();
        task_token_ = thread_executor_.execute(
            [tmp] {
                tmp->succ = tmp->func(tmp->reason);
            },
            [this, tmp, ltw] {
                if (ltw) {
                    auto s = state();
                    if (s == State::kRunning) {
                        finish(tmp->succ, tmp->reason);
                    } else if (s == State::kStopping) {
                        confirmStopped();
                    } else if (s == State::kPausing) {
                        confirmPaused();
                    } else {
                        LogNotice("action %d:%s[%s] done, but state:%s",
                                  id(), type().c_str(), label().c_str(), ToString(s).c_str());
                    }
                } else {
                    LogWarn("ExecuteInThreadAction object lifetime end");
                }
            }
        );

    } else {
        LogWarn("cmd is empty");
        finish(false);
    }
}

void ExecuteInThreadAction::onForceStop() {
    auto result = thread_executor_.cancel(task_token_);
    if (result != eventx::ThreadExecutor::CancelResult::kExecuting)
        LogWarn("action %d:%s[%s] stop fail", id(), type().c_str(), label().c_str());

    Action::onForceStop();
}

void ExecuteInThreadAction::onRequestStop() {
    Action::onRequestStop();

    auto result = thread_executor_.cancel(task_token_);
    if (result == eventx::ThreadExecutor::CancelResult::kSuccess ||
        result == eventx::ThreadExecutor::CancelResult::kNotFound ||
        result == eventx::ThreadExecutor::CancelResult::kCleanup) {
        confirmStopped();

    } else if (result != eventx::ThreadExecutor::CancelResult::kExecuting) {
        //! do nothing
        LogNotice("action %d:%s[%s] stop fail, it is executing", id(), type().c_str(), label().c_str());
    }
}

void ExecuteInThreadAction::onForcePause() {
    LogWarn("action %d:%s[%s] can't pause", id(), type().c_str(), label().c_str());
    Action::onForcePause();
}

void ExecuteInThreadAction::onRequestPause() {
    Action::onRequestPause();

    auto result = thread_executor_.cancel(task_token_);
    if (result == eventx::ThreadExecutor::CancelResult::kSuccess ||
        result == eventx::ThreadExecutor::CancelResult::kNotFound ||
        result == eventx::ThreadExecutor::CancelResult::kCleanup) {
        confirmPaused();

    } else if (result != eventx::ThreadExecutor::CancelResult::kExecuting) {
        //! do nothing
        LogNotice("action %d:%s[%s] pause fail, it is executing", id(), type().c_str(), label().c_str());
    }
}

void ExecuteInThreadAction::onResume() {
    Action::onResume();
    LogWarn("action %d:%s[%s] can't resume", id(), type().c_str(), label().c_str());
}

void ExecuteInThreadAction::onReset() {
    task_token_.reset();
    Action::onReset();
}

void ExecuteInThreadAction::toJson(Json &js) const {
    Action::toJson(js);

    js["task_token"] = task_token_.id();
}

bool ExecuteInThreadAction::isAllowCancel(Reason &why, Trace &trace) const
{
  auto status = thread_executor_.getTaskStatus(task_token_);
  if (status == eventx::ThreadExecutor::TaskStatus::kExecuting) {
    why = Reason(ACTION_REASON_THREAD_CANT_STOP, "ThreadCantStop");
    trace.emplace_back(id(), type(), label());
    return false;
  }
  return true;
}

bool ExecuteInThreadAction::isAllowPause(Reason &why, Trace &trace) const
{
  return isAllowCancel(why, trace);
}

bool ExecuteInThreadAction::isAllowStop(Reason &why, Trace &trace) const
{
  return isAllowCancel(why, trace);
}

}
}
