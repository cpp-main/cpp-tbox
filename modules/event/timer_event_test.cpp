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
#include <unistd.h>
#include <fcntl.h>

#include "loop.h"
#include "timer_event.h"

namespace tbox {
namespace event {

using namespace std;

const int kAcceptableError = 10;

TEST(TimerEvent, Oneshot)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(10), Event::Mode::kOneshot));
        EXPECT_TRUE(timer_event->enable());

        int run_time = 0;
        timer_event->setCallback([&]() { ++run_time; });

        sp_loop->exitLoop(std::chrono::milliseconds(100));
        sp_loop->runLoop();

        EXPECT_EQ(run_time, 1);
        EXPECT_FALSE(timer_event->isEnabled());

        delete timer_event;
        delete sp_loop;
    }
}

TEST(TimerEvent, Persist)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(10), Event::Mode::kPersist));
        EXPECT_TRUE(timer_event->enable());

        int run_time = 0;
        timer_event->setCallback([&]() { ++run_time; });

        sp_loop->exitLoop(std::chrono::milliseconds(100));
        sp_loop->runLoop();

        EXPECT_EQ(run_time, 10);
        EXPECT_TRUE(timer_event->isEnabled());

        delete timer_event;
        delete sp_loop;
    }
}

TEST(TimerEvent, DisableSelfInCallback)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(10), Event::Mode::kPersist));
        EXPECT_TRUE(timer_event->enable());

        int run_time = 0;
        timer_event->setCallback(
            [&] () {
                timer_event->disable();
                ++run_time;
            }
        );

        sp_loop->exitLoop(std::chrono::milliseconds(100));
        sp_loop->runLoop();

        EXPECT_EQ(run_time, 1); //! 应该只执行一次

        delete timer_event;
        delete sp_loop;
    }
}

TEST(TimerEvent, Precision)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(100), Event::Mode::kPersist));
        EXPECT_TRUE(timer_event->enable());

        int count = 0;
        auto start_time = chrono::steady_clock::now();
        timer_event->setCallback(
            [&] {
                ++count;

                auto d = chrono::steady_clock::now() - start_time;
                EXPECT_GT(d, chrono::milliseconds(count * 100 - kAcceptableError));
                EXPECT_LT(d, chrono::milliseconds(count * 100 + kAcceptableError));

                if (count == 20)
                    sp_loop->exitLoop();
            }
        );
        sp_loop->runLoop();

        delete timer_event;
        delete sp_loop;
    }
}

//! 测试短时间定时器精度（检查 ms 到 us 转换是否正确）
//! 之前的 select 引擎 bug：tv.tv_usec = wait_ms % 1000，缺少 * 1000
//! 导致 1000ms 的定时器实际只等待 1ms
TEST(TimerEvent, ShortIntervalPrecision)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);

        //! 测试 50ms 定时器
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(50), Event::Mode::kOneshot));
        EXPECT_TRUE(timer_event->enable());

        auto start_time = chrono::steady_clock::now();
        timer_event->setCallback([&] { sp_loop->exitLoop(); });

        sp_loop->runLoop();

        auto elapsed = chrono::duration_cast<chrono::milliseconds>(
            chrono::steady_clock::now() - start_time).count();

        //! 如果 ms->us 转换错误（少 1000 倍），50ms 会变成 0.05ms
        //! 正确情况：elapsed 应该在 45-55ms 之间
        //! 错误情况：elapsed 会接近 0ms
        EXPECT_GE(elapsed, 45) << "engine: " << e << ", 50ms timer fired too early, possible us conversion bug";
        EXPECT_LE(elapsed, 55) << "engine: " << e << ", 50ms timer fired too late";

        delete timer_event;
        delete sp_loop;
    }
}

//! 测试更短的定时器间隔
TEST(TimerEvent, VeryShortIntervalPrecision)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);

        //! 测试 10ms 定时器
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(10), Event::Mode::kOneshot));
        EXPECT_TRUE(timer_event->enable());

        auto start_time = chrono::steady_clock::now();
        timer_event->setCallback([&] { sp_loop->exitLoop(); });

        sp_loop->runLoop();

        auto elapsed = chrono::duration_cast<chrono::milliseconds>(
            chrono::steady_clock::now() - start_time).count();

        //! 正确情况：elapsed 应该在 5-15ms 之间
        //! 错误情况（ms->us 少 1000 倍）：elapsed 会接近 0ms
        EXPECT_GE(elapsed, 5) << "engine: " << e << ", 10ms timer fired too early, possible us conversion bug";
        EXPECT_LE(elapsed, 15) << "engine: " << e << ", 10ms timer fired too late";

        delete timer_event;
        delete sp_loop;
    }
}

//! 测试多次触发的累积精度
TEST(TimerEvent, CumulativePrecision)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);

        //! 测试 20ms 定时器触发 10 次
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(20), Event::Mode::kPersist));
        EXPECT_TRUE(timer_event->enable());

        int count = 0;
        auto start_time = chrono::steady_clock::now();
        timer_event->setCallback(
            [&] {
                ++count;
                if (count == 10) {
                    sp_loop->exitLoop();
                }
            }
        );

        sp_loop->runLoop();

        auto elapsed = chrono::duration_cast<chrono::milliseconds>(
            chrono::steady_clock::now() - start_time).count();

        //! 正确情况：总时间应该在 180-220ms 之间
        //! 错误情况（ms->us 少 1000 倍）：总时间会接近 0.2ms
        EXPECT_GE(elapsed, 180) << "engine: " << e << ", 10x20ms timer fired too early, possible us conversion bug";
        EXPECT_LE(elapsed, 220) << "engine: " << e << ", 10x20ms timer fired too late";
        EXPECT_EQ(count, 10);

        delete timer_event;
        delete sp_loop;
    }
}

//! 测试毫秒级别的边界值
TEST(TimerEvent, MillisecondBoundary)
{
    auto engines = Loop::Engines();
    for (auto e : engines) {
        cout << "engine: " << e << endl;
        auto sp_loop = Loop::New(e);

        //! 测试 1ms 定时器 - 最小精度测试
        auto timer_event = sp_loop->newTimerEvent();
        EXPECT_TRUE(timer_event->initialize(chrono::milliseconds(1), Event::Mode::kOneshot));
        EXPECT_TRUE(timer_event->enable());

        auto start_time = chrono::steady_clock::now();
        timer_event->setCallback([&] { sp_loop->exitLoop(); });

        sp_loop->runLoop();

        auto elapsed_us = chrono::duration_cast<chrono::microseconds>(
            chrono::steady_clock::now() - start_time).count();

        //! 正确情况：elapsed 应该 >= 500us (0.5ms)
        //! 错误情况（ms->us 少 1000 倍）：1ms 会变成 1us，几乎立即触发
        EXPECT_GE(elapsed_us, 500) << "engine: " << e << ", 1ms timer fired too early, possible us conversion bug";

        delete timer_event;
        delete sp_loop;
    }
}

}
}
