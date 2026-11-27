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

#include "dns_message.h"

using namespace tbox;
using namespace tbox::mdns;

namespace {

ResourceRecord MakePtr(const DnsName &name, const DnsName &target)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypePTR;
    rr.rclass = kRRClassIn;
    rr.ttl = 4500;
    rr.target = target;
    return rr;
}

ResourceRecord MakeSrv(const DnsName &name, const DnsName &target, uint16_t port)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeSRV;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(true);
    rr.ttl = 120;
    rr.target = target;
    rr.srv_priority = 0;
    rr.srv_weight = 0;
    rr.srv_port = port;
    return rr;
}

ResourceRecord MakeTxt(const DnsName &name)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeTXT;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(true);
    rr.ttl = 4500;
    rr.txt = {{"path", "/"}, {"version", "1"}};
    return rr;
}

ResourceRecord MakeA(const DnsName &name, const std::string &ip)
{
    ResourceRecord rr;
    rr.name = name;
    rr.type = kRRTypeA;
    rr.rclass = kRRClassIn;
    rr.setFlushCache(true);
    rr.ttl = 120;
    rr.ip = network::IPAddress::FromString(ip);
    return rr;
}

}

TEST(DnsMessage, QueryRoundTrip)
{
    const DnsName type = DnsName::FromString("_http._tcp.local");

    DnsMessageBuilder builder;
    builder.setId(0);
    builder.setResponse(false);
    ASSERT_TRUE(builder.addQuestion(type, kRRTypePTR, kRRClassIn, true));

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));
    ASSERT_GE(data.size(), 12u);

    DnsMessage msg;
    ASSERT_TRUE(DnsMessageParser::Parse(data.data(), data.size(), msg));
    EXPECT_FALSE(msg.isResponse());
    ASSERT_EQ(msg.questions.size(), 1u);
    EXPECT_EQ(msg.questions[0].name, type);
    EXPECT_EQ(msg.questions[0].type, kRRTypePTR);
    EXPECT_TRUE(msg.questions[0].isUnicastResponse());
    EXPECT_TRUE(msg.answers.empty());
}

TEST(DnsMessage, ResponseRoundTrip)
{
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Living Room"), type);
    const DnsName host = DnsName::FromString("myhost.local");

    DnsMessageBuilder builder;
    builder.setResponse(true);
    builder.setAuthoritative(true);
    builder.addAnswer(MakePtr(type, instance));
    builder.addAnswer(MakeSrv(instance, host, 8080));
    builder.addAnswer(MakeTxt(instance));
    builder.addAdditional(MakeA(host, "192.168.1.10"));

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    DnsMessage msg;
    ASSERT_TRUE(DnsMessageParser::Parse(data.data(), data.size(), msg));
    EXPECT_TRUE(msg.isResponse());
    EXPECT_TRUE(msg.isAuthoritative());
    ASSERT_EQ(msg.answers.size(), 3u);
    ASSERT_EQ(msg.additionals.size(), 1u);

    EXPECT_EQ(msg.answers[0].type, kRRTypePTR);
    EXPECT_EQ(msg.answers[0].name, type);
    EXPECT_EQ(msg.answers[0].target, instance);
    EXPECT_EQ(msg.answers[0].ttl, 4500u);

    EXPECT_EQ(msg.answers[1].type, kRRTypeSRV);
    EXPECT_TRUE(msg.answers[1].isFlushCache());
    EXPECT_EQ(msg.answers[1].name, instance);
    EXPECT_EQ(msg.answers[1].target, host);
    EXPECT_EQ(msg.answers[1].srv_port, 8080u);
    EXPECT_EQ(msg.answers[1].ttl, 120u);

    EXPECT_EQ(msg.answers[2].type, kRRTypeTXT);
    ASSERT_EQ(msg.answers[2].txt.size(), 2u);
    EXPECT_EQ(msg.answers[2].txt[0].first, "path");
    EXPECT_EQ(msg.answers[2].txt[0].second, "/");

    EXPECT_EQ(msg.additionals[0].type, kRRTypeA);
    EXPECT_EQ(msg.additionals[0].name, host);
    EXPECT_EQ(msg.additionals[0].ip, network::IPAddress::FromString("192.168.1.10"));
}

TEST(DnsMessage, Compression)
{
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Living Room"), type);
    const DnsName host = DnsName::FromString("myhost.local");

    DnsMessageBuilder builder;
    builder.setResponse(true);
    builder.addAnswer(MakePtr(type, instance));
    builder.addAnswer(MakeSrv(instance, host, 8080));
    builder.addAnswer(MakeTxt(instance));
    builder.addAnswer(MakeA(host, "192.168.1.10"));

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    DnsMessage msg;
    ASSERT_TRUE(DnsMessageParser::Parse(data.data(), data.size(), msg));
    ASSERT_EQ(msg.answers.size(), 4u);
    EXPECT_EQ(msg.answers[1].name, instance);
    EXPECT_EQ(msg.answers[2].name, instance);
    EXPECT_EQ(msg.answers[3].name, host);

    //! 报文里应出现压缩指针（0xC0 高位）
    bool has_pointer = false;
    for (size_t i = 12; i + 1 < data.size(); ++i) {
        if ((data[i] & 0xC0) == 0xC0) {
            has_pointer = true;
            break;
        }
    }
    EXPECT_TRUE(has_pointer);
}

