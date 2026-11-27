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
#ifndef TBOX_NETWORK_UDP_SOCKET_H_20171105
#define TBOX_NETWORK_UDP_SOCKET_H_20171105

#include <cstdint>
#include <functional>
#include <string>

#include <tbox/base/defines.h>
#include <tbox/event/loop.h>
#include <tbox/event/fd_event.h>

#include "socket_fd.h"
#include "sockaddr.h"

namespace tbox {
namespace network {

class UdpSocket {
  public:
    explicit UdpSocket(bool enable_broadcast = false);  //! 用于只有发送的场景
    explicit UdpSocket(event::Loop *wp_loop, bool enable_broadcast = false);

    virtual ~UdpSocket();

    NONCOPYABLE(UdpSocket);

  public:
    bool bind(const SockAddr &addr);    //! 绑定地址与端口
    bool connect(const SockAddr &addr); //! 连接目标地址与端口
    //!NOTE:
    //!  bind() 与 connect() 不能一起使用，否则 bind() 会失效
    //!  为规避该问题，可以在 send() 函数中直接传入要发送的目标地址

    //! 设置接收回调
    using RecvCallback = std::function<void (const void *, size_t, const SockAddr &)>;
    void setRecvCallback(const RecvCallback &cb) { recv_cb_ = cb; }

    //! 收到的数据包的附加信息（需先使能 setRecvInfoEnable()）
    struct RecvInfo {
        IPAddress local_ip;         //!< 目的地址
        int       if_index = 0;     //!< 接收网卡索引
        uint8_t   ttl = 0;          //!< IP TTL，未使能或获取不到时为 0
        bool      is_multicast = false;
    };

    /**
     * \brief 带附加信息的接收回调
     *
     * 与 setRecvCallback() 不同的是，它能拿到目的地址、接收网卡与 TTL，
     * 用于组播场景（如 mDNS）。设置后优先于 setRecvCallback() 的回调。
     */
    using RecvCallbackEx = std::function<void (const void *, size_t, const SockAddr &, const RecvInfo &)>;
    void setRecvCallbackEx(const RecvCallbackEx &cb) { recv_cb_ex_ = cb; }
    //! 使能接收附加信息（IP_PKTINFO / IP_RECVTTL），须在 bind() 之前调用
    bool setRecvInfoEnable(bool enable);

    //! 发送数据
    ssize_t send(const void *data_ptr, size_t data_size, const SockAddr &to_addr);
    ssize_t send(const void *data_ptr, size_t data_size);   //! 要先 connect() 之后才能使用

    //! 开启与关闭接收功能
    bool enable();
    bool disable();

  public: //! socket 选项，需在 bind() 之前调用
    bool setReuseAddress(bool enable);
    bool setReusePort(bool enable);
    bool setReadBufferSize(size_t size);            //!< 用户态读缓冲大小，默认 4096
    bool setRecvBufferSize(int size);               //!< SO_RCVBUF

    //! 组播选项
    bool joinMulticastGroup(const IPAddress &group, const std::string &if_name = "");
    bool leaveMulticastGroup(const IPAddress &group, const std::string &if_name = "");
    bool setMulticastTTL(int ttl);
    bool setMulticastLoop(bool enable);
    bool setMulticastInterface(const std::string &if_name = "");
    bool setMulticastInterface(const IPAddress &local_ip);

  protected:
    void onSocketEvent(short events);

  private:
    SocketFd socket_;
    bool connected_ = false;

    event::FdEvent  *sp_socket_ev_ = nullptr;
    int cb_level_ = 0;

    RecvCallback     recv_cb_;
    RecvCallbackEx   recv_cb_ex_;
    bool             recv_info_enabled_ = false;
    size_t           read_buffer_size_ = 4096;
};

}
}

#endif //TBOX_NETWORK_UDP_SOCKET_H_20171105
