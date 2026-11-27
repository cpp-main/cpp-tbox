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
#include "mdns.h"

#include <net/if.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <set>

#include <tbox/base/log.h>
#include <tbox/base/scope_exit.hpp>
#include <tbox/event/loop.h>
#include <tbox/event/timer_event.h>
#include <tbox/network/ip_address.h>
#include <tbox/network/net_if.h>
#include <tbox/network/sockaddr.h>
#include <tbox/network/udp_socket.h>

#include "browser.h"
#include "dns_message.h"
#include "query_sender.h"
#include "record_cache.h"
#include "responder.h"

namespace tbox {
namespace mdns {

using namespace std::placeholders;

namespace {

const char *kMdnsGroup = "224.0.0.251";
const uint16_t kMdnsPort = 5353;

bool Contains(const std::vector<std::string> &list, const std::string &value)
{
    return std::find(list.begin(), list.end(), value) != list.end();
}

/**
 * 将主机名规范化为可用的 mDNS 主机 label
 *
 * 处理步骤：
 * 1) 只保留第一个 '.' 之前的部分，如 "myhost.example.com" -> "myhost"；
 *    调用方 MakeLocalName() 会在后面拼接 "local"，所以这里不保留多级域名；
 * 2) 仅保留字母、数字、'-' 与 '_'，其余字符（空格、'.'、UTF-8 多字节、
 *    控制字符等）统一替换为 '-'；
 * 3) 结果为空时回退为 "tbox"；
 * 4) 截断到 63 字节，满足单个 DNS label 的长度上限。
 *
 * 用于模块默认主机名（系统主机名 / Config::hostname / setHostname）。
 * 输出始终非空，且只包含单个 label（不含 ".local"）。
 */
std::string SanitizeHostLabel(const std::string &hostname)
{
    std::string name = hostname;
    const auto dot_pos = name.find('.');
    if (dot_pos != std::string::npos)
        name.resize(dot_pos);

    std::string result;
    for (char ch : name) {
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_')
            result.push_back(ch);
        else
            result.push_back('-');
    }

    if (result.empty())
        result = "tbox";
    if (result.size() > 63)
        result.resize(63);

    return result;
}

std::string GetSystemHostname()
{
    char buff[256] = {0};
    if (::gethostname(buff, sizeof(buff)) != 0)
        return "tbox";
    return SanitizeHostLabel(buff);
}

DnsName MakeLocalName(const std::string &label)
{
    return DnsName::Concat(DnsName(std::vector<std::string>{label}),
                           DnsName::FromString("local"));
}

bool Serialize(const DnsMessage &msg, std::vector<uint8_t> &data)
{
    DnsMessageBuilder builder;
    builder.setId(msg.id);
    builder.setResponse(msg.isResponse());
    builder.setAuthoritative(msg.isAuthoritative());

    for (const auto &question : msg.questions)
        builder.addQuestion(question.name, question.type, question.cls(), question.isUnicastResponse());
    for (const auto &rr : msg.answers)
        builder.addAnswer(rr);
    for (const auto &rr : msg.authorities)
        builder.addAuthority(rr);
    for (const auto &rr : msg.additionals)
        builder.addAdditional(rr);

    return builder.build(data);
}

void FillInstanceBase(const DnsName &instance_name, ServiceInstance &info)
{
    info.instance = instance_name.label(0);
    info.full_name = instance_name.toString();

    const size_t count = instance_name.labelCount();
    if (count > 1)
        info.domain = instance_name.label(count - 1);
    if (count > 2)
        info.type = instance_name.prefix(count - 1).toString();
}

}

class Mdns::Impl {
  public:
    explicit Impl(event::Loop *wp_loop);
    ~Impl();

    NONCOPYABLE(Impl);

    bool initialize();
    bool initialize(const Config &cfg);
    void cleanup();
    bool isInitialized() const { return initialized_; }

