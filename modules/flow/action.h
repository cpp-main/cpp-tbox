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
#ifndef TBOX_FLOW_FLOW_H_20221001
#define TBOX_FLOW_FLOW_H_20221001

#include <string>
#include <functional>
#include <chrono>
#include <memory>

#include <tbox/base/defines.h>
#include <tbox/base/json_fwd.h>
#include <tbox/event/loop.h>
#include <tbox/util/variables.h>

#include "action_reason.h"

namespace tbox {
namespace flow {

//! 动作类
class Action {
  public:
    explicit Action(event::Loop &loop, const std::string &type);
    virtual ~Action();

    NONCOPYABLE(Action);
    IMMOVABLE(Action);

  public:
    //! 状态
    enum class State {
      kIdle,      //!< 未启动状态
      kRunning,   //!< 正在运行状态
      kPausing,   //!< 暂停中，外部通过 requestPause() 触发
      kPaused,    //!< 暂停状态
      kFinished,  //!< 结束状态，自主通过 finish() 结束
      kStopping,  //!< 停止中，外部通过 requestStop() 触发
      kStopped    //!< 已停止
    };

    //! 结果
    enum class Result {
      kUnsure,    //!< 未知
      kSuccess,   //!< 成功
      kFail,      //!< 失败
    };

    //! 失败或阻塞原因
    struct Reason {
      int code;             //!< 错误码
      std::string message;  //!< 错误说明

      Reason() : code(0) { }
      Reason(int c) : code(c) { }
      Reason(const std::string &m) : message(m) { }
      Reason(int c, const std::string &m) : code(c), message(m) { }

      Reason(const Reason &other);
      Reason& operator = (const Reason &other);
    };

    struct Who {
      int id;
      std::string type;
      std::string label;

      Who() : id(0) { }
      Who(int i, const std::string &t, const std::string &l) : id(i), type(t), label(l) { }
      Who(const Who &other);
      Who& operator = (const Who &other);
    };
    using Trace = std::vector<Who>;

    inline int id() const { return id_; }
    inline const std::string& type() const { return type_; }

    /// 获取当前或之前的状态
    inline State state() const { return state_; }
    inline State last_state() const { return last_state_; }

    /// 获取结果
    inline Result result() const { return result_; }

    /// 是否允许 requestPause()，需要派生类重写
    /// \param why   拒绝原因（输出参数，仅在返回 false 时有效）
    /// \param trace 拒绝路径（输出参数，自叶向根，仅在返回 false 时有效）
    virtual bool isAllowPause(Reason &why, Trace &trace) const;
    /// 是否允许 requestStop()，需要派生类重写
    /// \param why   拒绝原因（输出参数，仅在返回 false 时有效）
    /// \param trace 拒绝路径（输出参数，自叶向根，仅在返回 false 时有效）
    virtual bool isAllowStop(Reason &why, Trace &trace) const;

    /// 是否正在运行
    inline bool isRunning() const { return state_ == State::kRunning; }

    /// 表示已启动，但还没有结束或终止的状态
    inline bool isUnderway() const {
      return state_ != State::kIdle &&
             state_ != State::kStopped &&
             state_ != State::kFinished;
    }

    /// 设置标签，以便调试信息与Graphviz中能标识
    inline void set_label(const std::string &label) { label_ = label; }
    inline const std::string& label() const { return label_; }

    /// 设置结束时回调
    using FinishCallback = std::function<void(bool is_succ, const Reason &why, const Trace &trace)>;
    inline void setFinishCallback(FinishCallback &&cb) { finish_cb_ = std::move(cb); }

    /// 设置已暂停时回调
    using PausedCallback = std::function<void()>;
    inline void setPausedCallback(PausedCallback &&cb) { paused_cb_ = std::move(cb); }

    /// 设置已停止时回调
    using StopedCallback = std::function<void()>;
    inline void setStopedCallback(StopedCallback &&cb) { stoped_cb_ = std::move(cb); }

    /// 设置被阻塞时回调
    using BlockCallback = std::function<void(const Reason &, const Trace &trace)>;
    inline void setBlockCallback(BlockCallback &&cb) { block_cb_ = std::move(cb); }

    /// 设置汇报进度的回调
    using ProcessCallback = std::function<void(const Json &js_process, const Trace &trace)>;
    inline void setProcessCallback(ProcessCallback &&cb) { process_cb_ = std::move(cb); }

    /// 设置状态变更时回调
    using StateChangedCallback = std::function<void(State old_state, State new_state)>;
    inline void setStateChangedCallback(StateChangedCallback &&cb) { state_changed_cb_ = std::move(cb); }

