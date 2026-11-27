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
#include "dns.h"

#include <algorithm>
#include <limits>
#include <sstream>
#include <utility>

#include <tbox/base/cabinet.hpp>
#include <tbox/base/lifetime_tag.hpp>
#include <tbox/base/log.h>
#include <tbox/event/loop.h>
#include <tbox/util/fs.h>
#include <tbox/util/string.h>

#include "dns_cache.h"
#include "dns_request.h"
#include "hosts_table.h"

namespace tbox {
namespace dns {

class Dns::Impl {
  public:
    using Token = Dns::Token;
    using Source = Dns::Source;
    using Callback = Dns::Callback;
    using Config = Dns::Config;

  public:
    explicit Impl(event::Loop *wp_loop);
    ~Impl();

    NONCOPYABLE(Impl);

    bool initialize(const Config &cfg);
    void cleanup();
    bool isInitialized() const { return initialized_; }

    Token query(const std::string &domain, const Callback &cb);
    bool cancel(Token token);

    bool reloadHosts();

    void clearCache();
    size_t cacheSize() const;

  private:
    struct Waiter {
        std::string domain_key;
        uint64_t    seq = 0;       //!< 唯一序号，防止 Token 被复用后误投递
        uint64_t    job_seq = 0;   //!< 0 = 不关联 job
        Callback    cb;
    };

    struct Job {
        uint64_t seq = 0;
        DnsRequest::ReqId upstream_id = 0;
        std::vector<Token> waiters;
    };

    void scheduleDelivery(Token token, const Result &result, Source source);
    void upstreamResult(const std::string &key, uint64_t job_seq, const Result &result);
    uint32_t calcCacheTtl(const Result &result) const;

    static std::string NormalizeDomain(const std::string &domain);
    static IPAddressVec LoadSystemDnsServers();

  private:
    event::Loop *loop_ = nullptr;
    Config cfg_;

    HostsTable *hosts_ = nullptr;
    DnsRequest *request_ = nullptr;
    DnsCache   *cache_ = nullptr;

    std::map<std::string, Job> jobs_;        //!< key = 归一化域名
    cabinet::Cabinet<Waiter> waiters_;       //!< Token -> Waiter
    uint64_t job_seq_alloc_ = 0;
    uint64_t waiter_seq_alloc_ = 0;

