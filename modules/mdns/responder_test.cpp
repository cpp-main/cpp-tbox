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
#include <gtest/gtest.h>

#include "responder.h"

using namespace tbox;
using namespace tbox::mdns;

namespace {

struct SentMessage {
    DnsMessage msg;
    bool unicast;
    network::SockAddr dst;
    std::string if_name;
};

class ResponderTester {
  public:
    ResponderTester()
    {
        responder_.setLocalAddresses({network::IPAddress::FromString("192.168.1.10")});
        responder_.setTTL(120, 4500);
        responder_.setSendCallback(
            [this](const DnsMessage &msg, bool unicast,
                   const network::SockAddr &dst, const std::string &if_name) {
                sent.push_back(SentMessage{msg, unicast, dst, if_name});
            }
        );
    }

    static ServiceInfo MakeService()
    {
        ServiceInfo info;
        info.instance = "Dev";
        info.type = "_http._tcp";
        info.domain = "local";
        info.port = 8080;
        info.txt = {{"path", "/"}, {"ver", "1"}};
        return info;
    }

    //! 注意：sent 必须在 responder_ 之前声明，
    //! 这样 responder_ 析构时 sent 仍然有效（析构时会尽力发送 goodbye）
    std::vector<SentMessage> sent;
    Responder responder_;
};

const ResourceRecord* FindRecord(const std::vector<ResourceRecord> &list, uint16_t type)
{
    for (const auto &rr : list) {
        if (rr.type == type)
            return &rr;
    }
    return nullptr;
}

}

TEST(Responder, ProbeAndAnnounce)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));
    ASSERT_TRUE(tester.responder_.isValid(token));

    //! 三次 probe，间隔 250ms
    tester.responder_.tick(t0);
    ASSERT_EQ(tester.sent.size(), 1u);
    EXPECT_FALSE(tester.sent[0].msg.isResponse());
    EXPECT_FALSE(tester.sent[0].unicast);
    ASSERT_EQ(tester.sent[0].msg.questions.size(), 2u);
    EXPECT_NE(FindRecord(tester.sent[0].msg.authorities, kRRTypePTR), nullptr);
    EXPECT_NE(FindRecord(tester.sent[0].msg.authorities, kRRTypeSRV), nullptr);
    EXPECT_NE(FindRecord(tester.sent[0].msg.authorities, kRRTypeTXT), nullptr);
    EXPECT_NE(FindRecord(tester.sent[0].msg.authorities, kRRTypeA), nullptr);

    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    ASSERT_EQ(tester.sent.size(), 2u);
    EXPECT_FALSE(tester.sent[1].msg.isResponse());

    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    ASSERT_EQ(tester.sent.size(), 3u);
    EXPECT_FALSE(tester.sent[2].msg.isResponse());

    //! 两次 announce
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    ASSERT_EQ(tester.sent.size(), 4u);
    EXPECT_TRUE(tester.sent[3].msg.isResponse());
    ASSERT_EQ(tester.sent[3].msg.answers.size(), 4u);

    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    ASSERT_EQ(tester.sent.size(), 5u);
    EXPECT_TRUE(tester.sent[4].msg.isResponse());
}

TEST(Responder, AnswerQuery)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    //! 推进到 running
    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    tester.sent.clear();

    const DnsName type_fqdn = DnsName::FromString("_http._tcp.local");
    const network::SockAddr from(network::IPAddress::FromString("192.168.1.20"), 5353);

    DnsMessage query;
    query.setResponse(false);
    query.addQuestion(type_fqdn, kRRTypePTR, kRRClassIn, true);

    tester.responder_.onQuery(query, from, "eth0", t0 + std::chrono::seconds(3));

    ASSERT_EQ(tester.sent.size(), 1u);
    const auto &answer = tester.sent[0];
    EXPECT_TRUE(answer.msg.isResponse());
    EXPECT_TRUE(answer.unicast);
    EXPECT_EQ(answer.if_name, "eth0");

    EXPECT_NE(FindRecord(answer.msg.answers, kRRTypePTR), nullptr);
    EXPECT_NE(FindRecord(answer.msg.answers, kRRTypeSRV), nullptr);
    EXPECT_NE(FindRecord(answer.msg.answers, kRRTypeTXT), nullptr);
    EXPECT_NE(FindRecord(answer.msg.additionals, kRRTypeA), nullptr);

    //! QM 查询（无 QU）应使用组播
    tester.sent.clear();
    DnsMessage query2;
    query2.setResponse(false);
    query2.addQuestion(type_fqdn, kRRTypePTR);
    tester.responder_.onQuery(query2, from, "eth0", t0 + std::chrono::seconds(3));
    ASSERT_EQ(tester.sent.size(), 1u);
    EXPECT_FALSE(tester.sent[0].unicast);
}

