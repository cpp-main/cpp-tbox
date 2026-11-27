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
#ifndef TBOX_MDNS_MDNS_H_20261118
#define TBOX_MDNS_MDNS_H_20261118

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <tbox/base/cabinet.hpp>
#include <tbox/base/defines.h>
#include <tbox/event/forward.h>

#include "service_info.h"

namespace tbox {
namespace mdns {

/**
 * mDNS / DNS-SD（IPv4）
 *
 * 支持发布本机服务（Responder）与浏览局域网服务（Browser）。
 * 所有接口与回调都在构造时传入的 event::Loop 线程内执行；
 */
class Mdns {
  public:
    using PubToken = cabinet::Token;
    using BwsToken = cabinet::Token;

    using FoundCallback   = std::function<void(BwsToken, const ServiceInstance&)>;
    using LostCallback    = std::function<void(BwsToken, const ServiceInstance&)>;
    using ResolveCallback = std::function<void(bool, const ServiceInstance&)>;

    struct Config {
        std::string hostname;                       //!< 空 = 系统主机名首段
        std::vector<std::string> interfaces;        //!< 空 = 所有 UP|MULTICAST 的非 lo 网卡
        bool check_ttl_255 = true;                  //!< 校验组播报文 TTL 是否为 255
        bool ignore_local_packets = false;          //!< 是否忽略源地址为本机地址的报文（会屏蔽同机其它实例）
        std::chrono::milliseconds tick_interval{250};
        std::chrono::milliseconds query_start_interval{1000};
        std::chrono::milliseconds query_max_interval{60000};
        int  recv_buffer_size = 65535;              //!< 用户态读缓冲
        size_t max_packet_size = 9000;              //!< 发送报文大小上限
        size_t cache_max_keys = 1024;               //!< 记录缓存的键上限
        size_t cache_max_records_per_key = 8;       //!< 记录缓存中同一键的记录数上限
        uint32_t host_record_ttl = 120;             //!< A/SRV
        uint32_t service_record_ttl = 4500;         //!< PTR/TXT
        bool enable_ipv6 = false;                   //!< 预留，一期忽略
    };

  public:
    explicit Mdns(event::Loop *wp_loop);
    ~Mdns();

    NONCOPYABLE(Mdns);

    bool initialize();
    bool initialize(const Config &cfg);
    void cleanup();
    bool isInitialized() const;

    bool setHostname(const std::string &hostname);
    std::string hostname() const;

    //! 发布服务；失败返回空 PubToken
    PubToken publish(const ServiceInfo &info);
    bool updateService(PubToken token, const ServiceInfo &info);
    bool withdrawService(PubToken token);

    //! 浏览服务类型，如 "_http._tcp"
    BwsToken browse(const std::string &type,
                    const FoundCallback &on_found,
                    const LostCallback &on_lost = nullptr,
                    const std::string &domain = "local");
    bool stopBrowse(BwsToken token);

    //! 主动解析某个实例（SRV+TXT+A），带超时
    bool resolve(const std::string &full_name, const ResolveCallback &cb);

  private:
    class Impl;
    Impl *impl_ = nullptr;
};

}
}

#endif //TBOX_MDNS_MDNS_H_20261118