    /// 设置与取消超时
    void setTimeout(std::chrono::milliseconds ms);
    void resetTimeout();

    virtual void toJson(Json &js) const;

    /// 是否已就绪
    virtual bool isReady() const = 0;

    bool start();         //!< 开始
    void forcePause();    //!< 强制暂停（立即暂停）
    bool requestPause();  //!< 请求暂停（温和暂停，等真正暂停后才进入 paused）
                          //!< 返回 true 表示将进入 Pausing 中；返回 false 为无效操作
                          //!< 注意: 必需重写 isAllowPause(Reason&, Trace&)，否则会被拒绝
    bool resume();        //!< 恢复
    void forceStop();     //!< 强制停止（立即停止）
    bool requestStop();   //!< 请求停止（温和停止，等真正停止后才进入 stopped）
                          //!< 返回 true 表示将进入 Stopping 中；返回 false 为无效操作
                          //!< 注意: 务必重写 isAllowStop(Reason&, Trace&)，否则会被拒绝
    void reset();         //!< 重置，将所有的状态恢复到刚构建状态

    bool setParent(Action *parent);

    util::Variables& vars() { return vars_; }

  protected:
    //! 主动暂停动作
    bool block(const Reason &why = Reason(),    //!< 阻塞原因
               const Trace &trace = Trace());   //!< 谁结束的

    //! 主动结束动作
    bool finish(bool is_succ,                   //!< 是否成功
                const Reason &why = Reason(),   //!< 结束原因
                const Trace &trace = Trace());  //!< 谁结束的

    //! 确认已暂停，将状态置为 kPaused
    void confirmPaused();

    //! 确认已停止，将状态置为 kStopped
    void confirmStopped();

    //! 上报进度
    void process(const Json &js_process,        //!< 进度或状态
                 const Trace &trace = Trace()); //!< 谁上报的

    //! 由派生类根据业务需地自行实现
    //! 注意: 不要在派生类中调用
    virtual void onStart();        //! 接受到 start()
    virtual void onForcePause();   //! 接受到 forcePause()
    virtual void onRequestPause(); //! 接受到 requestPause()
    virtual void onBlock(const Reason &why, const Trace &trace);  //! 接收到 block()
    virtual void onResume();       //! 接受到 resume()
    virtual void onForceStop();    //! 接受到 forceStop()
    virtual void onRequestStop();  //! 接受到 requestStop()
    virtual void onReset();        //! 接受到 reset()
    virtual void onFinished(bool is_succ, const Reason &why, const Trace &trace); //! 接受到 finish()
    virtual void onConfirmPaused() { }  //! 当 confirmPaused()
    virtual void onConfirmStopped() { } //! 当 confirmStopped()
    virtual void onFinal() { }     //! 自然 finish(), stop(), confirmStopped()
    virtual void onTimeout();      //! 动作超时

  private:
    void cancelDispatchedCallback();
    void setState(State new_state); //! 设置状态并触发回调

  protected:
    event::Loop &loop_;

  private:
    static int _id_alloc_counter_;

    int id_;
    std::string type_;
    std::string label_;

    FinishCallback  finish_cb_;
    BlockCallback   block_cb_;
    ProcessCallback process_cb_;
    PausedCallback  paused_cb_;
    StopedCallback  stoped_cb_;
    StateChangedCallback state_changed_cb_;

    State state_ = State::kIdle;      //!< 状态
    State last_state_ = State::kIdle; //!< 上次状态
    Result result_ = Result::kUnsure; //!< 运行结果

    event::TimerEvent *timer_ev_ = nullptr;

    //! runNext()的任务号，用于撤消
    event::Loop::RunId finish_cb_run_id_ = 0;
    event::Loop::RunId block_cb_run_id_ = 0;
    event::Loop::RunId paused_cb_run_id_ = 0;
    event::Loop::RunId stoped_cb_run_id_ = 0;

    bool is_base_func_invoked_ = false; //! 是否已调用基类函数
    //! 检查使用者在重写的 onStart(),onForcePause(),onRequestPause(),onResume(),
    //! onForceStop(),onRequestStop(),onFinished() 中是否调用了基类的函数
    //! 如果没有调用，则打警告提示

    Action *parent_ = nullptr;
    util::Variables vars_;
};

//! 枚举转字串
std::string ToString(Action::State state);
std::string ToString(Action::Result result);
std::string ToString(const Action::Reason &reason);
std::string ToString(const Action::Trace &trace);

}
}

#endif //TBOX_FLOW_FLOW_H_20221001
