#
#     .============.
#    //  M A K E  / \
#   //  C++ DEV  /   \
#  //  E A S Y  /  \/ \
# ++ ----------.  \/\  .
#  \\     \     \ /\  /
#   \\     \     \   /
#    \\     \     \ /
#     -============'
#
# Copyright (c) 2018 Hevake and contributors, all rights reserved.
#
# This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
# Use of this source code is governed by MIT license that can be found
# in the LICENSE file in the root of the source tree. All contributing
# project authors may be found in the CONTRIBUTORS.md file in the root
# of the source tree.
#

# 核心模块
MODULES += base
MODULES += util
MODULES += event
MODULES += eventx
MODULES += log
MODULES += network
MODULES += network_tls    ## 需要 TLS 时取消注释，不需要时注释掉即可，不链接 libssl/libcrypto
MODULES += terminal
MODULES += trace
MODULES += coroutine
MODULES += main
MODULES += run

## 非核心模块，请根据需要选择
MODULES += crypto
MODULES += http
MODULES += websocket
MODULES += mqtt
MODULES += mdns
MODULES += dns
MODULES += flow
MODULES += alarm
MODULES += dbus
MODULES += jsonrpc
MODULES += planner

## 第三方库依赖
THIRDPARTY += nlohmann

## 编译配置
CCFLAGS += -DENABLE_TRACE_RECORDER=1
