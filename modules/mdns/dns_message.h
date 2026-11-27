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
#ifndef TBOX_MDNS_DNS_MESSAGE_H_20261118
#define TBOX_MDNS_DNS_MESSAGE_H_20261118

#include <cstddef>
#include <cstdint>
#include <vector>

#include "dns_name.h"
#include "dns_record.h"

namespace tbox {
namespace mdns {

const uint16_t kDnsFlagResponse      = 0x8000;
const uint16_t kDnsFlagAuthoritative = 0x0400;

struct DnsQuestion {
    DnsName  name;
    uint16_t type = kRRTypeAny;
    uint16_t qclass = kRRClassIn;    //!< 原始值，最高位为 QU

    bool isUnicastResponse() const { return (qclass & kClassFlagUnicastResponse) != 0; }
    uint16_t cls() const { return qclass & 0x7FFF; }
};

struct DnsMessage {
    uint16_t id = 0;
    uint16_t flags = 0;

    std::vector<DnsQuestion>   questions;
    std::vector<ResourceRecord> answers;
    std::vector<ResourceRecord> authorities;
    std::vector<ResourceRecord> additionals;

    bool isResponse() const { return (flags & kDnsFlagResponse) != 0; }
    bool isAuthoritative() const { return (flags & kDnsFlagAuthoritative) != 0; }
    void setResponse(bool enable);
    void setAuthoritative(bool enable);

    //! 便捷构造
    bool addQuestion(const DnsName &name, uint16_t type,
                     uint16_t qclass = kRRClassIn, bool unicast_response = false) {
        if (!name.isValid())
            return false;
        DnsQuestion question;
        question.name = name;
        question.type = type;
        question.qclass = qclass & 0x7FFF;
        if (unicast_response)
            question.qclass |= kClassFlagUnicastResponse;
        questions.push_back(std::move(question));
        return true;
    }
    void addAnswer(const ResourceRecord &rr) { answers.push_back(rr); }
    void addAuthority(const ResourceRecord &rr) { authorities.push_back(rr); }
    void addAdditional(const ResourceRecord &rr) { additionals.push_back(rr); }
};

class DnsMessageParser {
  public:
    //! 解析报文；任何越界/非法压缩指针都会导致返回 false
    static bool Parse(const void *data, size_t size, DnsMessage &msg);
};

class DnsMessageBuilder {
  public:
    void setId(uint16_t id) { id_ = id; }
    void setResponse(bool enable) { setFlag(kDnsFlagResponse, enable); }
    void setAuthoritative(bool enable) { setFlag(kDnsFlagAuthoritative, enable); }

    bool addQuestion(const DnsName &name, uint16_t type, uint16_t qclass = kRRClassIn, bool unicast_response = false);
    bool addAnswer(const ResourceRecord &rr) { answers_.push_back(rr); return true; }
    bool addAuthority(const ResourceRecord &rr) { authorities_.push_back(rr); return true; }
    bool addAdditional(const ResourceRecord &rr) { additionals_.push_back(rr); return true; }

    void clear();

    //! 构造报文；失败时返回 false
    bool build(std::vector<uint8_t> &data) const;

  private:
    void setFlag(uint16_t flag, bool enable);

  private:
    uint16_t id_ = 0;
    uint16_t flags_ = 0;

    std::vector<DnsQuestion>    questions_;
    std::vector<ResourceRecord> answers_;
    std::vector<ResourceRecord> authorities_;
    std::vector<ResourceRecord> additionals_;
};

}
}

#endif //TBOX_MDNS_DNS_MESSAGE_H_20261118
