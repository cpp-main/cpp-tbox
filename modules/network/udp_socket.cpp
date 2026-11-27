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
 * Copyright (c) 2018 Hevake and contributors, all rights reserved.
 *
 * This file is part of cpp-tbox (https://github.com/cpp-main/cpp-tbox)
 * Use of this source code is governed by MIT license that can be found
 * in the LICENSE file in the root of the source tree. All contributing
 * project authors may be found in the CONTRIBUTORS.md file in the root
 * of the source tree.
 */
#include "udp_socket.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>

#include <cstring>
#include <vector>

#include <tbox/base/log.h>
#include <tbox/base/assert.h>
#include <tbox/base/wrapped_recorder.h>

#include "net_if.h"

#undef  MODULE_ID
#define MODULE_ID "tbox.udp"

#define RECV_BUFF_SIZE  4096

namespace tbox {
namespace network {

using namespace std::placeholders;

namespace {
/// 取指定网卡的 IPv4 地址；if_name 为空时返回 INADDR_ANY
bool GetIFAddress(const std::string &if_name, IPAddress &ip)
{
    if (if_name.empty()) {
        ip = IPAddress::Any();
        return true;
    }

    std::vector<NetIF> net_if_vec;
    if (!GetNetIF(if_name, net_if_vec) || net_if_vec.empty())
        return false;

    ip = net_if_vec.front().ip;
    return true;
}
}

UdpSocket::UdpSocket(bool enable_broadcast)
{
    socket_ = SocketFd::CreateUdpSocket();
    socket_.setBroadcast(enable_broadcast);
}

UdpSocket::UdpSocket(event::Loop *wp_loop, bool enable_broadcast)
{
    socket_ = SocketFd::CreateUdpSocket();
    socket_.setBroadcast(enable_broadcast);

    sp_socket_ev_ = wp_loop->newFdEvent("UdpSocket::sp_socket_ev_");
    sp_socket_ev_->initialize(socket_.get(), event::FdEvent::kReadEvent, event::Event::Mode::kPersist);
    sp_socket_ev_->setCallback(std::bind(&UdpSocket::onSocketEvent, this, _1));
}

UdpSocket::~UdpSocket()
{
    TBOX_ASSERT(cb_level_ == 0);
    CHECK_DELETE_RESET_OBJ(sp_socket_ev_);
}

bool UdpSocket::bind(const SockAddr &addr)
{
    LogInfo("bind(%s)", addr.toString().c_str());

    struct sockaddr_storage s_addr;
    socklen_t s_len = addr.toSockAddr(s_addr);
    return socket_.bind((struct sockaddr*)&s_addr, s_len) == 0;
}

bool UdpSocket::connect(const SockAddr &addr)
{
    LogInfo("connect(%s)", addr.toString().c_str());

    struct sockaddr_storage s_addr;
    socklen_t s_len = addr.toSockAddr(s_addr);
    if (socket_.connect((struct sockaddr*)&s_addr, s_len) == 0) {
        connected_ = true;
        return true;
    }
    return false;
}

ssize_t UdpSocket::send(const void *data_ptr, size_t data_size, const SockAddr &to_addr)
{
    struct sockaddr sock_addr;
    socklen_t len = to_addr.toSockAddr(sock_addr);
    return socket_.sendTo(data_ptr, data_size, 0, &sock_addr, len);
}

ssize_t UdpSocket::send(const void *data_ptr, size_t data_size)
{
    if (connected_) {
        return socket_.send(data_ptr, data_size, 0);
    } else {
        LogWarn("connect first");
        return 0;
    }
}

bool UdpSocket::enable()
{
    if (sp_socket_ev_ != nullptr)
        return sp_socket_ev_->enable();
    return false;
}

bool UdpSocket::disable()
{
    if (sp_socket_ev_ != nullptr)
        return sp_socket_ev_->disable();
    return false;
}

bool UdpSocket::setRecvInfoEnable(bool enable)
{
    recv_info_enabled_ = enable;
    if (!enable)
        return true;

    bool ret = socket_.setSocketOpt(IPPROTO_IP, IP_PKTINFO, 1);
#ifdef IP_RECVTTL
    ret = socket_.setSocketOpt(IPPROTO_IP, IP_RECVTTL, 1) && ret;
#endif
    return ret;
}

bool UdpSocket::setReuseAddress(bool enable)
{
    return socket_.setReuseAddress(enable);
}

bool UdpSocket::setReusePort(bool enable)
{
    return socket_.setReusePort(enable);
}

bool UdpSocket::setReadBufferSize(size_t size)
{
    if (size == 0)
        return false;
    read_buffer_size_ = size;
    return true;
}

bool UdpSocket::setRecvBufferSize(int size)
{
    return socket_.setRecvBufferSize(size);
}

bool UdpSocket::joinMulticastGroup(const IPAddress &group, const std::string &if_name)
{
    IPAddress local_ip;
    if (!GetIFAddress(if_name, local_ip)) {
        LogWarn("invalid interface '%s'", if_name.c_str());
        return false;
    }

    struct ip_mreq mreq;
    ::memset(&mreq, 0, sizeof(mreq));
    mreq.imr_multiaddr.s_addr = group;
    mreq.imr_interface.s_addr = local_ip;

    return socket_.setSocketOpt(IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq));
}

bool UdpSocket::leaveMulticastGroup(const IPAddress &group, const std::string &if_name)
{
    IPAddress local_ip;
    if (!GetIFAddress(if_name, local_ip)) {
        LogWarn("invalid interface '%s'", if_name.c_str());
        return false;
    }

    struct ip_mreq mreq;
    ::memset(&mreq, 0, sizeof(mreq));
    mreq.imr_multiaddr.s_addr = group;
    mreq.imr_interface.s_addr = local_ip;

    return socket_.setSocketOpt(IPPROTO_IP, IP_DROP_MEMBERSHIP, &mreq, sizeof(mreq));
}

bool UdpSocket::setMulticastTTL(int ttl)
{
    return socket_.setSocketOpt(IPPROTO_IP, IP_MULTICAST_TTL, ttl);
}

bool UdpSocket::setMulticastLoop(bool enable)
{
    return socket_.setSocketOpt(IPPROTO_IP, IP_MULTICAST_LOOP, enable ? 1 : 0);
}

bool UdpSocket::setMulticastInterface(const std::string &if_name)
{
    IPAddress local_ip;
    if (!GetIFAddress(if_name, local_ip)) {
        LogWarn("invalid interface '%s'", if_name.c_str());
        return false;
    }
    return setMulticastInterface(local_ip);
}

bool UdpSocket::setMulticastInterface(const IPAddress &local_ip)
{
    struct in_addr addr;
    addr.s_addr = local_ip;
    return socket_.setSocketOpt(IPPROTO_IP, IP_MULTICAST_IF, &addr, sizeof(addr));
}

void UdpSocket::onSocketEvent(short events)
{
    if ((events & event::FdEvent::kReadEvent) == 0)
        return;

    RECORD_SCOPE();

    std::vector<uint8_t> read_buff(read_buffer_size_ > 0 ? read_buffer_size_ : RECV_BUFF_SIZE);

    struct sockaddr_in peer_addr;
    socklen_t addr_size = sizeof(peer_addr);
    ::memset(&peer_addr, 0, sizeof(peer_addr));

    if (!recv_info_enabled_ && !recv_cb_ex_) {
        //! 兼容原有行为
        ssize_t rsize = socket_.recvFrom(read_buff.data(), read_buff.size(), 0, (struct sockaddr*)&peer_addr, &addr_size);
        if (rsize > 0) {
            if (recv_cb_) {
                ++cb_level_;
                recv_cb_(read_buff.data(), rsize, SockAddr(peer_addr));
                --cb_level_;
            } else {
                LogWarn("recv_cb_ is null");
            }
        } else if (rsize < 0) {
            LogWarn("errno: %d, %s", errno, strerror(errno));
        }
        return;
    }

    struct iovec iov;
    iov.iov_base = read_buff.data();
    iov.iov_len = read_buff.size();

    alignas(struct cmsghdr)
    char control_buff[CMSG_SPACE(sizeof(struct in_pktinfo)) + CMSG_SPACE(sizeof(int))];
    ::memset(control_buff, 0, sizeof(control_buff));

    struct msghdr msg;
    ::memset(&msg, 0, sizeof(msg));
    msg.msg_name = &peer_addr;
    msg.msg_namelen = sizeof(peer_addr);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = control_buff;
    msg.msg_controllen = sizeof(control_buff);

    ssize_t rsize = ::recvmsg(socket_.get(), &msg, 0);
    if (rsize < 0) {
        LogWarn("errno: %d, %s", errno, strerror(errno));
        return;
    }
    if (rsize == 0)
        return;

    RecvInfo info;
    for (struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg); cmsg != nullptr; cmsg = CMSG_NXTHDR(&msg, cmsg)) {
        if (cmsg->cmsg_level != IPPROTO_IP)
            continue;

        if (cmsg->cmsg_type == IP_PKTINFO && cmsg->cmsg_len >= CMSG_LEN(sizeof(struct in_pktinfo))) {
            struct in_pktinfo pkt_info;
            ::memcpy(&pkt_info, CMSG_DATA(cmsg), sizeof(pkt_info));
            info.local_ip = IPAddress(pkt_info.ipi_addr.s_addr);
            info.if_index = pkt_info.ipi_ifindex;
            info.is_multicast = IN_MULTICAST(ntohl(pkt_info.ipi_addr.s_addr));
#ifdef IP_TTL
        } else if (cmsg->cmsg_type == IP_TTL && cmsg->cmsg_len >= CMSG_LEN(sizeof(int))) {
            int ttl = 0;
            ::memcpy(&ttl, CMSG_DATA(cmsg), sizeof(ttl));
            info.ttl = static_cast<uint8_t>(ttl);
#endif
        }
    }

    if (recv_cb_ex_) {
        ++cb_level_;
        recv_cb_ex_(read_buff.data(), rsize, SockAddr(peer_addr), info);
        --cb_level_;
    } else if (recv_cb_) {
        ++cb_level_;
        recv_cb_(read_buff.data(), rsize, SockAddr(peer_addr));
        --cb_level_;
    } else {
        LogWarn("recv_cb_ and recv_cb_ex_ are null");
    }
}

}
}
