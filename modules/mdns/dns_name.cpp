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
#include "dns_name.h"

#include <cctype>

namespace tbox {
namespace mdns {

namespace {
inline char AsciiLower(char ch)
{
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}

const size_t kMaxLabelSize = 63;
const size_t kMaxNameSize = 255;
}

DnsName DnsName::FromString(const std::string &str)
{
    if (str.empty())
        return DnsName();

    std::vector<std::string> labels;
    std::string label;
    bool escaped = false;

    for (char ch : str) {
        if (escaped) {
            label.push_back(ch);
            escaped = false;
            continue;
        }

        if (ch == '\\') {
            escaped = true;
            continue;
        }

        if (ch == '.') {
            if (label.empty())
                return DnsName();   //!< 连续的 '.' 或开头的 '.'
            labels.push_back(label);
            label.clear();
            continue;
        }

        label.push_back(ch);
    }

    if (escaped)
        return DnsName();

    //! 末尾可能带一个 '.'
    if (!label.empty())
        labels.push_back(label);

    if (labels.empty())
        return DnsName();

    DnsName name(std::move(labels));
    if (!name.isValid())
        return DnsName();

    return name;
}

std::string DnsName::label(size_t index) const
{
    if (index >= labels_.size())
        return std::string();

    return labels_[index];
}

std::string DnsName::toString() const
{
    std::string result;
    for (size_t i = 0; i < labels_.size(); ++i) {
        if (i > 0)
            result.push_back('.');

        for (char ch : labels_[i]) {
            if (ch == '.' || ch == '\\')
                result.push_back('\\');
            result.push_back(ch);
        }
    }
    return result;
}

std::string DnsName::toCanonical() const
{
    std::string result;
    for (const auto &label : labels_) {
        for (char ch : label)
            result.push_back(AsciiLower(ch));
        result.push_back('\0');
    }
    return result;
}

bool DnsName::isSubDomainOf(const DnsName &parent) const
{
    if (parent.labels_.size() > labels_.size())
        return false;

    const size_t offset = labels_.size() - parent.labels_.size();
    for (size_t i = 0; i < parent.labels_.size(); ++i) {
        const auto &lhs = labels_[offset + i];
        const auto &rhs = parent.labels_[i];
        if (lhs.size() != rhs.size())
            return false;
        for (size_t k = 0; k < lhs.size(); ++k) {
            if (AsciiLower(lhs[k]) != AsciiLower(rhs[k]))
                return false;
        }
    }
    return true;
}

DnsName DnsName::prefix(size_t n) const
{
    if (n > labels_.size())
        n = labels_.size();
    return DnsName(std::vector<std::string>(labels_.begin(), labels_.begin() + n));
}

DnsName DnsName::suffix(size_t n) const
{
    if (n > labels_.size())
        n = labels_.size();
    return DnsName(std::vector<std::string>(labels_.end() - n, labels_.end()));
}

DnsName DnsName::append(const std::string &label) const
{
    std::vector<std::string> labels = labels_;
    labels.push_back(label);
    return DnsName(std::move(labels));
}

DnsName DnsName::Concat(const DnsName &lhs, const DnsName &rhs)
{
    std::vector<std::string> labels = lhs.labels_;
    labels.insert(labels.end(), rhs.labels_.begin(), rhs.labels_.end());
    return DnsName(std::move(labels));
}

bool DnsName::isValid() const
{
    if (labels_.empty())
        return false;

    size_t total_size = 1;  //!< 根标签的 0 长度字节
    for (const auto &label : labels_) {
        if (label.empty() || label.size() > kMaxLabelSize)
            return false;
        if (label.find('\0') != std::string::npos)
            return false;
        total_size += label.size() + 1;
    }
    return total_size <= kMaxNameSize;
}

}
}
