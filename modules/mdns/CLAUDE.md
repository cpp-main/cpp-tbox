# CLAUDE.md - mdns 模块

## 模块定位

`mdns` 实现 mDNS（RFC 6762）与 DNS-SD（RFC 6763）的 IPv4 子集，用于局域网服务的发布与发现，不依赖 avahi/D-Bus。详见 `README.md` 与 `documents/modules/mdns_CN.md`。

## 依赖关系

- 上游依赖：`network`、`eventx`、`event`、`util`、`base`
- 被依赖：应用层（可选模块）

## 关键组件

| 文件 | 说明 |
|------|------|
| `mdns.h` | `Mdns` 门面（pimpl）：initialize/cleanup、publish/update/withdraw、browse/stopBrowse、resolve |
| `service_info.h` | 公开类型 `ServiceInfo` / `ServiceInstance` |
| `dns_name.h` | 域名编解码、压缩指针解析、ASCII 大小写不敏感比较、DNS-SD 转义 |
| `dns_record.h` | `ResourceRecord`、RR 类型/类别常量、TXT rdata 编解码 |
| `dns_message.h` | DNS 报文解析/构造（带边界检查与名称压缩） |
| `record_cache.h` | 记录缓存：TTL、80/85/90/95% 刷新、cache-flush、goodbye |
| `query_sender.h` | 查询重发调度：1s 起倍增，上限 60s |
| `responder.h` | 服务发布：Probe → Announce → Running → Gone，冲突检测/改名、known-answer 抑制、QU 单播应答 |
| `browser.h` | 浏览：PTR 查询、SRV/TXT/A 聚合、found/lost |

### network 模块扩展（本模块依赖）

- `SocketFd::setReusePort()`
- `UdpSocket`：`setRecvCallbackEx()`/`setRecvInfoEnable()`（IP_PKTINFO/IP_RECVTTL）、`setReadBufferSize()`、`setReuseAddress/Port()`、`join/leaveMulticastGroup()`、`setMulticastTTL/Loop/Interface()`

## 线程模型

- 全部逻辑运行在构造时传入的 `event::Loop` 线程，不创建额外线程。
- `initialize()` 通常在 `runLoop()` 之前调用；接口与回调仍要求只在 Loop 线程使用。
- 跨线程调用请使用 `Loop::runInLoop()`。

## 协议要点

- 组播地址 `224.0.0.251:5353`，IP TTL 255，`SO_REUSEADDR + SO_REUSEPORT`。
- 默认 TTL：A/SRV 120s，PTR/TXT 4500s。
- Probe 3 次（250ms 间隔）、Announce 2 次（1s 间隔）、goodbye 3 次（TTL=0）。
- 冲突检测按 RRset 比较：多网卡产生的多条 A 记录互为同一记录集，不能判为冲突。
- 一期仅 IPv4；IPv6/AAAA、服务子类型未实现。
- 记录缓存有键数/每键记录数上限；只缓存 browse/resolve 兴趣相关的记录。
- 浏览器/解析回调内可安全调用 `stopBrowse()`、`cleanup()`（删除延迟到回调返回后）。

## 测试

- 测试文件：`dns_*_test.cpp`、`record_cache_test.cpp`、`query_sender_test.cpp`、`responder_test.cpp`、`browser_test.cpp`、`mdns_test.cpp`
- 运行：`.build/mdns/test`
- `mdns_test.cpp` 的回环集成用例在组播不可用的环境会自动 `GTEST_SKIP`。

## 示例

- `examples/mdns/publish`：发布服务，用法 `publish [instance] [service-type] [port]`；实例名形如 `<sn>.<model>` 时会自动补充 TXT `model`
- `examples/mdns/browse`：浏览服务，用法 `browse [service-type] [model]`，打印 found/lost；例如 `browse _ws._tcp R2` 只显示 model 为 R2 的设备
- 注意：DNS-SD 无通配符查询，按 model 筛选在客户端完成；规模化场景可使用子类型（当前未实现）