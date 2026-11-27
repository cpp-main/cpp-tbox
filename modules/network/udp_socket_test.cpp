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
#include "udp_socket.h"

#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>
#include <tbox/event/timer_event.h>

#include <string>

using namespace tbox;
using namespace tbox::event;
using namespace tbox::network;

TEST(UdpSocket, echo)
{
    Loop *sp_loop = Loop::New();    
    SetScopeExitAction([sp_loop]{ delete sp_loop; });

    UdpSocket udp_client(sp_loop);
    UdpSocket udp_server(sp_loop);

    SockAddr server_addr = SockAddr::FromString("127.0.0.1:40000");
    udp_server.bind(server_addr);
    udp_server.setRecvCallback(
        [&udp_server](const void *data_ptr, size_t data_size, const SockAddr &from_addr) {
            udp_server.send(data_ptr, data_size, from_addr);
        }
    );

    int send_times = 0;
    TimerEvent *sp_timer = sp_loop->newTimerEvent();
    SetScopeExitAction([sp_timer]{ delete sp_timer; });

    sp_timer->initialize(std::chrono::milliseconds(10), Event::Mode::kPersist);
    sp_timer->setCallback(
        [&send_times, &udp_client, server_addr, sp_timer] {
            for (int i = 0; i < 100; ++i)
                udp_client.send("123456789", 10, server_addr);
            ++send_times;
            if (send_times == 100)
                sp_timer->disable();
        }
    );

    int recv_count = 0;
    udp_client.setRecvCallback(
        [&recv_count](const void *data_ptr, size_t data_size, const SockAddr &from_addr) {
            ASSERT_STREQ((const char *)data_ptr, "123456789");
            ++recv_count;
            (void)data_size;
            (void)from_addr;
        }
    );

    sp_loop->runInLoop(
        [sp_loop]{
            sp_loop->exitLoop(std::chrono::seconds(3));
        }
    );

    udp_server.enable();
    udp_client.enable();
    sp_timer->enable();

    sp_loop->runLoop();

    EXPECT_EQ(recv_count, 10000);
}

TEST(UdpSocket, echo_connect)
{
    Loop *sp_loop = Loop::New();    
    SetScopeExitAction([sp_loop]{ delete sp_loop; });

    SockAddr server_addr = SockAddr::FromString("127.0.0.1:40000");

    UdpSocket udp_client(sp_loop);
    UdpSocket udp_server(sp_loop);

    udp_server.bind(server_addr);
    udp_client.connect(server_addr);

    udp_server.setRecvCallback(
        [&udp_server](const void *data_ptr, size_t data_size, const SockAddr &addr) {
            udp_server.send(data_ptr, data_size, addr);
        }
    );

    int send_times = 0;
    TimerEvent *sp_timer = sp_loop->newTimerEvent();
    SetScopeExitAction([sp_timer]{ delete sp_timer; });

    sp_timer->initialize(std::chrono::milliseconds(10), Event::Mode::kPersist);
    sp_timer->setCallback(
        [&send_times, &udp_client, sp_timer] {
            for (int i = 0; i < 100; ++i)
                udp_client.send("123456789", 10);
            ++send_times;
            if (send_times == 100)
                sp_timer->disable();
        }
    );

    int recv_count = 0;
    udp_client.setRecvCallback(
        [&recv_count](const void *data_ptr, size_t data_size, const SockAddr &) {
            ASSERT_STREQ((const char *)data_ptr, "123456789");
            ++recv_count;
            (void)data_size;
        }
    );

    udp_server.enable();
    udp_client.enable();
    sp_timer->enable();

    sp_loop->exitLoop(std::chrono::seconds(3));
    sp_loop->runLoop();

    EXPECT_EQ(recv_count, 10000);
}

TEST(UdpSocket, reuse_address_and_port)
{
    UdpSocket udp_a;
    UdpSocket udp_b;

    ASSERT_TRUE(udp_a.setReuseAddress(true));
    ASSERT_TRUE(udp_a.setReusePort(true));
    ASSERT_TRUE(udp_b.setReuseAddress(true));
    ASSERT_TRUE(udp_b.setReusePort(true));

    SockAddr bind_addr(IPAddress::Any(), 53536);
    EXPECT_TRUE(udp_a.bind(bind_addr));
    EXPECT_TRUE(udp_b.bind(bind_addr));
}

TEST(UdpSocket, multicast_loopback)
{
    Loop *sp_loop = Loop::New();
    SetScopeExitAction([sp_loop]{ delete sp_loop; });

    const IPAddress group = IPAddress::FromString("224.0.0.251");
    const SockAddr bind_addr(IPAddress::Any(), 53535);

    UdpSocket recv_sock(sp_loop);
    recv_sock.setReuseAddress(true);
    recv_sock.setReusePort(true);
    recv_sock.setRecvInfoEnable(true);
    recv_sock.setReadBufferSize(2048);

    if (!recv_sock.bind(bind_addr))
        GTEST_SKIP() << "bind fail";
    if (!recv_sock.joinMulticastGroup(group, "lo"))
        GTEST_SKIP() << "join multicast group on lo fail";
    recv_sock.setMulticastInterface("lo");
    recv_sock.setMulticastLoop(true);

    bool got = false;
    UdpSocket::RecvInfo got_info;
    std::string recv_data;
    recv_sock.setRecvCallbackEx(
        [&](const void *ptr, size_t size, const SockAddr &, const UdpSocket::RecvInfo &info) {
            recv_data.assign(static_cast<const char *>(ptr), size);
            got_info = info;
            got = true;
        }
    );
    recv_sock.enable();

    UdpSocket send_sock;
    send_sock.setMulticastInterface("lo");
    send_sock.setMulticastLoop(true);
    send_sock.send("hello-mdns", 10, SockAddr(group, 53535));

    TimerEvent *sp_timer = sp_loop->newTimerEvent();
    SetScopeExitAction([sp_timer]{ delete sp_timer; });

    int check_times = 0;
    sp_timer->initialize(std::chrono::milliseconds(10), Event::Mode::kPersist);
    sp_timer->setCallback(
        [&] {
            if (got || ++check_times > 100) {
                sp_timer->disable();
                sp_loop->exitLoop();
            }
        }
    );
    sp_timer->enable();

    sp_loop->runLoop();

    recv_sock.disable();

    if (!got)
        GTEST_SKIP() << "loopback multicast is not delivered in this environment";

    EXPECT_EQ(recv_data, "hello-mdns");
    EXPECT_TRUE(got_info.is_multicast);
}
