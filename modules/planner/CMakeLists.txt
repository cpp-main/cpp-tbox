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

set(TBOX_PLANNER_VERSION_MAJOR 0)
set(TBOX_PLANNER_VERSION_MINOR 0)
set(TBOX_PLANNER_VERSION_PATCH 1)
set(TBOX_PLANNER_VERSION ${TBOX_PLANNER_VERSION_MAJOR}.${TBOX_PLANNER_VERSION_MINOR}.${TBOX_PLANNER_VERSION_PATCH})

add_definitions(-DMODULE_ID="tbox.planner")

set(TBOX_LIBRARY_NAME tbox_planner)

set(TBOX_PLANNER_HEADERS
    astar/action.hpp
    astar/planner.hpp
    astar/problem.hpp
    astar/status.hpp)

set(TBOX_PLANNER_TEST_SOURCES
    astar/planner_test.cpp)

add_library(${TBOX_LIBRARY_NAME} INTERFACE)
add_library(tbox::${TBOX_LIBRARY_NAME} ALIAS ${TBOX_LIBRARY_NAME})

target_compile_features(${TBOX_LIBRARY_NAME} INTERFACE cxx_std_11)
target_include_directories(${TBOX_LIBRARY_NAME} INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/..>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(${TBOX_ENABLE_TEST})
    add_executable(${TBOX_LIBRARY_NAME}_test ${TBOX_PLANNER_TEST_SOURCES})
    target_link_libraries(${TBOX_LIBRARY_NAME}_test gmock_main gmock gtest pthread ${TBOX_LIBRARY_NAME})
    add_test(NAME ${TBOX_LIBRARY_NAME}_test COMMAND ${TBOX_LIBRARY_NAME}_test)
endif()

# install the target and create export-set
install(
    TARGETS ${TBOX_LIBRARY_NAME}
    EXPORT ${TBOX_LIBRARY_NAME}_targets
)

# install header files
install(
    FILES ${TBOX_PLANNER_HEADERS}
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/tbox/planner/astar
)

# generate and install export file
install(
    EXPORT ${TBOX_LIBRARY_NAME}_targets
    FILE ${TBOX_LIBRARY_NAME}_targets.cmake
    NAMESPACE tbox::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tbox
)
