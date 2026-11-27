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

cmake_minimum_required(VERSION 3.15)

set(TBOX_MDNS_VERSION_MAJOR 0)
set(TBOX_MDNS_VERSION_MINOR 1)
set(TBOX_MDNS_VERSION_PATCH 0)
set(TBOX_MDNS_VERSION ${TBOX_MDNS_VERSION_MAJOR}.${TBOX_MDNS_VERSION_MINOR}.${TBOX_MDNS_VERSION_PATCH})

add_definitions(-DMODULE_ID="tbox.mdns")

set(TBOX_LIBRARY_NAME tbox_mdns)

set(TBOX_MDNS_HEADERS
    mdns.h
    service_info.h
)

set(TBOX_MDNS_SOURCES
    dns_name.cpp
    dns_record.cpp
    dns_message.cpp
    record_cache.cpp
    query_sender.cpp
    responder.cpp
    browser.cpp
    mdns.cpp
)

set(TBOX_MDNS_TEST_SOURCES
    dns_name_test.cpp
    dns_record_test.cpp
    dns_message_test.cpp
    record_cache_test.cpp
    query_sender_test.cpp
    responder_test.cpp
    browser_test.cpp
    mdns_test.cpp
)

add_library(${TBOX_LIBRARY_NAME} ${TBOX_BUILD_LIB_TYPE} ${TBOX_MDNS_SOURCES})
add_library(tbox::${TBOX_LIBRARY_NAME} ALIAS ${TBOX_LIBRARY_NAME})

set_target_properties(
    ${TBOX_LIBRARY_NAME} PROPERTIES
    VERSION ${TBOX_MDNS_VERSION}
    SOVERSION ${TBOX_MDNS_VERSION_MAJOR}
)

if(${TBOX_ENABLE_TEST})
    add_executable(${TBOX_LIBRARY_NAME}_test ${TBOX_MDNS_TEST_SOURCES})
    target_link_libraries(${TBOX_LIBRARY_NAME}_test
        gmock_main gmock gtest pthread
        ${TBOX_LIBRARY_NAME} tbox_network tbox_eventx tbox_event tbox_util tbox_base rt dl)
    add_test(NAME ${TBOX_LIBRARY_NAME}_test COMMAND ${TBOX_LIBRARY_NAME}_test)
endif()

# install the target and create export-set
install(
    TARGETS ${TBOX_LIBRARY_NAME}
    EXPORT ${TBOX_LIBRARY_NAME}_targets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# install header file
install(
    FILES ${TBOX_MDNS_HEADERS}
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/tbox/mdns
)

# generate and install export file
install(
    EXPORT ${TBOX_LIBRARY_NAME}_targets
    FILE ${TBOX_LIBRARY_NAME}_targets.cmake
    NAMESPACE tbox::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tbox
)