    bool setHostname(const std::string &hostname);
    std::string hostname() const;

    PubToken publish(const ServiceInfo &info);
    bool updateService(PubToken token, const ServiceInfo &info);
    bool withdrawService(PubToken token);

    BwsToken browse(const std::string &type,
                    const FoundCallback &on_found,
                    const LostCallback &on_lost,
                    const std::string &domain);
    bool stopBrowse(BwsToken token);
    bool resolve(const std::string &full_name, const ResolveCallback &cb);

  private:
    void onUdpRecv(const void *data, size_t size, const network::SockAddr &from,
                   const network::UdpSocket::RecvInfo &info);
    void onTick();

    void onResponse(const DnsMessage &msg);
    //! 判断记录是否与当前 browse/resolve 兴趣相关，避免缓存被无关应答填满
    bool isRecordInteresting(const ResourceRecord &rr);
    void sendMessage(const DnsMessage &msg, bool unicast, const network::SockAddr &dst, const std::string &if_name);
    void sendQueries(const std::vector<QuerySender::QueryId> &queries);

    DnsName makeHostFqdn(const std::string &host) const;
    static DnsName MakeTypeFqdn(const std::string &type, const std::string &domain);
    std::string ifNameOfIndex(int if_index) const;
    bool isLocalAddress(const network::IPAddress &ip) const;

    void checkResolveJobs();
    void notifyBrowsers();
    void cleanupBrowsers();

    void doCleanup(bool from_callback);
    void flushPendingBrowseDeletes();

    template <typename T> void deleteLater(T *ptr) {
        //! 当前仍在 Loop 回调栈内，延后到下一轮事件循环再销毁对象
        wp_loop_->runNext([ptr] { delete ptr; }, "mdns::delete_later");
    }

    /**
     * 回调作用域
     *
     * 在调用用户回调期间记录嵌套深度；深度归零时统一执行
     * 回调内请求的 stopBrowse()/cleanup() 延迟动作，避免在回调栈内
     * 删除正在执行的对象（use-after-free）。
     */
    struct CallbackScope {
        explicit CallbackScope(Impl *impl) : impl_(impl) { ++impl_->callback_depth_; }
        ~CallbackScope();
        Impl *impl_;
    };

  private:
    event::Loop *wp_loop_ = nullptr;
    Config cfg_;
    bool initialized_ = false;

    network::UdpSocket *udp_ = nullptr;
    network::SockAddr multicast_addr_;
    DnsName host_fqdn_;

    std::vector<std::string> if_names_;
    std::vector<network::IPAddress> local_addrs_;
    std::map<std::string, network::IPAddress> if_addresses_;
    std::map<int, std::string> if_index_to_name_;

    event::TimerEvent *sp_tick_ = nullptr;

    RecordCache cache_;
    Responder responder_;
    QuerySender refresh_sender_;
    QuerySender resolve_sender_;

    cabinet::Cabinet<Browser> browsers_;

    struct ResolveJob {
        DnsName instance;
        ResolveCallback callback;
        std::chrono::steady_clock::time_point deadline;
    };
    std::map<std::string, ResolveJob> resolve_jobs_;

