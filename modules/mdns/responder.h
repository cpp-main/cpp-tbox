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
#ifndef TBOX_MDNS_RESPONDER_H_20261118
#define TBOX_MDNS_RESPONDER_H_20261118

#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <tbox/base/cabinet.hpp>
#include <tbox/base/defines.h>
#include <tbox/network/ip_address.h>
#include <tbox/network/sockaddr.h>

#include "dns_message.h"
#include "service_info.h"

namespace tbox {
namespace mdns {

/**
 * 服务发布者
 *
 * 负责已发布服务的 probing / announcing / 查询应答 / 冲突改名 / goodbye。
 * 通过 SendCallback 将待发送的报文交给外部（Mdns 门面）序列化与发送，
 * 便于单元测试注入。
 */
class Responder {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using Token = cabinet::Token;

    /**
     * \param unicast  true 表示单播应答，dst 为对端地址；false 表示组播
     * \param if_name  非空表示只在指定网卡上发送
     */
    using SendCallback = std::function<void(const DnsMessage &msg, bool unicast,
                                            const network::SockAddr &dst,
                                            const std::string &if_name)>;

    Responder();
    ~Responder();

    NONCOPYABLE(Responder);

    void setSendCallback(const SendCallback &cb) { send_ = cb; }
    void setLocalAddresses(const std::vector<network::IPAddress> &addrs) { local_addrs_ = addrs; }
    void setDefaultHost(const DnsName &host_fqdn) { default_host_ = host_fqdn; }
    void setTTL(uint32_t host_ttl, uint32_t service_ttl);

    bool publish(const ServiceInfo &info, const DnsName &host_fqdn, TimePoint now, Token &token);
    bool update(Token token, const ServiceInfo &info, const DnsName &host_fqdn, TimePoint now);
    bool withdraw(Token token, TimePoint now);
    bool isValid(Token token) const { return services_.at(token) != nullptr; }
    size_t serviceCount() const { return services_.size(); }

    void tick(TimePoint now);
    void onQuery(const DnsMessage &query, const network::SockAddr &from,
                 const std::string &if_name, TimePoint now);
    void onResponse(const DnsMessage &response, TimePoint now);
    void cleanup();

  private:
    enum class State {
        kProbe,
        kAnnounce,
        kRunning,
        kGone,
    };

    struct Service {
        Token token;
        ServiceInfo info;           //!< 原始配置（instance 保持原名）
        DnsName instance_fqdn;
        DnsName type_fqdn;
        DnsName host_fqdn;
        std::vector<ResourceRecord> records;

        State state = State::kProbe;
        int probes_sent = 0;
        int announces_sent = 0;
        int goodbye_sent = 0;
        int rename_count = 0;
        TimePoint next_action;
    };

    static DnsName MakeTypeFqdn(const ServiceInfo &info);
    static std::vector<std::string> SplitInstanceLabel(const ServiceInfo &info);
    static void RestartProbing(Service &svc, TimePoint now);
    void rebuildRecords(Service &svc);
    void renameInstance(Service &svc, TimePoint now);
    void renameHost(const DnsName &old_host, TimePoint now);

    void sendProbe(const Service &svc);
    void sendAnnounce(const Service &svc, TimePoint now);
    void sendGoodbye(const Service &svc);

    static bool IsRecordSuppressed(const ResourceRecord &rr, const DnsMessage &query);
    bool checkConflicts(const DnsMessage &msg, TimePoint now);

    //! 组播应答限速：同一记录 1 秒内不重复组播（RFC 6762 §6）
    static std::string RecordKey(const ResourceRecord &rr);
    bool isMulticastRateLimited(const ResourceRecord &rr, TimePoint now) const;
    void markMulticastSent(const ResourceRecord &rr, TimePoint now);
    void pruneRateLimit(TimePoint now);

    Service* find(Token token) { return services_.at(token); }

  private:
    SendCallback send_;
    uint32_t host_ttl_ = 120;
    uint32_t service_ttl_ = 4500;
    int host_rename_count_ = 0;     //!< 主机名已改名次数（上限见 kMaxRenameCount）
    DnsName default_host_;
    std::vector<network::IPAddress> local_addrs_;
    std::map<std::string, TimePoint> last_multicast_send_;

    cabinet::Cabinet<Service> services_;
};

}
}

#endif //TBOX_MDNS_RESPONDER_H_20261118