TEST(Responder, KnownAnswerSuppression)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    tester.sent.clear();

    const DnsName type_fqdn = DnsName::FromString("_http._tcp.local");

    ResourceRecord known;
    known.name = type_fqdn;
    known.type = kRRTypePTR;
    known.rclass = kRRClassIn;
    known.ttl = 4500;
    known.target = DnsName::Concat(DnsName::FromString("Dev"), type_fqdn);

    DnsMessage query;
    query.setResponse(false);
    query.addQuestion(type_fqdn, kRRTypePTR);
    query.addAnswer(known);

    tester.responder_.onQuery(query, network::SockAddr(), "eth0", t0 + std::chrono::seconds(3));
    ASSERT_EQ(tester.sent.size(), 1u);

    //! PTR 已被抑制，但 SRV/TXT 仍应作为答案，A 作为 additional
    EXPECT_EQ(FindRecord(tester.sent[0].msg.answers, kRRTypePTR), nullptr);
    EXPECT_NE(FindRecord(tester.sent[0].msg.answers, kRRTypeSRV), nullptr);
    EXPECT_NE(FindRecord(tester.sent[0].msg.additionals, kRRTypeA), nullptr);
}

TEST(Responder, InstanceConflictRename)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    //! 冲突检测只应发生在 Probe 阶段：在 announce 之前注入冲突
    const DnsName type_fqdn = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Dev"), type_fqdn);

    //! 冲突的 SRV（rdataKey 更大，我方落败）
    ResourceRecord conflict;
    conflict.name = instance;
    conflict.type = kRRTypeSRV;
    conflict.rclass = kRRClassIn;
    conflict.setFlushCache(true);
    conflict.ttl = 120;
    conflict.target = DnsName::FromString("zzz.local");
    conflict.srv_port = 9090;

    DnsMessage response;
    response.setResponse(true);
    response.addAnswer(conflict);

    const auto conflict_time = t0;
    tester.responder_.onResponse(response, conflict_time);

    //! 改名后重新 probe，新实例名应为 "Dev (2)"
    tester.responder_.tick(conflict_time);
    ASSERT_FALSE(tester.sent.empty());
    EXPECT_FALSE(tester.sent.back().msg.isResponse());

    const DnsName new_instance = DnsName::Concat(DnsName::FromString("Dev (2)"), type_fqdn);
    EXPECT_NE(FindRecord(tester.sent.back().msg.authorities, kRRTypeSRV), nullptr);
    bool found_new_name = false;
    for (const auto &rr : tester.sent.back().msg.authorities) {
        if (rr.type == kRRTypeSRV && rr.name == new_instance)
            found_new_name = true;
    }
    EXPECT_TRUE(found_new_name);
}

TEST(Responder, HostConflictRename)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    //! 冲突检测只应发生在 Probe 阶段：在 announce 之前注入冲突
    ResourceRecord conflict;
    conflict.name = DnsName::FromString("testhost.local");
    conflict.type = kRRTypeA;
    conflict.rclass = kRRClassIn;
    conflict.ttl = 120;
    conflict.ip = network::IPAddress::FromString("192.168.1.99");

    DnsMessage response;
    response.setResponse(true);
    response.addAnswer(conflict);

    const auto conflict_time = t0;
    tester.responder_.onResponse(response, conflict_time);

    tester.responder_.tick(conflict_time);
    ASSERT_FALSE(tester.sent.empty());

    const DnsName new_host = DnsName::FromString("testhost-2.local");
    bool found_new_host = false;
    for (const auto &rr : tester.sent.back().msg.authorities) {
        if (rr.type == kRRTypeA && rr.name == new_host)
            found_new_host = true;
    }
    EXPECT_TRUE(found_new_host);
}

/**
 * 已进入 Running 后，远端伪造的冲突记录不得再触发改名（V4）
 */
TEST(Responder, ConflictIgnoredWhenRunning)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    tester.sent.clear();

    const DnsName type_fqdn = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Dev"), type_fqdn);

    ResourceRecord instance_conflict;
    instance_conflict.name = instance;
    instance_conflict.type = kRRTypeSRV;
    instance_conflict.rclass = kRRClassIn;
    instance_conflict.ttl = 120;
    instance_conflict.target = DnsName::FromString("zzz.local");
    instance_conflict.srv_port = 9090;

    ResourceRecord host_conflict;
    host_conflict.name = DnsName::FromString("testhost.local");
    host_conflict.type = kRRTypeA;
    host_conflict.rclass = kRRClassIn;
    host_conflict.ttl = 120;
    host_conflict.ip = network::IPAddress::FromString("192.168.1.99");

    DnsMessage response;
    response.setResponse(true);
    response.addAnswer(instance_conflict);
    response.addAnswer(host_conflict);

    const auto conflict_time = t0 + std::chrono::seconds(3);
    tester.responder_.onResponse(response, conflict_time);

    //! 不应触发改名/重新 probe：Running 状态的下一次发送在 service_ttl/2 之后
    tester.responder_.tick(conflict_time);
    EXPECT_TRUE(tester.sent.empty());
}

