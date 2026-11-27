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
#ifndef TBOX_DNS_HOSTS_TABLE_H_20261126
#define TBOX_DNS_HOSTS_TABLE_H_20261126

#include <map>
#include <string>
#include <vector>

#include <tbox/network/ip_address.h>

namespace tbox {
namespace dns {

/// hosts 文件内存表
///
/// 解析 `/etc/hosts` 风格的文本：`<ip> <hostname> [alias...]`。
/// 仅支持 IPv4，域名大小写不敏感，末尾的 '.' 会被忽略。
class HostsTable {
  public:
    /// 解析 hosts 文件；成功则整体替换内存表，失败保留旧表并返回 false
    bool load(const std::string &file_path);
    void clear();

    bool find(const std::string &domain, std::vector<network::IPAddress> &ips) const;
    size_t size() const;

  private:
    std::map<std::string, std::vector<network::IPAddress>> entries_;
};

}
}

#endif //TBOX_DNS_HOSTS_TABLE_H_20261126