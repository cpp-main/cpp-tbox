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
#include "utf8.h"

#include <cstdint>

namespace tbox {
namespace util {
namespace utf8 {

namespace {

inline uint8_t ByteAt(const std::string &str, size_t pos)
{
    return static_cast<uint8_t>(str[pos]);
}

inline bool IsContinuation(uint8_t byte)
{
    return (byte & 0xC0) == 0x80;
}

/// 依据首字节推断字符应有的字节数；非法首字节返回 1
size_t LenByLeadByte(uint8_t lead)
{
    if ((lead & 0x80) == 0x00)
        return 1;
    if ((lead & 0xE0) == 0xC0)
        return 2;
    if ((lead & 0xF0) == 0xE0)
        return 3;
    if ((lead & 0xF8) == 0xF0)
        return 4;
    return 1;
}

uint32_t Decode(const std::string &str, size_t pos, size_t len)
{
    if (len <= 1)
        return ByteAt(str, pos);

    uint32_t ch = ByteAt(str, pos) & (0xFF >> (len + 1));
    for (size_t i = 1; i < len; ++i)
        ch = (ch << 6) | (ByteAt(str, pos + i) & 0x3F);
    return ch;
}

/// 判断是否为全角字符（在终端上占 2 列）
bool IsWideChar(uint32_t ch)
{
    return (ch >= 0x1100 && ch <= 0x115F) ||   // 韩文 Jamo
           (ch >= 0x2E80 && ch <= 0x303E) ||   // 中日韩部首、标点
           (ch >= 0x3041 && ch <= 0x33FF) ||   // 假名、注音、中日韩符号
           (ch >= 0x3400 && ch <= 0x4DBF) ||   // 中日韩扩展 A
           (ch >= 0x4E00 && ch <= 0x9FFF) ||   // 中日韩统一表意文字
           (ch >= 0xA000 && ch <= 0xA4CF) ||   // 彝文
           (ch >= 0xAC00 && ch <= 0xD7A3) ||   // 韩文音节
           (ch >= 0xF900 && ch <= 0xFAFF) ||   // 中日韩兼容表意文字
           (ch >= 0xFE10 && ch <= 0xFE19) ||   // 竖排标点
           (ch >= 0xFE30 && ch <= 0xFE6F) ||   // 中日韩兼容形式
           (ch >= 0xFF00 && ch <= 0xFF60) ||   // 全角字符
           (ch >= 0xFFE0 && ch <= 0xFFE6) ||   // 全角符号
           (ch >= 0x1F300 && ch <= 0x1F64F) || // Emoji
           (ch >= 0x1F900 && ch <= 0x1F9FF) || // Emoji 补充
           (ch >= 0x20000 && ch <= 0x3FFFD);   // 中日韩扩展 B 及以后
}

}

bool IsCharComplete(const std::string &str, size_t pos)
{
    if (pos >= str.size())
        return false;

    const uint8_t lead = ByteAt(str, pos);
    if (lead < 0x80)
        return true;

    const size_t len = LenByLeadByte(lead);
    if (len == 1)   //!< 非法首字节，按单个字节处理
        return true;

    //! 字节数不足，或后续字节不是 UTF-8 后续字节，则尚未接收完整
    if (pos + len > str.size())
        return false;
    for (size_t i = 1; i < len; ++i) {
        if (!IsContinuation(ByteAt(str, pos + i)))
            return false;
    }

    //! 排除过长编码（overlong encoding）
    if (len == 2 && lead < 0xC2)
        return false;
    if (len == 3 && lead == 0xE0 && ByteAt(str, pos + 1) < 0xA0)
        return false;
    if (len == 4 && lead == 0xF0 && ByteAt(str, pos + 1) < 0x90)
        return false;

    return true;
}

size_t CharLen(const std::string &str, size_t pos)
{
    if (pos >= str.size())
        return 1;

    const size_t len = LenByLeadByte(ByteAt(str, pos));
    if (len == 1)
        return 1;

    //! 不完整或非法的字节序列，按单字节处理
    return IsCharComplete(str, pos) ? len : 1;
}

size_t PrevCharPos(const std::string &str, size_t pos)
{
    if (pos == 0 || str.empty())
        return 0;
    if (pos > str.size())
        pos = str.size();

    //! 向前最多回退 3 个字节，寻找 UTF-8 首字节
    size_t prev = pos - 1;
    for (size_t i = 0; i < 3 && prev > 0; ++i) {
        if (!IsContinuation(ByteAt(str, prev)))
            break;
        --prev;
    }

    //! 若找到的字符长度与 pos 不吻合，说明并非完整字符，只回退一个字节
    if (prev + CharLen(str, prev) != pos)
        return pos - 1;

    return prev;
}

int CharWidth(const std::string &str, size_t pos)
{
    if (pos >= str.size())
        return 0;

    const uint8_t lead = ByteAt(str, pos);
    if (lead < 0x20 || lead == 0x7F)
        return 0;

    const size_t len = CharLen(str, pos);
    return IsWideChar(Decode(str, pos, len)) ? 2 : 1;
}

int StrWidth(const std::string &str)
{
    int width = 0;
    size_t pos = 0;
    while (pos < str.size()) {
        width += CharWidth(str, pos);
        pos += CharLen(str, pos);
    }
    return width;
}

}
}
}