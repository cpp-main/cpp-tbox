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
#ifndef TBOX_MDNS_DNS_RECORD_H_20261118
#define TBOX_MDNS_DNS_RECORD_H_20261118

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <tbox/network/ip_address.h>

#include "dns_name.h"

namespace tbox {
namespace mdns {

//! DNS 记录类型
enum RRType : uint16_t {
    kRRTypeA   = 1,
    kRRTypePTR = 12,
    kRRTypeTXT = 16,
    kRRTypeSRV = 33,
    kRRTypeAny = 255,
};

//! DNS 类别
enum RRClass : uint16_t {
    kRRClassIn  = 1,
    kRRClassAny = 255,
};

const uint16_t kClassFlagUnicastResponse = 0x8000;   //!< 问题段：希望单播应答（QU）
const uint16_t kClassFlagCacheFlush      = 0x8000;   //!< 记录段：刷新缓存（cache-flush）

struct ResourceRecord {
    DnsName  name;
    uint16_t type = 0;
    uint16_t rclass = 0;    //!< 原始值，可能含最高位标志
    uint32_t ttl = 0;

    //! 按 type 使用的 rdata
    DnsName  target;        //!< PTR / SRV 的目标名
    uint16_t srv_priority = 0;
    uint16_t srv_weight = 0;
    uint16_t srv_port = 0;
    network::IPAddress ip;  //!< A
    std::vector<std::pair<std::string, std::string>> txt;
    std::vector<uint8_t> raw;   //!< 未知类型保留原始 rdata

    bool isFlushCache() const { return (rclass & kClassFlagCacheFlush) != 0; }
    uint16_t cls() const { return rclass & 0x7FFF; }
    void setFlushCache(bool enable) {
        if (enable)
            rclass |= kClassFlagCacheFlush;
        else
            rclass &= 0x7FFF;
    }

    //! SRV / TXT / A 为唯一记录，可用于冲突检测
    bool isUniqueRecord() const {
        return type == kRRTypeSRV || type == kRRTypeTXT || type == kRRTypeA;
    }

    //! 用于缓存去重的 rdata 标识
    std::string rdataKey() const;
};

//! 解析 TXT 的 character-string 序列
bool DecodeTxtRData(const uint8_t *data, size_t size, std::vector<std::pair<std::string, std::string>> &items);
//! 编码 TXT 的 character-string 序列（空列表编码为一个 0 长度串）
void EncodeTxtRData(const std::vector<std::pair<std::string, std::string>> &items, std::vector<uint8_t> &out);

}
}

#endif //TBOX_MDNS_DNS_RECORD_H_20261118
