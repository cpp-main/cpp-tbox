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
#include "responder.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

#include <tbox/base/log.h>

namespace tbox {
namespace mdns {

namespace {

const std::chrono::milliseconds kProbeInterval(250);
const std::chrono::milliseconds kAnnounceInterval(1000);
const std::chrono::milliseconds kGoodbyeInterval(250);
const int kMaxProbes = 3;
const int kMaxAnnounces = 2;
const int kMaxGoodbyes = 3;
const int kMaxRenameCount = 10;
const std::chrono::milliseconds kMulticastRateLimit(1000);

bool IsAllDigits(const std::string &str)
{
    if (str.empty())
        return false;
    for (char ch : str) {
        if (!std::isdigit(static_cast<unsigned char>(ch)))
            return false;
    }
    return true;
}

/// 生成 "Name (2)" / "Name (3)" 形式的实例名
std::string MakeRenamedInstance(const std::string &original, int rename_count)
{
    std::string base = original;
    int number = rename_count + 2;

    const auto pos = original.rfind(" (");
    if (pos != std::string::npos && original.back() == ')') {
        const std::string digits = original.substr(pos + 2, original.size() - pos - 3);
        if (IsAllDigits(digits)) {
            base = original.substr(0, pos);
            number = std::max(number, std::atoi(digits.c_str()) + 1);
        }
    }

    std::string name = base + " (" + std::to_string(number) + ")";
    if (name.size() > 63)
        name.resize(63);
    return name;
}

/// 生成 "host-2" 形式的主机名 label
DnsName MakeRenamedHost(const DnsName &old_host)
{
    if (old_host.labelCount() == 0)
        return DnsName();

    std::string label = old_host.label(0);
    int number = 2;

    const auto pos = label.rfind('-');
    if (pos != std::string::npos && pos + 1 < label.size()) {
        const std::string digits = label.substr(pos + 1);
        if (IsAllDigits(digits)) {
            label = label.substr(0, pos);
            number = std::atoi(digits.c_str()) + 1;
        }
    }

    std::string new_label = label + "-" + std::to_string(number);
    if (new_label.size() > 63)
        new_label = new_label.substr(0, 63);

    std::vector<std::string> labels = old_host.labels();
    labels[0] = new_label;
    return DnsName(std::move(labels));
}

}

Responder::Responder()
{ }

Responder::~Responder()
{
    cleanup();
}

void Responder::setTTL(uint32_t host_ttl, uint32_t service_ttl)
{
    if (host_ttl > 0)
        host_ttl_ = host_ttl;
    if (service_ttl > 0)
        service_ttl_ = service_ttl;
}

DnsName Responder::MakeTypeFqdn(const ServiceInfo &info)
{
    DnsName type = DnsName::FromString(info.type);
    if (type.isNull())
        return DnsName();

    if (type.labelCount() == 2) {
        DnsName domain = DnsName::FromString(info.domain.empty() ? "local" : info.domain);
        if (domain.isNull())
            return DnsName();
        return DnsName::Concat(type, domain);
    }

    return type;
}

std::vector<std::string> Responder::SplitInstanceLabel(const ServiceInfo &info)
{
    return std::vector<std::string>{info.instance};
}

void Responder::rebuildRecords(Service &svc)
{
    svc.records.clear();

    const uint32_t host_ttl = svc.info.ttl > 0 ? svc.info.ttl : host_ttl_;
    const uint32_t service_ttl = svc.info.ttl > 0 ? svc.info.ttl : service_ttl_;

    //! PTR：服务类型 → 实例
    {
        ResourceRecord rr;
        rr.name = svc.type_fqdn;
        rr.type = kRRTypePTR;
        rr.rclass = kRRClassIn;
        rr.ttl = service_ttl;
        rr.target = svc.instance_fqdn;
        svc.records.push_back(std::move(rr));
    }

    //! SRV：实例 → 主机 + 端口
    {
        ResourceRecord rr;
        rr.name = svc.instance_fqdn;
        rr.type = kRRTypeSRV;
        rr.rclass = kRRClassIn;
        rr.setFlushCache(true);
        rr.ttl = host_ttl;
        rr.target = svc.host_fqdn;
        rr.srv_priority = 0;
        rr.srv_weight = 0;
        rr.srv_port = svc.info.port;
        svc.records.push_back(std::move(rr));
    }

    //! TXT
    {
        ResourceRecord rr;
        rr.name = svc.instance_fqdn;
        rr.type = kRRTypeTXT;
        rr.rclass = kRRClassIn;
        rr.setFlushCache(true);
        rr.ttl = service_ttl;
        rr.txt = svc.info.txt;
        svc.records.push_back(std::move(rr));
    }

    //! A：主机名 → 每个本机地址
    for (const auto &addr : local_addrs_) {
        ResourceRecord rr;
        rr.name = svc.host_fqdn;
        rr.type = kRRTypeA;
        rr.rclass = kRRClassIn;
        rr.setFlushCache(true);
        rr.ttl = host_ttl;
        rr.ip = addr;
        svc.records.push_back(std::move(rr));
    }
}

void Responder::RestartProbing(Service &svc, TimePoint now)
{
    svc.state = State::kProbe;
    svc.probes_sent = 0;
    svc.announces_sent = 0;
    svc.goodbye_sent = 0;
    svc.next_action = now;
}

bool Responder::publish(const ServiceInfo &info, const DnsName &host_fqdn, TimePoint now, Token &token)
{
    token.reset();

    if (info.instance.empty() || info.instance.size() > 63) {
        LogWarn("invalid instance name '%s'", info.instance.c_str());
        return false;
    }
    if (host_fqdn.isNull()) {
        LogWarn("invalid host name");
        return false;
    }

    Service *svc = new Service;
    svc->info = info;

    svc->type_fqdn = MakeTypeFqdn(info);
    if (svc->type_fqdn.isNull()) {
        LogWarn("invalid service type '%s'", info.type.c_str());
        delete svc;
        return false;
    }
    if (!svc->type_fqdn.isValid()) {
        LogWarn("service type '%s' is too long", info.type.c_str());
        delete svc;
        return false;
    }

    svc->instance_fqdn = DnsName::Concat(DnsName(SplitInstanceLabel(info)), svc->type_fqdn);
    svc->host_fqdn = host_fqdn;
    rebuildRecords(*svc);
    RestartProbing(*svc, now);

    host_rename_count_ = 0;
    token = services_.alloc(svc);
    svc->token = token;
    return true;
}

bool Responder::update(Token token, const ServiceInfo &info, const DnsName &host_fqdn, TimePoint now)
{
    Service *svc = find(token);
    if (svc == nullptr)
        return false;

    Service updated = *svc;
    updated.info = info;
    updated.type_fqdn = MakeTypeFqdn(info);
    if (updated.type_fqdn.isNull() || info.instance.empty() || info.instance.size() > 63)
        return false;

    updated.instance_fqdn = DnsName::Concat(DnsName(SplitInstanceLabel(info)), updated.type_fqdn);
    if (!host_fqdn.isNull())
        updated.host_fqdn = host_fqdn;
    updated.rename_count = 0;
    rebuildRecords(updated);
    RestartProbing(updated, now);

    host_rename_count_ = 0;
    *svc = updated;
    return true;
}

bool Responder::withdraw(Token token, TimePoint now)
{
    Service *svc = find(token);
    if (svc == nullptr)
        return false;

    svc->state = State::kGone;
    svc->goodbye_sent = 0;
    svc->next_action = now;
    return true;
}

void Responder::sendProbe(const Service &svc)
{
    DnsMessage msg;
    msg.setResponse(false);

    msg.addQuestion(svc.instance_fqdn, kRRTypeAny);
    if (svc.host_fqdn != svc.instance_fqdn)
        msg.addQuestion(svc.host_fqdn, kRRTypeAny);

    //! 权限段放置拟发布的记录，供对端进行冲突比对
    for (const auto &rr : svc.records)
        msg.addAuthority(rr);

    if (send_)
        send_(msg, false, network::SockAddr(), std::string());
}

void Responder::sendAnnounce(const Service &svc, TimePoint now)
{
    DnsMessage msg;
    msg.setResponse(true);
    msg.setAuthoritative(true);

    for (const auto &rr : svc.records) {
        msg.addAnswer(rr);
        markMulticastSent(rr, now);
    }

    if (send_)
        send_(msg, false, network::SockAddr(), std::string());
}

void Responder::sendGoodbye(const Service &svc)
{
    DnsMessage msg;
    msg.setResponse(true);
    msg.setAuthoritative(true);

    for (auto rr : svc.records) {
        rr.ttl = 0;
        msg.addAnswer(rr);
    }

    if (send_)
        send_(msg, false, network::SockAddr(), std::string());
}

void Responder::tick(TimePoint now)
{
    pruneRateLimit(now);

    std::vector<Token> to_free;

    services_.foreach([&](Service *svc) {
        if (svc->state == State::kGone) {
            if (now < svc->next_action)
                return;

            sendGoodbye(*svc);
            ++svc->goodbye_sent;
            if (svc->goodbye_sent >= kMaxGoodbyes)
                to_free.push_back(svc->token);
            else
                svc->next_action = now + kGoodbyeInterval;
            return;
        }

        if (now < svc->next_action)
            return;

        switch (svc->state) {
            case State::kProbe:
                sendProbe(*svc);
                ++svc->probes_sent;
                if (svc->probes_sent >= kMaxProbes) {
                    svc->state = State::kAnnounce;
                    svc->announces_sent = 0;
                    svc->next_action = now;
                } else {
                    svc->next_action = now + kProbeInterval;
                }
                break;

            case State::kAnnounce:
                sendAnnounce(*svc, now);
                ++svc->announces_sent;
                if (svc->announces_sent >= kMaxAnnounces) {
                    svc->state = State::kRunning;
                    svc->next_action = now + std::chrono::seconds(service_ttl_ / 2);
                } else {
                    svc->next_action = now + kAnnounceInterval;
                }
                break;

            case State::kRunning:
                sendAnnounce(*svc, now);
                svc->next_action = now + std::chrono::seconds(service_ttl_ / 2);
                break;

            default:
                break;
        }
    });

    for (auto token : to_free)
        delete services_.free(token);
}

bool Responder::checkConflicts(const DnsMessage &msg, TimePoint now)
{
    std::vector<const ResourceRecord*> incoming;
    incoming.reserve(msg.answers.size() + msg.authorities.size() + msg.additionals.size());

    auto add_unique = [&incoming](const std::vector<ResourceRecord> &list) {
        for (const auto &rr : list) {
            if (rr.isUniqueRecord() && rr.ttl > 0)
                incoming.push_back(&rr);
        }
    };
    add_unique(msg.answers);
    add_unique(msg.authorities);
    add_unique(msg.additionals);

    if (incoming.empty())
        return false;

    std::vector<Service*> services;
    services_.foreach([&services](Service *svc) { services.push_back(svc); });

    std::set<std::string> renamed_hosts;
    bool changed = false;

    for (auto *svc : services) {
        /**
         * RFC 6762 §8：冲突探测/改名只发生在 Probe 阶段。
         * 已进入 Announce/Running 后若仍响应任意冲突报文，局域网内
         * 任何人都能通过伪造记录强制本机改名，导致服务不可用（V4）。
         */
        if (svc->state != State::kProbe)
            continue;

        bool handled = false;
        for (const auto *theirs : incoming) {
            const std::string their_key = theirs->rdataKey();

            /**
             * 按 RRset 比较：同一个 (name, type) 允许存在多条记录（如多网卡
             * 产生的多条 A 记录），只有对端 rdata 不在我方集合中才算冲突。
             */
            bool has_same_name_type = false;
            bool has_same_rdata = false;
            std::string max_our_rdata;

            for (const auto &ours : svc->records) {
                if (!ours.isUniqueRecord())
                    continue;
                if (theirs->name != ours.name || theirs->type != ours.type)
                    continue;

                has_same_name_type = true;
                const std::string our_key = ours.rdataKey();
                if (our_key == their_key) {
                    has_same_rdata = true;
                    break;
                }
                if (our_key > max_our_rdata)
                    max_our_rdata = our_key;
            }

            if (!has_same_name_type || has_same_rdata)
                continue;

            //! RFC 6762 §8.2：rdata 字典序较大的一方获胜
            if (max_our_rdata > their_key)
                continue;

            if (theirs->type == kRRTypeA) {
                const std::string host_key = svc->host_fqdn.toCanonical();
                if (renamed_hosts.insert(host_key).second) {
                    LogWarn("host name conflict, rename '%s'", svc->host_fqdn.toString().c_str());
                    renameHost(svc->host_fqdn, now);
                    changed = true;
                }
            } else if (theirs->type == kRRTypeSRV || theirs->type == kRRTypeTXT) {
                LogWarn("service name conflict, rename '%s'", svc->info.instance.c_str());
                renameInstance(*svc, now);
                changed = true;
            }

            handled = true;
            break;
        }

        if (handled)
            continue;
    }

    return changed;
}

void Responder::renameInstance(Service &svc, TimePoint now)
{
    if (svc.rename_count >= kMaxRenameCount) {
        LogErr("too many name conflicts for '%s'", svc.info.instance.c_str());
        return;
    }

    const std::string new_instance = MakeRenamedInstance(svc.info.instance, svc.rename_count);
    ++svc.rename_count;

    svc.instance_fqdn = DnsName::Concat(DnsName(std::vector<std::string>{new_instance}), svc.type_fqdn);
    rebuildRecords(svc);
    RestartProbing(svc, now);
}

void Responder::renameHost(const DnsName &old_host, TimePoint now)
{
    if (host_rename_count_ >= kMaxRenameCount) {
        LogErr("too many host name conflicts, keep '%s'", old_host.toString().c_str());
        return;
    }

    const DnsName new_host = MakeRenamedHost(old_host);
    if (new_host.isNull() || new_host == old_host)
        return;

    ++host_rename_count_;

    services_.foreach([&](Service *svc) {
        if (svc->host_fqdn == old_host) {
            svc->host_fqdn = new_host;
            rebuildRecords(*svc);
            RestartProbing(*svc, now);
        }
    });
}

bool Responder::IsRecordSuppressed(const ResourceRecord &rr, const DnsMessage &query)
{
    for (const auto &known : query.answers) {
        if (known.name == rr.name && known.type == rr.type &&
            known.rdataKey() == rr.rdataKey() && known.ttl >= rr.ttl / 2)
            return true;
    }
    return false;
}

void Responder::onQuery(const DnsMessage &query, const network::SockAddr &from,
                        const std::string &if_name, TimePoint now)
{
    if (query.isResponse())
        return;

    if (!send_) {
        LogWarn("send callback is null");
        return;
    }

    //! 其它设备可能在 probe，先做冲突检测
    checkConflicts(query, now);

    /**
     * 同一条查询报文中的全部问题合并为至多两个应答（组播/单播各一个），
     * 并对 question 与 RR 去重、按记录做 1 秒组播限速。
     * 避免攻击者用重复问题把一条查询放大成 N 条应答（V5）。
     */
    DnsMessage multicast_answer;
    multicast_answer.setResponse(true);
    multicast_answer.setAuthoritative(true);

    DnsMessage unicast_answer;
    unicast_answer.setResponse(true);
    unicast_answer.setAuthoritative(true);

    std::set<std::string> seen_questions;
    std::set<std::string> multicast_keys;
    std::set<std::string> unicast_keys;

    auto add_answer = [](DnsMessage &msg, std::set<std::string> &keys,
                         const ResourceRecord &rr) {
        if (!keys.insert(Responder::RecordKey(rr)).second)
            return;
        msg.addAnswer(rr);
    };

    for (const auto &question : query.questions) {
        if (question.cls() != kRRClassIn && question.cls() != kRRClassAny)
            continue;

        std::string question_key = question.name.toCanonical();
        question_key.push_back(static_cast<char>(question.type >> 8));
        question_key.push_back(static_cast<char>(question.type & 0xFF));
        if (!seen_questions.insert(question_key).second)
            continue;

        const bool unicast = question.isUnicastResponse();
        DnsMessage &answer = unicast ? unicast_answer : multicast_answer;
        std::set<std::string> &keys = unicast ? unicast_keys : multicast_keys;

        services_.foreach([&](Service *svc) {
            if (svc->state != State::kRunning && svc->state != State::kAnnounce)
                return;

            const bool is_ptr_question = (svc->type_fqdn == question.name) &&
                                         (question.type == kRRTypePTR || question.type == kRRTypeAny);
            const bool is_instance_question = (svc->instance_fqdn == question.name) &&
                                              (question.type == kRRTypeSRV ||
                                               question.type == kRRTypeTXT ||
                                               question.type == kRRTypeAny);

            for (const auto &rr : svc->records) {
                if (rr.name != question.name)
                    continue;

                if (question.type != kRRTypeAny && rr.type != question.type)
                    continue;

                if (IsRecordSuppressed(rr, query))
                    continue;
                if (!unicast && isMulticastRateLimited(rr, now))
                    continue;

                add_answer(answer, keys, rr);
            }

            //! 回答 PTR 时附带 SRV/TXT，A 作为 additional
            if (is_ptr_question || is_instance_question) {
                for (const auto &rr : svc->records) {
                    if (rr.type == kRRTypeA) {
                        if (!unicast && isMulticastRateLimited(rr, now))
                            continue;
                        if (!keys.insert(Responder::RecordKey(rr)).second)
                            continue;
                        answer.addAdditional(rr);
                    } else if (is_ptr_question && rr.name == svc->instance_fqdn &&
                               (rr.type == kRRTypeSRV || rr.type == kRRTypeTXT)) {
                        if (IsRecordSuppressed(rr, query))
                            continue;
                        if (!unicast && isMulticastRateLimited(rr, now))
                            continue;
                        add_answer(answer, keys, rr);
                    }
                }
            }
        });
    }

    if (!multicast_answer.answers.empty()) {
        for (const auto &rr : multicast_answer.answers)
            markMulticastSent(rr, now);
        for (const auto &rr : multicast_answer.additionals)
            markMulticastSent(rr, now);
        send_(multicast_answer, false, network::SockAddr(), if_name);
    }

    if (!unicast_answer.answers.empty())
        send_(unicast_answer, true, from, if_name);
}

std::string Responder::RecordKey(const ResourceRecord &rr)
{
    std::string key = rr.name.toCanonical();
    key.push_back(static_cast<char>(rr.type >> 8));
    key.push_back(static_cast<char>(rr.type & 0xFF));
    key += rr.rdataKey();
    return key;
}

bool Responder::isMulticastRateLimited(const ResourceRecord &rr, TimePoint now) const
{
    auto iter = last_multicast_send_.find(RecordKey(rr));
    return iter != last_multicast_send_.end() && now - iter->second < kMulticastRateLimit;
}

void Responder::markMulticastSent(const ResourceRecord &rr, TimePoint now)
{
    last_multicast_send_[RecordKey(rr)] = now;
}

void Responder::pruneRateLimit(TimePoint now)
{
    for (auto iter = last_multicast_send_.begin(); iter != last_multicast_send_.end(); ) {
        if (now - iter->second >= kMulticastRateLimit)
            iter = last_multicast_send_.erase(iter);
        else
            ++iter;
    }
}

void Responder::onResponse(const DnsMessage &response, TimePoint now)
{
    if (!response.isResponse())
        return;
    checkConflicts(response, now);
}

void Responder::cleanup()
{
    std::vector<Service*> services;
    services_.foreach([&services](Service *svc) { services.push_back(svc); });

    //! 尽力发送一次 goodbye
    for (auto *svc : services) {
        if (svc->state != State::kGone)
            sendGoodbye(*svc);
        delete svc;
    }
    services_.clear();
}

}
}
