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
 * Copyright (c) 2024 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */
#ifndef TBOX_FLOW_DUMMY_ACTION_H_20241107
#define TBOX_FLOW_DUMMY_ACTION_H_20241107

#include "../action.h"

namespace tbox {
namespace flow {

//! 木偶动作
//! 其自身不会主动发起结束动作，也不会触发阻塞。
//! 由外部通过调用 emitFinish(), emitBlock(), emitProcess(), emitStopConfirm(), emitPauseConfirm() 来实现
class DummyAction : public Action {
  public:
    explicit DummyAction(event::Loop &loop) : Action(loop, "Dummy") {}

    virtual bool isReady() const { return true; }
    virtual bool isAllowPause(Reason &, Trace &) const { return true; }
    virtual bool isAllowStop(Reason &, Trace &) const { return true; }

    using Callback = std::function<void()>;

    inline void setStartCallback(Callback &&cb) { start_cb_ = std::move(cb); }
    inline void setForceStopCallback(Callback &&cb) { force_stop_cb_ = std::move(cb); }
    inline void setRequestStopCallback(Callback &&cb) { request_stop_cb_ = std::move(cb); }
    inline void setForcePauseCallback(Callback &&cb) { force_pause_cb_ = std::move(cb); }
    inline void setRequestPauseCallback(Callback &&cb) { request_pause_cb_ = std::move(cb); }
    inline void setResumeCallback(Callback &&cb) { resume_cb_ = std::move(cb); }
    inline void setResetCallback(Callback &&cb) { reset_cb_ = std::move(cb); }

    inline void emitFinish(bool is_succ, const Reason &reason = Reason()) { finish(is_succ, reason); }
    inline void emitBlock(const Reason &reason) { block(reason); }
    inline void emitProcess(const Json &js_process) { process(js_process); }
    inline void emitStopConfirm() { confirmStopped(); }
    inline void emitPauseConfirm() { confirmPaused(); }

  protected:
    virtual void onStart() override;
    virtual void onForceStop() override;
    virtual void onRequestStop() override;
    virtual void onForcePause() override;
    virtual void onRequestPause() override;
    virtual void onResume() override;
    virtual void onReset() override;

  private:
    Callback start_cb_;
    Callback force_stop_cb_;
    Callback request_stop_cb_;
    Callback force_pause_cb_;
    Callback request_pause_cb_;
    Callback resume_cb_;
    Callback reset_cb_;
};

}
}

#endif //TBOX_FLOW_DUMMY_ACTION_H_20241107