/**
 * 重复问题只能得到一次应答，且应答内记录不重复（V5）
 */
TEST(Responder, DuplicateQuestionsSingleResponse)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    tester.sent.clear();

    const DnsName type_fqdn = DnsName::FromString("_http._tcp.local");

    DnsMessage query;
    query.setResponse(false);
    for (int i = 0; i < 3; ++i)
        query.addQuestion(type_fqdn, kRRTypePTR);

    tester.responder_.onQuery(query, network::SockAddr(), "eth0", t0 + std::chrono::seconds(3));

    ASSERT_EQ(tester.sent.size(), 1u);

    size_t ptr_count = 0;
    size_t srv_count = 0;
    size_t txt_count = 0;
    for (const auto &rr : tester.sent[0].msg.answers) {
        if (rr.type == kRRTypePTR) ++ptr_count;
        if (rr.type == kRRTypeSRV) ++srv_count;
        if (rr.type == kRRTypeTXT) ++txt_count;
    }
    EXPECT_EQ(ptr_count, 1u);
    EXPECT_EQ(srv_count, 1u);
    EXPECT_EQ(txt_count, 1u);
    EXPECT_EQ(tester.sent[0].msg.additionals.size(), 1u);
}

/**
 * 同一记录 1 秒内不得重复组播（V5）
 */
TEST(Responder, MulticastRateLimit)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    tester.sent.clear();

    const DnsName type_fqdn = DnsName::FromString("_http._tcp.local");

    DnsMessage query;
    query.setResponse(false);
    query.addQuestion(type_fqdn, kRRTypePTR);

    const auto q1 = t0 + std::chrono::seconds(3);
    tester.responder_.onQuery(query, network::SockAddr(), "eth0", q1);
    ASSERT_EQ(tester.sent.size(), 1u);

    tester.sent.clear();
    tester.responder_.onQuery(query, network::SockAddr(), "eth0",
                              q1 + std::chrono::milliseconds(200));
    EXPECT_TRUE(tester.sent.empty());

    tester.responder_.onQuery(query, network::SockAddr(), "eth0",
                              q1 + std::chrono::milliseconds(1100));
    EXPECT_EQ(tester.sent.size(), 1u);
}

TEST(Responder, MultiAddressNoSelfConflict)
{
    ResponderTester tester;
    //! 多网卡：本机有两个地址，会发布两条 A 记录
    tester.responder_.setLocalAddresses({
        network::IPAddress::FromString("192.168.1.10"),
        network::IPAddress::FromString("192.168.1.11"),
    });

    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));

    //! 把自己发出的 announce 再当成收到的响应处理（组播回环的场景）
    std::vector<DnsMessage> self_messages;
    for (const auto &item : tester.sent) {
        if (item.msg.isResponse())
            self_messages.push_back(item.msg);
    }
    ASSERT_FALSE(self_messages.empty());

    tester.sent.clear();
    for (const auto &msg : self_messages) {
        for (int i = 0; i < 3; ++i)
            tester.responder_.onResponse(msg, t0 + std::chrono::seconds(2));
    }

    //! 不应触发改名与重新 probe
    tester.responder_.tick(t0 + std::chrono::seconds(2));
    EXPECT_TRUE(tester.sent.empty());
    EXPECT_TRUE(tester.responder_.isValid(token));
}

TEST(Responder, Withdraw)
{
    ResponderTester tester;
    const auto t0 = Responder::Clock::now();

    Responder::Token token;
    ASSERT_TRUE(tester.responder_.publish(tester.MakeService(),
                DnsName::FromString("testhost.local"), t0, token));

    tester.responder_.tick(t0);
    tester.responder_.tick(t0 + std::chrono::milliseconds(250));
    tester.responder_.tick(t0 + std::chrono::milliseconds(500));
    tester.responder_.tick(t0 + std::chrono::milliseconds(750));
    tester.responder_.tick(t0 + std::chrono::milliseconds(1750));
    tester.sent.clear();

    const auto withdraw_time = t0 + std::chrono::seconds(3);
    ASSERT_TRUE(tester.responder_.withdraw(token, withdraw_time));

    tester.responder_.tick(withdraw_time);
    tester.responder_.tick(withdraw_time + std::chrono::milliseconds(250));
    tester.responder_.tick(withdraw_time + std::chrono::milliseconds(500));

    ASSERT_GE(tester.sent.size(), 3u);
    for (size_t i = tester.sent.size() - 3; i < tester.sent.size(); ++i) {
        EXPECT_TRUE(tester.sent[i].msg.isResponse());
        for (const auto &rr : tester.sent[i].msg.answers)
            EXPECT_EQ(rr.ttl, 0u);
    }

    EXPECT_EQ(tester.responder_.serviceCount(), 0u);
    EXPECT_FALSE(tester.responder_.isValid(token));
}