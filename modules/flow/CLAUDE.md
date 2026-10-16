# CLAUDE.md - flow 模块

## 模块定位

`flow` 提供业务流编排能力：层级有限状态机（HFSM）、可组合的动作（Action）、动作执行器（ActionExecutor）、事件发布/订阅，以及 Graphviz 可视化输出。

## 依赖关系

- 上游依赖：`eventx`、`event`、`util`、`base`
- 被依赖：无（独立可选模块）

## 关键组件

| 文件 | 说明 |
|------|------|
| `state_machine.h` | `StateMachine` 多层级有限状态机（`newState`/`addRoute`/`addEvent`，enter/exit 动作、guard/event 函数） |
| `action.h` | `Action` 动作基类（状态 `State`、结果 `Result`、原因 `Reason`，支持进度上报 `process()`；停止/暂停分「请求(requestStop/requestPause)/强制(forceStop/forcePause)」两种模式，可通过 `isAllowPause()`/`isAllowStop()` 控制权限，可配置 `Variables`） |
| `action_executor.h` | `ActionExecutor` 动作执行器（`append()` 按优先级排队执行） |
| `event.h` | `Event` 事件结构（`id` + `extra` 指针） |
| `event_publisher.h` / `event_subscriber.h` | 事件发布/订阅接口 |
| `event_publisher_impl.h` | 事件发布实现 |
| `action_reason.h` | 动作失败/阻塞原因码常量（`ACTION_REASON_*`，1000 以内为框架保留） |
| `to_graphviz.h` | `ToGraphviz()` / `ActionJsonToGraphviz()` / `StateMachineJsonToGraphviz()` 生成 Graphviz 文本 |

### 内置动作 `actions/`

- 流程控制：`sequence_action`、`parallel_action`、`if_else_action`、`if_then_action`、`loop_action`、`loop_if_action`、`repeat_action`、`switch_action`、`random_select_action`
- 基础：`function_action`、`sleep_action`、`dummy_action`、`succ_fail_action`
- 组合/包装：`assemble_action`、`composite_action`、`wrapper_action`
- 扩展：`event_action`、`execute_cmd_action`、`execute_in_thread_action`

## 停止与暂停机制

`Action` 的停止与暂停都区分「请求（request）」与「强制（force）」两种模式：

- **请求**（`requestStop()` / `requestPause()`）：温和操作，先进入过渡态 `kStopping` / `kPausing`，等动作**真正**停止/暂停后（由子类或容器调用受保护的 `confirmStopped()` / `confirmPaused()`）才进入 `kStopped` / `kPaused`，并通过 `setStopedCallback()` / `setPausedCallback()` 通知上层。返回 `bool`：`true` 表示已进入（或已在）过渡态，`false` 为无效操作。
- **强制**（`forceStop()` / `forcePause()`）：立即进入 `kStopped` / `kPaused`，无回调通知。
- 组合动作（`SerialAssembleAction` / `ParallelAction`）会把 request/force 操作传播给子动作，并**等待所有子动作确认后才上报**自身状态；`ParallelAction` 在子动作 `block`/提前结束（`kAnySucc`/`kAnyFail`）时，也会用 `requestPause()`/`requestStop()` 温和地暂停/停止其它子动作，待它们确认后再上报 `block`/`finish`。
- 过渡态下的操作语义：`kPausing` 时收到 `resume()`/`forcePause()` 会恢复/立即暂停；`kPausing` 时收到 `requestStop()`/`forceStop()` 会转入停止流程；`kStopping` 时 `forcePause()`/`requestPause()`/`resume()`/`start()` 均不响应，仅 `forceStop()` 可立即置 `kStopped`。

### 权限控制

`requestStop()` / `requestPause()` 调用前会检查 `isAllowStop()` / `isAllowPause()`：

- **默认行为**：`Action` 基类返回 `false`（不允许被温和暂停/停止），某些关键动作一旦启动就必须执行完成
- **叶子动作**：可重写返回 `true` 以允许被外部温和暂停/停止
- **组合动作**：
  - `SerialAssembleAction`：委托给 `curr_action_->isAllowXxx()`，由当前执行的子动作决定
  - `ParallelAction`：检查所有进行中的子动作，全部允许才返回 `true`
- **强制操作不受限**：`forceStop()` / `forcePause()` 不检查权限，始终可执行

## 注意事项

- `Action` 通过 `toJson()`/`fromJson()` 支持配置化，`to_graphviz` 可将 Action/StateMachine 导出为 Graphviz 图。
- `Action` 支持进度上报机制：子动作调用 `process()` 上报进度，枝干 Action 会自动向上转发，最终通过 `setProcessCallback()` 的回调获取，`Trace` 记录了完整的上报路径。
- `ActionExecutor` 暂不支持 `Action::block()` 功能（源码有 FIXME 注释）。

## 测试

- 测试文件：`state_machine_test.cpp`、`action_test.cpp`、`event_publisher_impl_test.cpp`、`action_executor_test.cpp`、`to_graphviz_test.cpp`，以及 `actions/` 下各动作的 `*_test.cpp`
- 运行：`.build/flow/test`
