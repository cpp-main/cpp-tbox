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
#ifndef TBOX_MDNS_SERVICE_INFO_H_20261118
#define TBOX_MDNS_SERVICE_INFO_H_20261118

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <tbox/network/ip_address.h>

namespace tbox {
namespace mdns {

/**
 * 待发布的服务信息
 */
struct ServiceInfo {
    std::string instance;       //!< 实例名（单个 label，UTF-8，最长 63 字节）
    std::string type;           //!< 服务类型，如 "_http._tcp" 或 "_http._tcp.local"
    std::string domain = "local";
    std::string host;           //!< 主机名，空则使用模块默认值；"myhost" 或 "myhost.local"
    uint16_t port = 0;
    std::vector<std::pair<std::string, std::string>> txt;
    std::vector<std::string> subtypes;      //!< 预留，一期未使用
    std::vector<std::string> interfaces;    //!< 预留，空表示使用模块配置
    uint32_t ttl = 0;                        //!< 0 表示使用模块默认 TTL
};

/**
 * 发现到的服务实例
 */
struct ServiceInstance {
    std::string instance;       //!< 实例名（未转义）
    std::string type;           //!< 服务类型，如 "_http._tcp"
    std::string domain;         //!< 域名，如 "local"
    std::string full_name;      //!< 完整名称（转义后的文本形式）
    std::string host;           //!< 目标主机名（完整形式，如 "myhost.local"）
    std::vector<network::IPAddress> addrs;   //!< 目标主机地址（多网卡时可能有多个）
    uint16_t port = 0;
    std::vector<std::pair<std::string, std::string>> txt;
    std::vector<std::string> subtypes;
    std::string if_name;        //!< 来源网卡（预留）
    uint32_t ttl = 0;
};

}
}

#endif //TBOX_MDNS_SERVICE_INFO_H_20261118