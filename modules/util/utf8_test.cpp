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

#include "utf8.h"

using namespace tbox::util::utf8;

TEST(Utf8, CharLen)
{
    EXPECT_EQ(CharLen("abc", 0), 1u);
    EXPECT_EQ(CharLen("a你b", 0), 1u);
    EXPECT_EQ(CharLen("a你b", 1), 3u);
    EXPECT_EQ(CharLen("a你b", 4), 1u);

    EXPECT_EQ(CharLen("你好", 0), 3u);
    EXPECT_EQ(CharLen("你好", 3), 3u);

    EXPECT_EQ(CharLen("é", 0), 2u);   //!< U+00E9
    EXPECT_EQ(CharLen("😀", 0), 4u);  //!< U+1F600

    EXPECT_EQ(CharLen("", 0), 1u);
    EXPECT_EQ(CharLen("你", 3), 1u);              //!< 越界
    EXPECT_EQ(CharLen("\xE4", 0), 1u);            //!< 首字节后无后续字节
    EXPECT_EQ(CharLen("\xE4\x41", 0), 1u);        //!< 后续字节非法
}

TEST(Utf8, IsCharComplete)
{
    EXPECT_TRUE(IsCharComplete("abc", 0));
    EXPECT_TRUE(IsCharComplete("abc", 2));
    EXPECT_FALSE(IsCharComplete("abc", 3));       //!< 越界

    EXPECT_FALSE(IsCharComplete("\xE4", 0));      //!< 只收到首字节
    EXPECT_FALSE(IsCharComplete("\xE4\xBD", 0));  //!< 只收到两个字节
    EXPECT_TRUE(IsCharComplete("你", 0));

    EXPECT_FALSE(IsCharComplete("\xE4\x41", 0));  //!< 后续字节非法
    EXPECT_TRUE(IsCharComplete("😀", 0));
}

TEST(Utf8, PrevCharPos)
{
    EXPECT_EQ(PrevCharPos("abc", 0), 0u);
    EXPECT_EQ(PrevCharPos("abc", 1), 0u);
    EXPECT_EQ(PrevCharPos("abc", 3), 2u);

    EXPECT_EQ(PrevCharPos("你好", 6), 3u);
    EXPECT_EQ(PrevCharPos("你好", 3), 0u);

    EXPECT_EQ(PrevCharPos("a你好", 7), 4u);
    EXPECT_EQ(PrevCharPos("a你好", 4), 1u);
    EXPECT_EQ(PrevCharPos("a你好", 1), 0u);

    EXPECT_EQ(PrevCharPos("", 0), 0u);
    EXPECT_EQ(PrevCharPos("你好", 100), 3u);      //!< 越界时按行尾处理
    EXPECT_EQ(PrevCharPos("\xE4\x41", 2), 1u);    //!< 非法序列只回退一个字节
}

TEST(Utf8, CharWidth)
{
    EXPECT_EQ(CharWidth("abc", 0), 1);
    EXPECT_EQ(CharWidth("a你b", 0), 1);
    EXPECT_EQ(CharWidth("a你b", 1), 2);
    EXPECT_EQ(CharWidth("a你b", 4), 1);

    EXPECT_EQ(CharWidth("你好", 0), 2);
    EXPECT_EQ(CharWidth("é", 0), 1);
    EXPECT_EQ(CharWidth("😀", 0), 2);

    EXPECT_EQ(CharWidth("abc", 3), 0);            //!< 越界
}

TEST(Utf8, StrWidth)
{
    EXPECT_EQ(StrWidth(""), 0);
    EXPECT_EQ(StrWidth("abc"), 3);
    EXPECT_EQ(StrWidth("你好"), 4);
    EXPECT_EQ(StrWidth("a你好b"), 6);
    EXPECT_EQ(StrWidth("é"), 1);
    EXPECT_EQ(StrWidth("😀"), 2);
}