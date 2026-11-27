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
# Copyright (c) 2026 Hevake and contributors, all rights reserved.
#
# This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
# Use of this source code is governed by MIT license that can be found
# in the LICENSE file in the root of the source tree. All contributing
# project authors may be found in the CONTRIBUTORS.md file in the root
# of the source tree.
#

PROJECT = mdns
LIB_NAME = mdns
LIB_VERSION_X = 0
LIB_VERSION_Y = 1
LIB_VERSION_Z = 0

HEAD_FILES = \
	mdns.h \
	service_info.h \

CPP_SRC_FILES = \
	dns_name.cpp \
	dns_record.cpp \
	dns_message.cpp \
	record_cache.cpp \
	query_sender.cpp \
	responder.cpp \
	browser.cpp \
	mdns.cpp \

CXXFLAGS := -DMODULE_ID='"tbox.mdns"' $(CXXFLAGS)

TEST_CPP_SRC_FILES = \
	$(CPP_SRC_FILES) \
	dns_name_test.cpp \
	dns_record_test.cpp \
	dns_message_test.cpp \
	record_cache_test.cpp \
	query_sender_test.cpp \
	responder_test.cpp \
	browser_test.cpp \
	mdns_test.cpp \

TEST_LDFLAGS := $(LDFLAGS) -ltbox_network -ltbox_eventx -ltbox_event -ltbox_util -ltbox_base -ldl
ENABLE_SHARED_LIB = no

include $(TOP_DIR)/mk/lib_tbox_common.mk