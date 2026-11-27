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

#include <unistd.h>
#include <string>
#include <vector>

#include <tbox/network/ip_address.h>
#include <tbox/util/fs.h>

#include "hosts_table.h"

using namespace tbox::dns;
using namespace tbox::network;

class HostsTableTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        file_path_ = "/tmp/tbox_dns_hosts_" + std::to_string(getpid()) + ".txt";
    }

    void TearDown() override
    {
        ::unlink(file_path_.c_str());
    }

    std::string file_path_;
};

TEST_F(HostsTableTest, parse_aliases_and_comments)
{
    const std::string content =
        "# a comment line\n"
        "\n"
        "127.0.0.1 localhost localhost.localdomain\n"
        "10.0.0.1   test.local alias.local # inline comment\n"
        "10.0.0.2   test.local\n"
        "::1        ipv6.local\n"
        "bad-ip     bad.local\n";

    ASSERT_TRUE(tbox::util::fs::WriteStringToTextFile(file_path_, content));

    HostsTable table;
    ASSERT_TRUE(table.load(file_path_));

    std::vector<IPAddress> ips;
    ASSERT_TRUE(table.find("test.local", ips));
    ASSERT_EQ(ips.size(), 2u);
    EXPECT_EQ(ips[0].toString(), "10.0.0.1");
    EXPECT_EQ(ips[1].toString(), "10.0.0.2");

    EXPECT_TRUE(table.find("TEST.LOCAL.", ips));
    ASSERT_EQ(ips.size(), 2u);

    ASSERT_TRUE(table.find("alias.local", ips));
    ASSERT_EQ(ips.size(), 1u);
    EXPECT_EQ(ips[0].toString(), "10.0.0.1");

    ASSERT_TRUE(table.find("localhost", ips));
    ASSERT_EQ(ips.size(), 1u);
    EXPECT_EQ(ips[0].toString(), "127.0.0.1");

    EXPECT_FALSE(table.find("ipv6.local", ips));
    EXPECT_FALSE(table.find("bad.local", ips));
    EXPECT_FALSE(table.find("not-exist.local", ips));

    EXPECT_EQ(table.size(), 4u);
}

TEST_F(HostsTableTest, reload_replaces_old_entries)
{
    ASSERT_TRUE(tbox::util::fs::WriteStringToTextFile(file_path_, "10.0.0.1 old.local\n"));

    HostsTable table;
    ASSERT_TRUE(table.load(file_path_));

    std::vector<IPAddress> ips;
    EXPECT_TRUE(table.find("old.local", ips));

    ASSERT_TRUE(tbox::util::fs::WriteStringToTextFile(file_path_, "10.0.0.2 new.local\n"));
    ASSERT_TRUE(table.load(file_path_));

    EXPECT_FALSE(table.find("old.local", ips));
    ASSERT_TRUE(table.find("new.local", ips));
    ASSERT_EQ(ips.size(), 1u);
    EXPECT_EQ(ips[0].toString(), "10.0.0.2");
}

TEST_F(HostsTableTest, missing_file_keeps_old_entries)
{
    ASSERT_TRUE(tbox::util::fs::WriteStringToTextFile(file_path_, "10.0.0.1 keep.local\n"));

    HostsTable table;
    ASSERT_TRUE(table.load(file_path_));

    EXPECT_FALSE(table.load(file_path_ + ".missing"));

    std::vector<IPAddress> ips;
    ASSERT_TRUE(table.find("keep.local", ips));
    ASSERT_EQ(ips.size(), 1u);
    EXPECT_EQ(ips[0].toString(), "10.0.0.1");
}