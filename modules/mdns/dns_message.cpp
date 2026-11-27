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
#include "dns_message.h"

#include <cstring>
#include <map>

namespace tbox {
namespace mdns {

void DnsMessage::setResponse(bool enable)
{
    if (enable)
        flags |= kDnsFlagResponse;
    else
        flags &= ~kDnsFlagResponse;
}

void DnsMessage::setAuthoritative(bool enable)
{
    if (enable)
        flags |= kDnsFlagAuthoritative;
    else
        flags &= ~kDnsFlagAuthoritative;
}

void DnsMessageBuilder::clear()
{
    id_ = 0;
    flags_ = 0;
    questions_.clear();
    answers_.clear();
    authorities_.clear();
    additionals_.clear();
}

void DnsMessageBuilder::setFlag(uint16_t flag, bool enable)
{
    if (enable)
        flags_ |= flag;
    else
        flags_ &= ~flag;
}

bool DnsMessageBuilder::addQuestion(const DnsName &name, uint16_t type,
                                    uint16_t qclass, bool unicast_response)
{
    if (!name.isValid() || name.labelCount() == 0)
        return false;

    DnsQuestion question;
    question.name = name;
    question.type = type;
    question.qclass = qclass & 0x7FFF;
    if (unicast_response)
        question.qclass |= kClassFlagUnicastResponse;

    questions_.push_back(std::move(question));
    return true;
}

namespace {

const uint16_t kMaxNamePointerOffset = 0x3FFF;
const size_t   kMaxNameJumpCount = 20;

//! 单报文的数量/规模上限，避免恶意报文通过巨量声明或压缩引用放大内存与 CPU
const size_t   kMaxQuestionCount = 64;
const size_t   kMaxRecordCount = 256;           //!< answers + authorities + additionals
const size_t   kMaxLabelCountPerMessage = 2048; //!< 所有名称解压后的 label 总数

/**
 * 解析上下文
 *
 * label_budget 在整条报文内共享：即使攻击者用压缩指针让多条记录
 * 共享同一个超长名称，解压出的 label 总量也不会超过预算。
 */
struct ParseContext {
    size_t label_budget = kMaxLabelCountPerMessage;

