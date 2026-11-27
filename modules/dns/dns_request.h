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
#ifndef TBOX_DNS_DNS_REQUEST_H_20230207
#define TBOX_DNS_DNS_REQUEST_H_20230207

#include <map>
#include <string>
#include <tbox/event/loop.h>
#include <tbox/eventx/timeout_monitor.hpp>
#include <tbox/network/ip_address.h>
#include <tbox/network/udp_socket.h>

#include "types.h"

namespace tbox {
namespace dns {

/// DNS请求（dns 模块内部使用）
///
/// 用于发送DNS请求，支持并行发送多个DNS清求。
/// 查询结果类型统一由 types.h 中的 Result 定义。
class DnsRequest {
  public:
    /// 请求结束回调
    using Callback = std::function<void(const Result &result)>;

    /// 请求ID；0 表示无效
    using ReqId = uint16_t;

  public:
    explicit DnsRequest(event::Loop *wp_loop);
    explicit DnsRequest(event::Loop *wp_loop, const IPAddressVec &dns_ip_vec);
    virtual ~DnsRequest();

  public:
    /// 设置DNS IP地址
    void setDnsIPAddresses(const IPAddressVec &dns_ip_vec);

    /// 向DNS服务器发送查询请求
    /// @return 请求ID；0 表示没有可用的DNS服务器
    ReqId request(const std::string &domain, const Callback &cb);

    /// 取消当前的查询请求
    bool cancel(ReqId req_id);

    /// 检查当前是否处于查询中
    bool isRunning(ReqId req_id) const;

  protected:
    struct Request {
        Callback cb;
        size_t response_count = 0;
    };

    void init();
    void onUdpRecv(const void *data_ptr, size_t data_size, const network::SockAddr &from);
    void onRequestTimeout(ReqId req_id);

    void addRequest(ReqId req_id, const Callback &cb);
    Request* findRequest(ReqId req_id);
    bool deleteRequest(ReqId req_id);

  private:
    network::UdpSocket udp_;
    eventx::TimeoutMonitor<ReqId> timeout_monitor_;

    IPAddressVec dns_ip_vec_;
    ReqId req_id_alloc_ = 0;

    std::map<ReqId, Request> requests_;
};

}
}

#endif //TBOX_DNS_DNS_REQUEST_H_20230207
