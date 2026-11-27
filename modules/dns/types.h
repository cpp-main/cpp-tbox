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
#ifndef TBOX_DNS_TYPES_H_20261126
#define TBOX_DNS_TYPES_H_20261126

#include <cstdint>
#include <string>
#include <vector>

#include <tbox/network/ip_address.h>

namespace tbox {
namespace dns {

using IPAddressVec = std::vector<network::IPAddress>;

//! A 记录
struct A {
    uint32_t ttl;
    network::IPAddress ip;
};

//! CNAME 记录
struct CNAME {
    uint32_t ttl;
    std::string cname;
};

//! 查询结果
struct Result {
    enum class Status {
        kSuccess,           //!< 成功
        /// 以下是错误状态
        kDomainError,       //!< 域名错误
        kAllDnsFail,        //!< 所有服务器都失败
        kTimeout,           //!< 所有的DNS回复超时
        kFail,              //!< 其它错误
    };

    Status status = Status::kSuccess;   //!< 结果状态
    std::vector<A>      a_vec;      //!< A记录列表
    std::vector<CNAME>  cname_vec;  //!< CNAME记录列表
};

}
}

#endif //TBOX_DNS_TYPES_H_20261126