    bool consumeLabel() {
        if (label_budget == 0)
            return false;
        --label_budget;
        return true;
    }
};

bool ReadU16(const uint8_t *data, size_t size, size_t &pos, uint16_t &value)
{
    if (pos + 2 > size)
        return false;
    value = static_cast<uint16_t>((data[pos] << 8) | data[pos + 1]);
    pos += 2;
    return true;
}

bool ReadU32(const uint8_t *data, size_t size, size_t &pos, uint32_t &value)
{
    if (pos + 4 > size)
        return false;
    value = (static_cast<uint32_t>(data[pos]) << 24) |
            (static_cast<uint32_t>(data[pos + 1]) << 16) |
            (static_cast<uint32_t>(data[pos + 2]) << 8) |
             static_cast<uint32_t>(data[pos + 3]);
    pos += 4;
    return true;
}

/**
 * 读取域名
 *
 * 支持压缩指针；指针只能指向当前位置之前的数据，且跳转次数有限制，
 * 以防止恶意报文构造死循环。
 */
bool ReadName(const uint8_t *data, size_t size, size_t &pos, DnsName &name, ParseContext &ctx)
{
    std::vector<std::string> labels;
    size_t p = pos;
    bool jumped = false;
    size_t return_pos = 0;
    int jump_count = 0;
    size_t total_len = 0;

    for (;;) {
        if (p >= size)
            return false;

        const uint8_t len = data[p];
        if (len == 0) {
            ++p;
            break;
        }

        if ((len & 0xC0) == 0xC0) {
            if (p + 1 >= size)
                return false;

            const uint16_t offset = static_cast<uint16_t>(((len & 0x3F) << 8) | data[p + 1]);
            if (offset >= p)     //!< 只允许指向前面，避免循环
                return false;
            if (++jump_count > static_cast<int>(kMaxNameJumpCount))
                return false;

            if (!jumped) {
                return_pos = p + 2;
                jumped = true;
            }
            p = offset;
            continue;
        }

        if (len & 0xC0)      //!< 未定义的标签类型
            return false;
        if (len > 63)
            return false;
        if (p + 1 + len > size)
            return false;

        total_len += len + 1;
        if (total_len > 255 || labels.size() >= 127)
            return false;
        if (!ctx.consumeLabel())
            return false;

        labels.emplace_back(reinterpret_cast<const char*>(data + p + 1), len);
        p += 1 + len;
    }

    pos = jumped ? return_pos : p;
    name = DnsName(std::move(labels));
    return true;
}

bool ReadQuestion(const uint8_t *data, size_t size, size_t &pos, DnsQuestion &question, ParseContext &ctx)
{
    if (!ReadName(data, size, pos, question.name, ctx))
        return false;
    return ReadU16(data, size, pos, question.type) &&
           ReadU16(data, size, pos, question.qclass);
}

bool ReadRecord(const uint8_t *data, size_t size, size_t &pos, ResourceRecord &rr, ParseContext &ctx)
{
    if (!ReadName(data, size, pos, rr.name, ctx))
        return false;

    uint16_t rd_len = 0;
    if (!ReadU16(data, size, pos, rr.type) ||
        !ReadU16(data, size, pos, rr.rclass) ||
        !ReadU32(data, size, pos, rr.ttl) ||
        !ReadU16(data, size, pos, rd_len))
        return false;

    if (rd_len > size - pos)
        return false;

    const size_t rd_start = pos;
    const size_t rd_end = rd_start + rd_len;

    switch (rr.type) {
        case kRRTypeA: {
            if (rd_len != 4)
                return false;
            uint32_t ip = 0;
            ::memcpy(&ip, data + rd_start, sizeof(ip));
            rr.ip = network::IPAddress(ip);
            break;
        }

        case kRRTypePTR: {
            size_t p = rd_start;
            if (!ReadName(data, size, p, rr.target, ctx) || p > rd_end)
                return false;
            break;
        }

        case kRRTypeSRV: {
            if (rd_len < 7)
                return false;
            size_t p = rd_start;
            if (!ReadU16(data, size, p, rr.srv_priority) ||
                !ReadU16(data, size, p, rr.srv_weight) ||
                !ReadU16(data, size, p, rr.srv_port) ||
                !ReadName(data, size, p, rr.target, ctx) || p > rd_end)
                return false;
            break;
        }

        case kRRTypeTXT:
            if (!DecodeTxtRData(data + rd_start, rd_len, rr.txt))
                return false;
            break;

        default:
            rr.raw.assign(data + rd_start, data + rd_end);
            break;
    }

    pos = rd_end;
    return true;
}

class Writer {
  public:
    void U8(uint8_t value) { buf_.push_back(value); }
    void U16(uint16_t value) { U8(static_cast<uint8_t>(value >> 8)); U8(static_cast<uint8_t>(value)); }
    void U32(uint32_t value) { U16(static_cast<uint16_t>(value >> 16)); U16(static_cast<uint16_t>(value)); }
    void Bytes(const void *ptr, size_t size) {
        const uint8_t *begin = static_cast<const uint8_t*>(ptr);
        buf_.insert(buf_.end(), begin, begin + size);
    }

    void PatchU16(size_t pos, uint16_t value) {
        buf_[pos]     = static_cast<uint8_t>(value >> 8);
        buf_[pos + 1] = static_cast<uint8_t>(value);
    }

    bool WriteName(const DnsName &name) {
        if (!name.isValid())
            return false;

        const auto &labels = name.labels();
        for (size_t i = 0; i < labels.size(); ++i) {
            const DnsName suffix = name.suffix(labels.size() - i);
            const std::string key = suffix.toCanonical();

            auto iter = name_offsets_.find(key);
            if (iter != name_offsets_.end()) {
                U16(static_cast<uint16_t>(0xC000 | (iter->second & kMaxNamePointerOffset)));
                return true;
            }

            if (buf_.size() <= kMaxNamePointerOffset)
                name_offsets_[key] = buf_.size();

            const std::string &label = labels[i];
            if (label.empty() || label.size() > 63)
                return false;
            U8(static_cast<uint8_t>(label.size()));
            Bytes(label.data(), label.size());
        }

        U8(0);
        return true;
    }

    size_t size() const { return buf_.size(); }
    const std::vector<uint8_t>& data() const { return buf_; }

  private:
    std::vector<uint8_t> buf_;
    std::map<std::string, size_t> name_offsets_;
};

}
}
}