    int callback_depth_ = 0;                        //!< 用户回调嵌套深度
    bool cleanup_requested_ = false;                //!< 回调内请求了 cleanup()
    std::vector<BwsToken> pending_browse_deletes_;  //!< 回调内 stopBrowse() 的延迟删除
};

Mdns::Impl::Impl(event::Loop *wp_loop) :
    wp_loop_(wp_loop)
{
    TBOX_ASSERT(wp_loop_ != nullptr);
}

Mdns::Impl::~Impl()
{
    cleanup();
    if (callback_depth_ > 0 || cleanup_requested_ || !pending_browse_deletes_.empty())
        LogErr("Mdns destroyed inside a callback; some resources cannot be released safely");
}

bool Mdns::Impl::initialize()
{
    return initialize(Config());
}

bool Mdns::Impl::initialize(const Config &cfg)
{
    if (initialized_)
        return true;

    //! 说明：initialize() 通常在 runLoop() 之前调用，此时 isInLoopThread() 为 false，
    //! 所以这里不做线程校验；但接口与回调仍要求只在 Loop 线程使用。

    cfg_ = cfg;

    const std::string host_label = SanitizeHostLabel(cfg_.hostname.empty() ? GetSystemHostname() : cfg_.hostname);
    host_fqdn_ = MakeLocalName(host_label);

    //! 选择网卡与本机地址
    if_names_.clear();
    local_addrs_.clear();
    if_addresses_.clear();
    if_index_to_name_.clear();

    std::vector<network::NetIF> net_if_vec;
    network::GetNetIF(net_if_vec);

    for (const auto &net_if : net_if_vec) {
        const bool is_selected = cfg_.interfaces.empty() ?
            ((net_if.flags & IFF_UP) && (net_if.flags & IFF_MULTICAST) && !(net_if.flags & IFF_LOOPBACK)) :
            Contains(cfg_.interfaces, net_if.name);

        if (!is_selected)
            continue;
        if (net_if.ip == network::IPAddress::Any())
            continue;

        if (!Contains(if_names_, net_if.name))
            if_names_.push_back(net_if.name);

        local_addrs_.push_back(net_if.ip);
        if_addresses_[net_if.name] = net_if.ip;
    }

    if (if_names_.empty()) {
        LogWarn("no multicast interface available, fallback to 'lo'");
        std::vector<network::NetIF> lo_vec;
        network::GetNetIF("lo", lo_vec);
        if (!lo_vec.empty()) {
            if_names_.push_back("lo");
            local_addrs_.push_back(lo_vec.front().ip);
        }
    }

    if (if_names_.empty()) {
        LogErr("no available network interface");
        return false;
    }

    for (const auto &name : if_names_) {
        const unsigned int index = ::if_nametoindex(name.c_str());
        if (index != 0)
            if_index_to_name_[static_cast<int>(index)] = name;
    }

    network::IPAddress group;
    if (!network::IPAddress::FromString(kMdnsGroup, group)) {
        LogErr("invalid multicast group '%s'", kMdnsGroup);
        return false;
    }

    multicast_addr_ = network::SockAddr(group, kMdnsPort);

    //! 建立 UDP socket
    auto udp = new network::UdpSocket(wp_loop_);
    ScopeExitActionGuard udp_guard([udp] { delete udp; });

    udp->setReuseAddress(true);
    if (!udp->setReusePort(true))
        LogWarn("SO_REUSEPORT is not available");
    udp->setRecvInfoEnable(true);
    udp->setRecvBufferSize(256 * 1024);
    udp->setReadBufferSize(static_cast<size_t>(cfg_.recv_buffer_size));
    udp->setMulticastTTL(255);
    udp->setMulticastLoop(true);

    if (!udp->bind(network::SockAddr(network::IPAddress::Any(), kMdnsPort))) {
        LogErr("bind udp port %u fail", kMdnsPort);
        return false;
    }

    bool joined = false;
    for (const auto &name : if_names_) {
        if (udp->joinMulticastGroup(group, name))
            joined = true;
        else
            LogWarn("join multicast group on '%s' fail", name.c_str());
    }

    if (!joined) {
        LogErr("join multicast group fail");
        return false;
    }

    udp->setRecvCallbackEx(std::bind(&Mdns::Impl::onUdpRecv, this, _1, _2, _3, _4));
    udp->enable();

    responder_.setLocalAddresses(local_addrs_);
    responder_.setDefaultHost(host_fqdn_);
    responder_.setTTL(cfg_.host_record_ttl, cfg_.service_record_ttl);
    responder_.setSendCallback(std::bind(&Mdns::Impl::sendMessage, this, _1, _2, _3, _4));

    cache_.setLimits(cfg_.cache_max_keys, cfg_.cache_max_records_per_key);

    refresh_sender_.setIntervals(cfg_.query_start_interval, cfg_.query_max_interval);
    resolve_sender_.setIntervals(cfg_.query_start_interval, cfg_.query_max_interval);

    sp_tick_ = wp_loop_->newTimerEvent("mdns::tick");
    sp_tick_->initialize(cfg_.tick_interval, event::Event::Mode::kPersist);
    sp_tick_->setCallback(std::bind(&Mdns::Impl::onTick, this));
    sp_tick_->enable();

    //! 初始化成功，udp_ 的生命期转交给 Impl（由 cleanup() 释放）
    udp_ = udp;
    udp_guard.cancel();

    initialized_ = true;
    return true;
}

void Mdns::Impl::cleanup()
{
    if (callback_depth_ > 0) {
        //! 回调内不能同步销毁 socket / timer / Browser，延迟到回调返回后
        LogWarn("cleanup() requested inside callback, will run after callback");
        cleanup_requested_ = true;
        return;
    }
    doCleanup(false);
}

void Mdns::Impl::doCleanup(bool from_callback)
{
    if (!initialized_)
        return;

    if (sp_tick_ != nullptr) {
        sp_tick_->disable();
        if (from_callback)
            deleteLater(sp_tick_);
        else
            delete sp_tick_;
        sp_tick_ = nullptr;
    }

    //! 此时 initialized_ 仍为 true，保证 goodbye 能正常发送
    responder_.cleanup();
    cleanupBrowsers();
    resolve_jobs_.clear();
    resolve_sender_.clear();
    refresh_sender_.clear();
    cache_.clear();

    initialized_ = false;

    if (udp_ != nullptr) {
        udp_->disable();
        if (from_callback)
            deleteLater(udp_);
        else
            delete udp_;
        udp_ = nullptr;
    }

    if_names_.clear();
    local_addrs_.clear();
    if_addresses_.clear();
    if_index_to_name_.clear();
}

void Mdns::Impl::flushPendingBrowseDeletes()
{
    for (auto token : pending_browse_deletes_) {
        Browser *browser = browsers_.free(token);
        if (browser != nullptr) {
            browser->stop();
            delete browser;
        }
    }
    pending_browse_deletes_.clear();
}

Mdns::Impl::CallbackScope::~CallbackScope()
{
    if (--impl_->callback_depth_ > 0)
        return;

    impl_->flushPendingBrowseDeletes();

    if (impl_->cleanup_requested_) {
        impl_->cleanup_requested_ = false;
        impl_->doCleanup(true);
    }
}

bool Mdns::Impl::setHostname(const std::string &hostname)
{
    const std::string label = SanitizeHostLabel(hostname);
    if (label.empty())
        return false;

    host_fqdn_ = MakeLocalName(label);
    responder_.setDefaultHost(host_fqdn_);
    return true;
}

std::string Mdns::Impl::hostname() const
{
    return host_fqdn_.label(0);
}

DnsName Mdns::Impl::makeHostFqdn(const std::string &host) const
{
    if (host.empty())
        return host_fqdn_;

    DnsName name = DnsName::FromString(host);
    if (name.isNull())
        return DnsName();

    if (name.labelCount() == 1)
        return DnsName::Concat(name, DnsName::FromString("local"));
    return name;
}

DnsName Mdns::Impl::MakeTypeFqdn(const std::string &type, const std::string &domain)
{
    DnsName type_name = DnsName::FromString(type);
    if (type_name.isNull())
        return DnsName();

    if (type_name.labelCount() == 2) {
        DnsName domain_name = DnsName::FromString(domain.empty() ? "local" : domain);
        if (domain_name.isNull())
            return DnsName();
        return DnsName::Concat(type_name, domain_name);
    }

    return type_name;
}

Mdns::PubToken Mdns::Impl::publish(const ServiceInfo &info)
{
    if (!initialized_)
        return PubToken();

    const DnsName host = makeHostFqdn(info.host);
    if (host.isNull()) {
        LogWarn("invalid host '%s'", info.host.c_str());
        return PubToken();
    }

    PubToken token;
    if (!responder_.publish(info, host, std::chrono::steady_clock::now(), token))
        return PubToken();

    return token;
}

bool Mdns::Impl::updateService(PubToken token, const ServiceInfo &info)
{
    if (!initialized_)
        return false;

    const DnsName host = makeHostFqdn(info.host);
    if (host.isNull())
        return false;

    return responder_.update(token, info, host, std::chrono::steady_clock::now());
}

bool Mdns::Impl::withdrawService(PubToken token)
{
    if (!initialized_)
        return false;

    return responder_.withdraw(token, std::chrono::steady_clock::now());
}

Mdns::BwsToken Mdns::Impl::browse(const std::string &type,
                                  const FoundCallback &on_found,
                                  const LostCallback &on_lost,
                                  const std::string &domain)
{
    if (!initialized_)
        return BwsToken();

    const DnsName type_fqdn = MakeTypeFqdn(type, domain);
    if (type_fqdn.isNull()) {
        LogWarn("invalid service type '%s'", type.c_str());
        return BwsToken();
    }

    BwsToken token = browsers_.alloc(nullptr);
    Browser *browser = new Browser(token, type_fqdn, on_found, on_lost, &cache_,
                                   cfg_.query_start_interval, cfg_.query_max_interval);
    browsers_.update(token, browser);
    browser->start(std::chrono::steady_clock::now());
    return token;
}

bool Mdns::Impl::stopBrowse(BwsToken token)
{
    Browser *browser = browsers_.at(token);
    if (browser == nullptr)
        return false;

    if (callback_depth_ > 0) {
        /**
         * 可能正是在该 Browser 的回调中：此时不能 stop()/delete，
         * 因为 reconcile() 可能仍持有 instances_ 内的引用。
         * 统一延迟到回调栈退出、深度归零后再执行。
         */
        pending_browse_deletes_.push_back(token);
        return true;
    }

    browser->stop();
    delete browsers_.free(token);
    return true;
}

bool Mdns::Impl::resolve(const std::string &full_name, const ResolveCallback &cb)
{
    if (!initialized_)
        return false;

    //! 完成任务时会同步触发用户回调，需纳入回调作用域管理
    CallbackScope callback_scope(this);

    DnsName instance_name = DnsName::FromString(full_name);
    if (instance_name.isNull())
        return false;

    const std::string key = instance_name.toCanonical();
    if (resolve_jobs_.find(key) != resolve_jobs_.end())
        return false;

    ResolveJob job;
    job.instance = instance_name;
    job.callback = cb;
    job.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    resolve_jobs_.emplace(key, std::move(job));

    const auto now = std::chrono::steady_clock::now();
    resolve_sender_.add(instance_name, kRRTypeSRV, now);
    resolve_sender_.add(instance_name, kRRTypeTXT, now);

    checkResolveJobs();
    return true;
}

void Mdns::Impl::onUdpRecv(const void *data, size_t size, const network::SockAddr &from,
                           const network::UdpSocket::RecvInfo &info)
{
    if (!initialized_)
        return;

    CallbackScope callback_scope(this);

    network::IPAddress from_ip;
    uint16_t from_port = 0;
    if (!from.get(from_ip, from_port))
        return;

    if (cfg_.ignore_local_packets && isLocalAddress(from_ip))
        return;

    if (cfg_.check_ttl_255 && info.is_multicast && info.ttl != 0 && info.ttl != 255)
        return;

    DnsMessage msg;
    if (!DnsMessageParser::Parse(data, size, msg))
        return;

    if (msg.isResponse()) {
        onResponse(msg);
    } else {
        responder_.onQuery(msg, from, ifNameOfIndex(info.if_index),
                           std::chrono::steady_clock::now());
    }
}

bool Mdns::Impl::isRecordInteresting(const ResourceRecord &rr)
{
    bool interesting = false;
    browsers_.foreach([&](Browser *browser) {
        if (interesting || browser == nullptr || !browser->isRunning())
            return;

        const DnsName &type = browser->typeFqdn();
        if (rr.type == kRRTypePTR) {
            if (rr.name == type &&
                rr.target.isSubDomainOf(type) &&
                rr.target.labelCount() == type.labelCount() + 1)
                interesting = true;
        } else if (rr.type == kRRTypeSRV || rr.type == kRRTypeTXT) {
            if (rr.name.isSubDomainOf(type) &&
                rr.name.labelCount() == type.labelCount() + 1)
                interesting = true;
        }
    });
    if (interesting)
        return true;

    //! resolve() 主动查询的实例记录
    if (rr.type == kRRTypeSRV || rr.type == kRRTypeTXT)
        return resolve_jobs_.find(rr.name.toCanonical()) != resolve_jobs_.end();

    return false;
}

void Mdns::Impl::onResponse(const DnsMessage &msg)
{
    const auto now = std::chrono::steady_clock::now();

    std::vector<ResourceRecord> records = msg.answers;
    records.insert(records.end(), msg.additionals.begin(), msg.additionals.end());

    if (!records.empty()) {
        /**
         * 只缓存与当前 browse/resolve 兴趣相关的记录。
         * 否则局域网内任意主机都能用无关应答把缓存撑大（详见安全审查 V1）。
         */
        std::vector<ResourceRecord> name_records;
        std::vector<ResourceRecord> addr_records;
        std::set<std::string> msg_hosts;    //!< 本响应中 SRV 指向的主机名

        for (const auto &rr : records) {
            if (rr.type == kRRTypeA) {
                addr_records.push_back(rr);
                continue;
            }
            if (!isRecordInteresting(rr))
                continue;

            name_records.push_back(rr);
            if (rr.type == kRRTypeSRV && rr.ttl > 0)
                msg_hosts.insert(rr.target.toCanonical());
        }

        //! A 记录：只接受已缓存或本响应中 SRV 目标主机的地址
        std::vector<ResourceRecord> addrs;
        for (const auto &rr : addr_records) {
            if (!cache_.find(rr.name, kRRTypeSRV).empty() ||
                msg_hosts.find(rr.name.toCanonical()) != msg_hosts.end())
                addrs.push_back(rr);
        }

        //! 先写非 A 记录，再写 A，保证同一响应中的 SRV 先生效
        cache_.onResponse(name_records, now);
        cache_.onResponse(addrs, now);

        //! 只对被接受的记录停止重发，避免无关应答干扰本地查询调度
        for (const auto &rr : name_records) {
            refresh_sender_.remove(rr.name, rr.type);
            resolve_sender_.remove(rr.name, rr.type);
        }
        for (const auto &rr : addrs) {
            refresh_sender_.remove(rr.name, rr.type);
            resolve_sender_.remove(rr.name, rr.type);
        }
    }

    responder_.onResponse(msg, now);
    notifyBrowsers();
    checkResolveJobs();
}

void Mdns::Impl::onTick()
{
    if (!initialized_)
        return;

    CallbackScope callback_scope(this);

    const auto now = std::chrono::steady_clock::now();

    responder_.tick(now);

    std::set<std::pair<DnsName, uint16_t>> expired_keys;

    cache_.tick(now,
        [this](const RecordCache::RefreshRequest &request) {
            refresh_sender_.add(request.name, request.type, std::chrono::steady_clock::now());
        },
        [&expired_keys](const ResourceRecord &rr) {
            expired_keys.insert(std::make_pair(rr.name, rr.type));
        });

    //! 记录已全部过期时，停止为它继续发送刷新查询
    for (const auto &item : expired_keys) {
        if (cache_.find(item.first, item.second).empty())
            refresh_sender_.remove(item.first, item.second);
    }

    //! 先快照再遍历：回调内可能 browse()/stopBrowse()，不能直接遍历 Cabinet
    std::vector<std::pair<BwsToken, Browser*>> browsers;
    browsers_.foreach([&browsers](Browser *browser) {
        if (browser != nullptr)
            browsers.emplace_back(browser->token(), browser);
    });
    for (auto &item : browsers) {
        if (browsers_.at(item.first) != item.second)
            continue;
        item.second->tick(now, std::bind(&Mdns::Impl::sendQueries, this, _1));
    }

    refresh_sender_.tick(now, std::bind(&Mdns::Impl::sendQueries, this, _1));
    resolve_sender_.tick(now, std::bind(&Mdns::Impl::sendQueries, this, _1));

    checkResolveJobs();
}

void Mdns::Impl::notifyBrowsers()
{
    const auto now = std::chrono::steady_clock::now();

    std::vector<std::pair<BwsToken, Browser*>> browsers;
    browsers_.foreach([&browsers](Browser *browser) {
        if (browser != nullptr)
            browsers.emplace_back(browser->token(), browser);
    });
    for (auto &item : browsers) {
        if (browsers_.at(item.first) != item.second)
            continue;
        item.second->reconcile(now);
    }
}

void Mdns::Impl::sendQueries(const std::vector<QuerySender::QueryId> &queries)
{
    DnsMessage msg;
    msg.setResponse(false);

    for (const auto &query : queries)
        msg.addQuestion(query.name, query.type, kRRClassIn, false);

    sendMessage(msg, false, network::SockAddr(), std::string());
}

void Mdns::Impl::sendMessage(const DnsMessage &msg, bool unicast,
                             const network::SockAddr &dst, const std::string &if_name)
{
    if (!initialized_ || udp_ == nullptr)
        return;

    std::vector<uint8_t> data;
    if (!Serialize(msg, data)) {
        LogWarn("serialize mdns message fail");
        return;
    }

    if (data.size() > cfg_.max_packet_size)
        LogWarn("mdns packet size %zu exceeds %zu", data.size(), cfg_.max_packet_size);

    if (data.size() > 60000)
        return;

    if (unicast) {
        udp_->send(data.data(), data.size(), dst);
        return;
    }

    if (!if_name.empty()) {
        auto iter = if_addresses_.find(if_name);
        if (iter != if_addresses_.end())
            udp_->setMulticastInterface(iter->second);
        else
            udp_->setMulticastInterface(if_name);
        udp_->send(data.data(), data.size(), multicast_addr_);
        return;
    }

    for (const auto &name : if_names_) {
        auto iter = if_addresses_.find(name);
        if (iter != if_addresses_.end())
            udp_->setMulticastInterface(iter->second);
        else
            udp_->setMulticastInterface(name);
        udp_->send(data.data(), data.size(), multicast_addr_);
    }
}

std::string Mdns::Impl::ifNameOfIndex(int if_index) const
{
    auto iter = if_index_to_name_.find(if_index);
    if (iter == if_index_to_name_.end())
        return std::string();
    return iter->second;
}

bool Mdns::Impl::isLocalAddress(const network::IPAddress &ip) const
{
    for (const auto &local_ip : local_addrs_) {
        if (local_ip == ip)
            return true;
    }
    return false;
}

void Mdns::Impl::checkResolveJobs()
{
    const auto now = std::chrono::steady_clock::now();

    struct DoneJob {
        DnsName instance;
        DnsName srv_target;
        bool has_srv = false;
        bool ok = false;
        ServiceInstance info;
        Mdns::ResolveCallback callback;
    };
    std::vector<DoneJob> done_jobs;

    for (auto iter = resolve_jobs_.begin(); iter != resolve_jobs_.end(); ) {
        ResolveJob &job = iter->second;

        ServiceInstance info;
        FillInstanceBase(job.instance, info);

        bool is_complete = false;
        bool has_srv = false;
        DnsName srv_target;

        const auto srv_records = cache_.find(job.instance, kRRTypeSRV);
        if (!srv_records.empty()) {
            const auto &srv = srv_records.front();
            has_srv = true;
            srv_target = srv.target;
            info.host = srv.target.toString();
            info.port = srv.srv_port;
            info.ttl = srv.ttl;

            const auto a_records = cache_.find(srv.target, kRRTypeA);
            for (const auto &a_rr : a_records)
                info.addrs.push_back(a_rr.ip);

            const auto txt_records = cache_.find(job.instance, kRRTypeTXT);
            if (!txt_records.empty())
                info.txt = txt_records.front().txt;

            is_complete = !info.addrs.empty();

            if (!is_complete && !resolve_sender_.has(srv.target, kRRTypeA))
                resolve_sender_.add(srv.target, kRRTypeA, now);
        }

        if (is_complete || now >= job.deadline) {
            /**
             * 先把任务从表中移除、把查询任务清掉，再统一回调。
             * 这样即使回调里调用 cleanup()/resolve()，也不会破坏迭代器
             * 与已失效的 job 引用（详见安全审查 V3）。
             */
            DoneJob done;
            done.instance = job.instance;
            done.srv_target = srv_target;
            done.has_srv = has_srv;
            done.ok = is_complete;
            done.info = std::move(info);
            done.callback = job.callback;

            iter = resolve_jobs_.erase(iter);

            resolve_sender_.remove(done.instance, kRRTypeSRV);
            resolve_sender_.remove(done.instance, kRRTypeTXT);
            if (done.has_srv)
                resolve_sender_.remove(done.srv_target, kRRTypeA);

            done_jobs.push_back(std::move(done));
        } else {
            ++iter;
        }
    }

    for (auto &job : done_jobs) {
        if (job.callback)
            job.callback(job.ok, job.info);
    }
}

void Mdns::Impl::cleanupBrowsers()
{
    std::vector<Browser*> browsers;
    browsers_.foreach([&browsers](Browser *browser) { browsers.push_back(browser); });
    for (auto *browser : browsers)
        delete browser;
    browsers_.clear();
    pending_browse_deletes_.clear();
}

Mdns::Mdns(event::Loop *wp_loop) :
    impl_(new Impl(wp_loop))
{ }

Mdns::~Mdns()
{
    delete impl_;
}

bool Mdns::initialize()
{
    return impl_->initialize();
}

bool Mdns::initialize(const Config &cfg)
{
    return impl_->initialize(cfg);
}

void Mdns::cleanup()
{
    impl_->cleanup();
}

bool Mdns::isInitialized() const
{
    return impl_->isInitialized();
}

bool Mdns::setHostname(const std::string &hostname)
{
    return impl_->setHostname(hostname);
}

std::string Mdns::hostname() const
{
    return impl_->hostname();
}

Mdns::PubToken Mdns::publish(const ServiceInfo &info)
{
    return impl_->publish(info);
}

bool Mdns::updateService(PubToken token, const ServiceInfo &info)
{
    return impl_->updateService(token, info);
}

bool Mdns::withdrawService(PubToken token)
{
    return impl_->withdrawService(token);
}

Mdns::BwsToken Mdns::browse(const std::string &type, const FoundCallback &on_found,
                            const LostCallback &on_lost, const std::string &domain)
{
    return impl_->browse(type, on_found, on_lost, domain);
}

bool Mdns::stopBrowse(BwsToken token)
{
    return impl_->stopBrowse(token);
}

bool Mdns::resolve(const std::string &full_name, const ResolveCallback &cb)
{
    return impl_->resolve(full_name, cb);
}

}
}
