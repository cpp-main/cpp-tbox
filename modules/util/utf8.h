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
#ifndef TBOX_UTIL_UTF8_H_20261112
#define TBOX_UTIL_UTF8_H_20261112

#include <cstddef>
#include <string>

namespace tbox {
namespace util {
namespace utf8 {

/**
 * 获取 str 中 pos 处字符占用的字节数（1~4）
 *
 * 若 pos 越界或字节序列非法，返回 1，保证调用方至少能前进一个字节。
 */
size_t CharLen(const std::string &str, size_t pos);

/**
 * 获取 pos 之前一个字符的起始字节位置
 *
 * pos 为 0 时返回 0。pos 之前的字节若为非法序列，返回 pos - 1。
 */
size_t PrevCharPos(const std::string &str, size_t pos);

/**
 * 判断 pos 处起始的 UTF-8 字符是否已接收完整
 *
 * 用于处理多字节字符逐字节到达的场景：在最后一个字节到达前不应回显该字符，
 * 否则终端会渲染出乱码。
 */
bool IsCharComplete(const std::string &str, size_t pos);

/**
 * 获取 str 中 pos 处字符在终端上占用的显示列数
 *
 * 中文、日文、韩文等全角字符占 2 列，其它字符占 1 列。
 * 不依赖 locale，从而避免 setlocale() 的影响。
 */
int CharWidth(const std::string &str, size_t pos);

/**
 * 获取整个字符串的显示列数
 */
int StrWidth(const std::string &str);

}
}
}

#endif //TBOX_UTIL_UTF8_H_20261112