TEST(DnsMessage, UnknownRecord)
{
    const DnsName name = DnsName::FromString("foo.local");

    ResourceRecord rr;
    rr.name = name;
    rr.type = 99;
    rr.rclass = kRRClassIn;
    rr.ttl = 100;
    rr.raw = {1, 2, 3, 4, 5};

    DnsMessageBuilder builder;
    builder.setResponse(true);
    builder.addAnswer(rr);

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    DnsMessage msg;
    ASSERT_TRUE(DnsMessageParser::Parse(data.data(), data.size(), msg));
    ASSERT_EQ(msg.answers.size(), 1u);
    EXPECT_EQ(msg.answers[0].type, 99);
    EXPECT_EQ(msg.answers[0].raw, rr.raw);
}

TEST(DnsMessage, Truncated)
{
    const DnsName type = DnsName::FromString("_http._tcp.local");
    const DnsName instance = DnsName::Concat(DnsName::FromString("Living Room"), type);

    DnsMessageBuilder builder;
    builder.setResponse(true);
    builder.addAnswer(MakePtr(type, instance));
    builder.addAnswer(MakeSrv(instance, DnsName::FromString("host.local"), 80));

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    //! 任意截断都不应越界访问或崩溃
    for (size_t len = 0; len < data.size(); ++len) {
        DnsMessage msg;
        DnsMessageParser::Parse(data.data(), len, msg);
    }
}

TEST(DnsMessage, Malformed)
{
    DnsMessage msg;
    EXPECT_FALSE(DnsMessageParser::Parse(nullptr, 0, msg));

    const uint8_t garbage[] = {1, 2, 3};
    EXPECT_FALSE(DnsMessageParser::Parse(garbage, sizeof(garbage), msg));

    //! 自指向的压缩指针
    const uint8_t self_pointer[] = {
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x01, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0xC0, 0x0C, 0x00, 0x0C, 0x00, 0x01
    };
    EXPECT_FALSE(DnsMessageParser::Parse(self_pointer, sizeof(self_pointer), msg));

    //! 指向报文之外的压缩指针
    const uint8_t out_of_range_pointer[] = {
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x01, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0xC0, 0x3F, 0x00, 0x0C, 0x00, 0x01
    };
    EXPECT_FALSE(DnsMessageParser::Parse(out_of_range_pointer, sizeof(out_of_range_pointer), msg));
}

/**
 * 数量上限：避免恶意报文用巨量声明触发大额预分配（V2）
 */
TEST(DnsMessage, RejectTooManyQuestions)
{
    const DnsName type = DnsName::FromString("_http._tcp.local");

    DnsMessageBuilder builder;
    for (int i = 0; i < 65; ++i)
        builder.addQuestion(type, kRRTypePTR);

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    DnsMessage msg;
    EXPECT_FALSE(DnsMessageParser::Parse(data.data(), data.size(), msg));
}

TEST(DnsMessage, RejectTooManyRecords)
{
    const DnsName host = DnsName::FromString("host.local");

    ResourceRecord rr;
    rr.name = host;
    rr.type = kRRTypeA;
    rr.rclass = kRRClassIn;
    rr.ttl = 120;
    rr.ip = network::IPAddress::FromString("192.168.1.10");

    DnsMessageBuilder builder;
    builder.setResponse(true);
    for (int i = 0; i < 257; ++i)
        builder.addAnswer(rr);

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    DnsMessage msg;
    EXPECT_FALSE(DnsMessageParser::Parse(data.data(), data.size(), msg));
}

/**
 * 解压放大：100 条记录共享同一个 60-label 名称，
 * 解压后的 label 总量远超单报文预算，应被拒绝（V2）
 */
TEST(DnsMessage, RejectDecompressionAmplification)
{
    std::vector<std::string> labels;
    for (int i = 0; i < 60; ++i)
        labels.push_back("l" + std::to_string(i));
    const DnsName long_name(labels);
    ASSERT_TRUE(long_name.isValid());

    ResourceRecord rr;
    rr.name = long_name;
    rr.type = kRRTypeA;
    rr.rclass = kRRClassIn;
    rr.ttl = 120;
    rr.ip = network::IPAddress::FromString("192.168.1.10");

    DnsMessageBuilder builder;
    builder.setResponse(true);
    for (int i = 0; i < 100; ++i)
        builder.addAnswer(rr);

    std::vector<uint8_t> data;
    ASSERT_TRUE(builder.build(data));

    DnsMessage msg;
    EXPECT_FALSE(DnsMessageParser::Parse(data.data(), data.size(), msg));
}