    bool initialized_ = false;
    LifetimeTag lifetime_tag_;
};

Dns::Impl::Impl(event::Loop *wp_loop) :
    loop_(wp_loop)
{
}

Dns::Impl::~Impl()
{
    cleanup();
}

bool Dns::Impl::initialize(const Config &cfg)
{
    if (initialized_)
        cleanup();

    cfg_ = cfg;

    if (!cfg_.hosts_file.empty()) {
        hosts_ = new HostsTable;
        if (!hosts_->load(cfg_.hosts_file))
            LogWarn("load hosts file fail: %s", cfg_.hosts_file.c_str());
    }

    if (cfg_.servers.empty())
        cfg_.servers = LoadSystemDnsServers();

    const bool has_hosts = (hosts_ != nullptr && hosts_->size() > 0);
    if (cfg_.servers.empty() && !has_hosts) {
        LogErr("no dns server and no hosts entry");
        CHECK_DELETE_RESET_OBJ(hosts_);
        return false;
    }

    request_ = new DnsRequest(loop_, cfg_.servers);
    cache_ = new DnsCache(cfg_.max_cache_entries);

    initialized_ = true;
    return true;
}

void Dns::Impl::cleanup()
{
    if (request_ != nullptr) {
        for (auto &item : jobs_) {
            if (item.second.upstream_id != 0)
                request_->cancel(item.second.upstream_id);
        }
    }
    jobs_.clear();

    waiters_.foreach([](Waiter *waiter) { CHECK_DELETE_OBJ(waiter); });
    waiters_.clear();

    CHECK_DELETE_RESET_OBJ(cache_);
    CHECK_DELETE_RESET_OBJ(request_);
    CHECK_DELETE_RESET_OBJ(hosts_);

    initialized_ = false;
}

Dns::Token Dns::Impl::query(const std::string &domain, const Callback &cb)
{
    if (!initialized_) {
        LogWarn("dns not initialized");
        return Token();
    }

    if (domain.empty()) {
        LogWarn("domain is empty");
        return Token();
    }

    if (!cb) {
        LogWarn("callback is null");
        return Token();
    }

    const std::string key = NormalizeDomain(domain);
    if (key.empty()) {
        LogWarn("domain is empty after normalization");
        return Token();
    }

    Waiter *waiter = new Waiter;
    waiter->domain_key = key;
    waiter->seq = ++waiter_seq_alloc_;
    waiter->cb = cb;
    const Token token = waiters_.alloc(waiter);

    //! hosts 优先
    if (hosts_ != nullptr) {
        std::vector<network::IPAddress> ips;
        if (hosts_->find(key, ips)) {
            Result result;
            result.status = Result::Status::kSuccess;
            for (const auto &ip : ips) {
                A a;
                a.ttl = 0;
                a.ip = ip;
                result.a_vec.push_back(a);
            }
            scheduleDelivery(token, result, Source::kHosts);
            return token;
        }
    }

    //! 再查缓存
    if (cfg_.enable_cache && cache_ != nullptr) {
        Result cached;
        if (cache_->find(key, DnsCache::Clock::now(), cached)) {
            scheduleDelivery(token, cached, Source::kCache);
            return token;
        }
    }

    //! 已有相同域名的查询在途，直接挂到该 job 上
    auto iter = jobs_.find(key);
    if (iter != jobs_.end()) {
        waiter->job_seq = iter->second.seq;
        iter->second.waiters.push_back(token);
        return token;
    }

    Job job;
    job.seq = ++job_seq_alloc_;
    job.waiters.push_back(token);
    waiter->job_seq = job.seq;

    const uint64_t job_seq = job.seq;
    jobs_.emplace(key, std::move(job));

    LifetimeTag::Watcher watcher = lifetime_tag_;
    DnsRequest::ReqId req_id = request_->request(key,
        [this, watcher, key, job_seq](const Result &result) {
            if (!watcher)
                return;
            upstreamResult(key, job_seq, result);
        });

    if (req_id == 0) {
        LogWarn("fail to send dns request for %s", key.c_str());
        Result result;
        result.status = Result::Status::kFail;
        upstreamResult(key, job_seq, result);
    } else {
        auto job_iter = jobs_.find(key);
        if (job_iter != jobs_.end() && job_iter->second.seq == job_seq)
            job_iter->second.upstream_id = req_id;
    }

    return token;
}

bool Dns::Impl::cancel(Token token)
{
    Waiter *waiter = waiters_.at(token);
    if (waiter == nullptr)
        return false;

    //! 如果请求还在进行中
    if (waiter->job_seq != 0) {
        auto iter = jobs_.find(waiter->domain_key);
        if (iter != jobs_.end() && iter->second.seq == waiter->job_seq) {
            auto &tokens = iter->second.waiters;
            tokens.erase(std::remove(tokens.begin(), tokens.end(), token), tokens.end());
            if (tokens.empty()) {
                if (request_ != nullptr && iter->second.upstream_id != 0)
                    request_->cancel(iter->second.upstream_id);
                jobs_.erase(iter);
            }
        }
    }

    Waiter *released = waiters_.free(token);
    CHECK_DELETE_RESET_OBJ(released);
    return true;
}

bool Dns::Impl::reloadHosts()
{
    if (!initialized_) {
        LogWarn("dns not initialized");
        return false;
    }

    if (cfg_.hosts_file.empty()) {
        LogWarn("hosts file is disabled");
        return false;
    }

    if (hosts_ == nullptr)
        hosts_ = new HostsTable;

    if (!hosts_->load(cfg_.hosts_file)) {
        LogErr("reload hosts file fail: %s", cfg_.hosts_file.c_str());
        return false;
    }

    return true;
}

void Dns::Impl::clearCache()
{
    if (cache_ != nullptr)
        cache_->clear();
}

size_t Dns::Impl::cacheSize() const
{
    return cache_ != nullptr ? cache_->size() : 0;
}

void Dns::Impl::scheduleDelivery(Token token, const Result &result, Source source)
{
    Waiter *scheduled_waiter = waiters_.at(token);
    if (scheduled_waiter == nullptr)
        return;

    const uint64_t waiter_seq = scheduled_waiter->seq;

    LifetimeTag::Watcher watcher = lifetime_tag_;
    loop_->runNext([this, watcher, token, waiter_seq, result, source] {
        if (!watcher)
            return;

        Waiter *waiter = waiters_.at(token);
        if (waiter == nullptr || waiter->seq != waiter_seq)
            return;

        Callback cb = waiter->cb;
        Waiter *released = waiters_.free(token);
        CHECK_DELETE_RESET_OBJ(released);

        if (cb)
            cb(result, source);
    }, "Dns::deliver");
}

void Dns::Impl::upstreamResult(const std::string &key, uint64_t job_seq, const Result &result)
{
    auto iter = jobs_.find(key);
    if (iter == jobs_.end() || iter->second.seq != job_seq)
        return;

    Job job = std::move(iter->second);
    jobs_.erase(iter);

    if (cfg_.enable_cache && cache_ != nullptr) {
        const uint32_t ttl = calcCacheTtl(result);
        if (ttl > 0)
            cache_->store(key, result, ttl, DnsCache::Clock::now());
    }

    for (const auto &token : job.waiters)
        scheduleDelivery(token, result, Source::kDns);
}

uint32_t Dns::Impl::calcCacheTtl(const Result &result) const
{
    if (result.status == Result::Status::kDomainError)
        return cfg_.negative_ttl;

    if (result.status != Result::Status::kSuccess || result.a_vec.empty())
        return 0;

    uint32_t ttl = std::numeric_limits<uint32_t>::max();
    for (const auto &a : result.a_vec)
        ttl = std::min(ttl, a.ttl);
    for (const auto &cname : result.cname_vec)
        ttl = std::min(ttl, cname.ttl);

    if (ttl == std::numeric_limits<uint32_t>::max() || ttl == 0)
        return 0;

    if (ttl < cfg_.min_ttl)
        ttl = cfg_.min_ttl;
    if (ttl > cfg_.max_ttl)
        ttl = cfg_.max_ttl;

    return ttl;
}

std::string Dns::Impl::NormalizeDomain(const std::string &domain)
{
    std::string key = util::string::ToLower(domain);
    while (!key.empty() && key.back() == '.')
        key.pop_back();
    return key;
}

IPAddressVec Dns::Impl::LoadSystemDnsServers()
{
    IPAddressVec servers;

    util::fs::ReadEachLineFromTextFile("/etc/resolv.conf",
        [&](const std::string &line) {
            std::istringstream iss(line);
            std::string keyword;
            std::string addr;
            if (!(iss >> keyword >> addr) || keyword != "nameserver")
                return;

            //! IPAddress 仅支持 IPv4
            if (addr.find(':') != std::string::npos) {
                LogDbg("skip ipv6 nameserver %s", addr.c_str());
                return;
            }

            network::IPAddress ip;
            if (!network::IPAddress::FromString(addr, ip)) {
                LogWarn("invalid nameserver: %s", addr.c_str());
                return;
            }

            if (std::find(servers.begin(), servers.end(), ip) == servers.end())
                servers.push_back(ip);
        });

    return servers;
}

Dns::Dns(event::Loop *wp_loop) :
    impl_(new Impl(wp_loop))
{
}

Dns::~Dns()
{
    CHECK_DELETE_RESET_OBJ(impl_);
}

bool Dns::initialize()
{
    return impl_->initialize(Config());
}

bool Dns::initialize(const Config &cfg)
{
    return impl_->initialize(cfg);
}

void Dns::cleanup()
{
    impl_->cleanup();
}

bool Dns::isInitialized() const
{
    return impl_->isInitialized();
}

Dns::Token Dns::query(const std::string &domain, const Callback &cb)
{
    return impl_->query(domain, cb);
}

bool Dns::cancel(Token token)
{
    return impl_->cancel(token);
}

bool Dns::reloadHosts()
{
    return impl_->reloadHosts();
}

void Dns::clearCache()
{
    impl_->clearCache();
}

size_t Dns::cacheSize() const
{
    return impl_->cacheSize();
}

}
}