namespace tbox {
namespace mdns {

bool DnsMessageParser::Parse(const void *data_ptr, size_t size, DnsMessage &msg)
{
    const uint8_t *data = static_cast<const uint8_t*>(data_ptr);
    msg = DnsMessage();

    if (data == nullptr || size < 12)
        return false;

    size_t pos = 0;
    uint16_t question_count = 0;
    uint16_t answer_count = 0;
    uint16_t authority_count = 0;
    uint16_t additional_count = 0;

    if (!ReadU16(data, size, pos, msg.id) ||
        !ReadU16(data, size, pos, msg.flags) ||
        !ReadU16(data, size, pos, question_count) ||
        !ReadU16(data, size, pos, answer_count) ||
        !ReadU16(data, size, pos, authority_count) ||
        !ReadU16(data, size, pos, additional_count))
        return false;

    //! 数量上限：避免异常数量导致长时间循环/巨量分配（先于 reserve 生效）
    if (question_count > kMaxQuestionCount)
        return false;
    if (static_cast<size_t>(answer_count) + authority_count + additional_count > kMaxRecordCount)
        return false;

    //! 简单限制，避免异常数量导致长时间循环/巨量分配
    const size_t total_count = question_count + answer_count + authority_count + additional_count;
    if (total_count > size)
        return false;

    ParseContext ctx;

    msg.questions.reserve(question_count);
    for (uint16_t i = 0; i < question_count; ++i) {
        DnsQuestion question;
        if (!ReadQuestion(data, size, pos, question, ctx))
            return false;
        msg.questions.push_back(std::move(question));
    }

    struct RecordList {
        uint16_t count;
        std::vector<ResourceRecord> *list;
    };
    const RecordList record_lists[] = {
        { answer_count,     &msg.answers },
        { authority_count,  &msg.authorities },
        { additional_count, &msg.additionals },
    };

    for (const auto &item : record_lists) {
        item.list->reserve(item.count);
        for (uint16_t i = 0; i < item.count; ++i) {
            ResourceRecord rr;
            if (!ReadRecord(data, size, pos, rr, ctx))
                return false;
            item.list->push_back(std::move(rr));
        }
    }

    return true;
}

bool DnsMessageBuilder::build(std::vector<uint8_t> &data) const
{
    Writer writer;

    writer.U16(id_);
    writer.U16(flags_);
    writer.U16(static_cast<uint16_t>(questions_.size()));
    writer.U16(static_cast<uint16_t>(answers_.size()));
    writer.U16(static_cast<uint16_t>(authorities_.size()));
    writer.U16(static_cast<uint16_t>(additionals_.size()));

    for (const auto &question : questions_) {
        if (!writer.WriteName(question.name))
            return false;
        writer.U16(question.type);
        writer.U16(question.qclass);
    }

    auto write_record = [&writer] (const ResourceRecord &rr) -> bool {
        if (!writer.WriteName(rr.name))
            return false;

        writer.U16(rr.type);
        writer.U16(rr.rclass);
        writer.U32(rr.ttl);

        const size_t len_pos = writer.size();
        writer.U16(0);
        const size_t rd_start = writer.size();

        switch (rr.type) {
            case kRRTypeA: {
                uint32_t ip = rr.ip;
                writer.Bytes(&ip, sizeof(ip));
                break;
            }

            case kRRTypePTR:
                if (!writer.WriteName(rr.target))
                    return false;
                break;

            case kRRTypeSRV:
                writer.U16(rr.srv_priority);
                writer.U16(rr.srv_weight);
                writer.U16(rr.srv_port);
                if (!writer.WriteName(rr.target))
                    return false;
                break;

            case kRRTypeTXT: {
                std::vector<uint8_t> txt_data;
                EncodeTxtRData(rr.txt, txt_data);
                writer.Bytes(txt_data.data(), txt_data.size());
                break;
            }

            default:
                if (!rr.raw.empty())
                    writer.Bytes(rr.raw.data(), rr.raw.size());
                break;
        }

        const size_t rd_len = writer.size() - rd_start;
        if (rd_len > 0xFFFF)
            return false;
        writer.PatchU16(len_pos, static_cast<uint16_t>(rd_len));
        return true;
    };

    for (const auto &rr : answers_) {
        if (!write_record(rr))
            return false;
    }
    for (const auto &rr : authorities_) {
        if (!write_record(rr))
            return false;
    }
    for (const auto &rr : additionals_) {
        if (!write_record(rr))
            return false;
    }

    data = writer.data();
    return true;
}

}
}
