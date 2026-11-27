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
 * Copyright (c) 2026 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */
#include "dns_record.h"

#include <sstream>

namespace tbox {
namespace mdns {

bool DecodeTxtRData(const uint8_t *data, size_t size, std::vector<std::pair<std::string, std::string>> &items)
{
    items.clear();
    size_t pos = 0;
    while (pos < size) {
        const uint8_t len = data[pos++];
        if (pos + len > size)
            return false;

        std::string str(reinterpret_cast<const char*>(data + pos), len);
        pos += len;

        if (str.empty())
            continue;

        const auto eq_pos = str.find('=');
        if (eq_pos == std::string::npos)
            items.emplace_back(std::move(str), std::string());
        else
            items.emplace_back(str.substr(0, eq_pos), str.substr(eq_pos + 1));
    }
    return true;
}

void EncodeTxtRData(const std::vector<std::pair<std::string, std::string>> &items, std::vector<uint8_t> &out)
{
    out.clear();

    if (items.empty()) {
        //! RFC 6763: TXT 记录至少包含一个 character-string，空内容用一个 0 长度串表示
        out.push_back(0);
        return;
    }

    for (const auto &item : items) {
        std::string str = item.first;
        if (!item.second.empty()) {
            str.push_back('=');
            str += item.second;
        }

        //! 单个 character-string 最长 255 字节，超长时截断
        if (str.size() > 255)
            str.resize(255);

        out.push_back(static_cast<uint8_t>(str.size()));
        out.insert(out.end(), str.begin(), str.end());
    }
}

std::string ResourceRecord::rdataKey() const
{
    std::ostringstream oss;
    oss << type << ':';

    switch (type) {
        case kRRTypeA:
            oss << ip.toString();
            break;

        case kRRTypePTR:
            oss << target.toCanonical();
            break;

        case kRRTypeSRV:
            oss << target.toCanonical() << ':' << srv_port;
            break;

        case kRRTypeTXT:
            for (const auto &item : txt)
                oss << item.first << '=' << item.second << '\0';
            break;

        default:
            oss.write(reinterpret_cast<const char*>(raw.data()), raw.size());
            break;
    }

    return oss.str();
}

}
}
