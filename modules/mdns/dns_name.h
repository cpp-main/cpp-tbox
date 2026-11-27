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
#ifndef TBOX_MDNS_DNS_NAME_H_20261118
#define TBOX_MDNS_DNS_NAME_H_20261118

#include <cstddef>
#include <string>
#include <vector>

namespace tbox {
namespace mdns {

/**
 * DNS 域名
 *
 * 以 label 列表的形式保存，避免用 '.' 连接后无法区分"label 内部的点"。
 * 文本形式遵循 DNS-SD 的转义规则：label 中的 '.' 与 '\\' 以反斜杠转义。
 * 比较时按 ASCII 小写进行，符合 DNS 大小写不敏感的要求。
 */
class DnsName {
  public:
    DnsName() = default;
    explicit DnsName(std::vector<std::string> labels) : labels_(std::move(labels)) { }

    //! 解析文本形式（支持 "\\." 与 "\\\\" 转义，末尾的点可省略）；非法时返回空名
    static DnsName FromString(const std::string &str);
    static DnsName FromLabels(const std::vector<std::string> &labels) { return DnsName(labels); }

    bool isNull() const { return labels_.empty(); }
    const std::vector<std::string>& labels() const { return labels_; }
    size_t labelCount() const { return labels_.size(); }
    std::string label(size_t index) const;

    //! 文本形式（label 中的 '.' 与 '\\' 会被转义，不含末尾点）
    std::string toString() const;
    //! 规范化形式，用于 map 的 key 与比较（逐 label 转小写，以 '\0' 分隔）
    std::string toCanonical() const;

    bool operator == (const DnsName &rhs) const { return toCanonical() == rhs.toCanonical(); }
    bool operator != (const DnsName &rhs) const { return !(*this == rhs); }
    bool operator <  (const DnsName &rhs) const { return toCanonical() < rhs.toCanonical(); }

    //! 本名是否是 parent 的子域（含相等）
    bool isSubDomainOf(const DnsName &parent) const;
    //! 取前 n 个 label
    DnsName prefix(size_t n) const;
    //! 取后 n 个 label
    DnsName suffix(size_t n) const;
    //! 在末尾追加一个 label
    DnsName append(const std::string &label) const;
    static DnsName Concat(const DnsName &lhs, const DnsName &rhs);

    //! 校验：每个 label 长度 1~63，编码后总长度不超过 255
    bool isValid() const;

  private:
    std::vector<std::string> labels_;
};

}
}

#endif //TBOX_MDNS_DNS_NAME_H_20261118