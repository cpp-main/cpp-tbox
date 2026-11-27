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
#include "hosts_table.h"

#include <algorithm>
#include <sstream>

#include <tbox/base/log.h>
#include <tbox/util/fs.h>
#include <tbox/util/string.h>

namespace tbox {
namespace dns {

namespace {

std::string NormalizeName(const std::string &name)
{
    std::string normalized = util::string::ToLower(name);
    while (!normalized.empty() && normalized.back() == '.')
        normalized.pop_back();
    return normalized;
}

}

bool HostsTable::load(const std::string &file_path)
{
    if (file_path.empty())
        return false;

    std::map<std::string, std::vector<network::IPAddress>> new_entries;

    bool is_ok = util::fs::ReadEachLineFromTextFile(file_path,
        [&](const std::string &line) {
            const auto comment_pos = line.find('#');
            const std::string content = (comment_pos == std::string::npos) ? line : line.substr(0, comment_pos);

            std::istringstream iss(content);
            std::string ip_str;
            if (!(iss >> ip_str))
                return;

            //! IPAddress 仅支持 IPv4，IPv6 行直接跳过
            if (ip_str.find(':') != std::string::npos) {
                LogDbg("skip ipv6 address %s", ip_str.c_str());
                return;
            }

            network::IPAddress ip;
            if (!network::IPAddress::FromString(ip_str, ip)) {
                LogWarn("skip invalid ip: %s", ip_str.c_str());
                return;
            }

            std::string name;
            while (iss >> name) {
                const std::string key = NormalizeName(name);
                if (key.empty())
                    continue;

                auto &ips = new_entries[key];
                if (std::find(ips.begin(), ips.end(), ip) == ips.end())
                    ips.push_back(ip);
            }
        });

    if (!is_ok) {
        LogErr("read hosts file fail: %s", file_path.c_str());
        return false;
    }

    entries_.swap(new_entries);
    return true;
}

void HostsTable::clear()
{
    entries_.clear();
}

bool HostsTable::find(const std::string &domain, std::vector<network::IPAddress> &ips) const
{
    auto iter = entries_.find(NormalizeName(domain));
    if (iter == entries_.end())
        return false;

    ips = iter->second;
    return !ips.empty();
}

size_t HostsTable::size() const
{
    return entries_.size();
}

}
}
