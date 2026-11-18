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
#include "dummy_action.h"

namespace tbox {
namespace flow {

void DummyAction::onStart() {
    Action::onStart();
    if (start_cb_)
        start_cb_();
}

void DummyAction::onForceStop() {
    if (force_stop_cb_)
        force_stop_cb_();
    Action::onForceStop();
}

void DummyAction::onRequestStop() {
    Action::onRequestStop();
    if (request_stop_cb_)
        request_stop_cb_();
}

void DummyAction::onForcePause() {
    if (force_pause_cb_)
        force_pause_cb_();
    Action::onForcePause();
}

void DummyAction::onRequestPause() {
    Action::onRequestPause();
    if (request_pause_cb_)
        request_pause_cb_();
}

void DummyAction::onResume() {
    Action::onResume();
    if (resume_cb_)
        resume_cb_();
}

void DummyAction::onReset() {
    if (reset_cb_)
        reset_cb_();
    Action::onReset();
}

}
}
