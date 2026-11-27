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
#include "ip_address.h"
#include <gtest/gtest.h>

using namespace tbox::network;

TEST(IPAddress, And)
{
    IPAddress a = IPAddress::FromString("192.168.11.234");
    IPAddress b = IPAddress::FromString("255.255.255.0");
    IPAddress c = a & b;
    EXPECT_EQ(c.toString(), "192.168.11.0");
}

TEST(IPAddress, Or)
{
    IPAddress a = IPAddress::FromString("192.168.11.234");
    IPAddress b = IPAddress::FromString("0.0.0.255");
    IPAddress c = a | b;
    EXPECT_EQ(c.toString(), "192.168.11.255");
}

TEST(IPAddress, Invert)
{
    IPAddress a = IPAddress::FromString("0.0.0.255");
    IPAddress c = ~a;
    EXPECT_EQ(c.toString(), "255.255.255.0");
}

TEST(IPAddress, CalcBroadcastAddress)
{
    IPAddress ip = IPAddress::FromString("192.168.11.234");
    IPAddress mask = IPAddress::FromString("255.255.255.0");
    IPAddress broadcast = ip | ~mask;
    EXPECT_EQ(broadcast.toString(), "192.168.11.255");
}

TEST(IPAddress, Loop)
{
    EXPECT_EQ(IPAddress::Loop().toString(), "127.0.0.1");
}

TEST(IPAddress, Any)
{
    EXPECT_EQ(IPAddress::Any().toString(), "0.0.0.0");
}

TEST(IPAddress, FromStringNoThrowValid)
{
    const char *valid[] = {
        "0.0.0.0",
        "127.0.0.1",
        "192.168.11.234",
        "255.255.255.255",
    };

    for (auto str : valid) {
        IPAddress address;
        EXPECT_TRUE(IPAddress::FromString(str, address)) << str;
        EXPECT_EQ(address.toString(), str);
    }
}

TEST(IPAddress, FromStringNoThrowInvalid)
{
    const char *invalid[] = {
        "",
        "abc",
        "localhost",
        "1.2.3.4.5",
        "256.1.1.1",
        "1.2.3.4x",
        "::1",
    };

    for (auto str : invalid) {
        IPAddress address = IPAddress::FromString("10.0.0.1");
        EXPECT_FALSE(IPAddress::FromString(str, address)) << str;
        //! 失败时不应修改出参
        EXPECT_EQ(address.toString(), "10.0.0.1") << str;
    }
}

TEST(IPAddress, FromStringConsistency)
{
    const char *cases[] = {
        "0.0.0.0",
        "127.0.0.1",
        "192.168.11.234",
        "255.255.255.255",
        "",
        "abc",
        "localhost",
        "1.2.3.4.5",
        "256.1.1.1",
        "1.2.3.4x",
        "::1",
    };

    //! 两个重载对同一输入应得到一致的成功/失败判定
    for (auto str : cases) {
        IPAddress address;
        const bool ok = IPAddress::FromString(str, address);
        if (ok) {
            EXPECT_NO_THROW({
                IPAddress expected = IPAddress::FromString(str);
                EXPECT_EQ(address, expected);
            }) << str;
        } else {
            EXPECT_THROW(IPAddress::FromString(str), IPAddress::FormatInvalid) << str;
        }
    }
}

TEST(IPAddress, FromStringThrows)
{
    EXPECT_NO_THROW(IPAddress::FromString("192.168.11.234"));
    EXPECT_THROW(IPAddress::FromString("not-an-ip"), IPAddress::FormatInvalid);
}
