# CLAUDE.md - dns 模块

## 模块定位

`dns` 提供域名解析能力：优先查 `/etc/hosts`，其次查 TTL 缓存，最后才向 DNS 服务器发起请求。
同时保留底层的 `DnsRequest`（A/CNAME 记录异步查询），原先位于 `network` 模块。

## 依赖关系

- 上游依赖：`network`、`eventx`、`event`、`util`、`base`
- 被依赖：应用层（可选模块）

## 关键组件

| 文件 | 说明 |
|------|------|
| `dns.h` / `dns.cpp` | `Dns` 门面（pimpl）：公共类型 A/CNAME/Result/Source，initialize/cleanup、query/cancel、reloadHosts |
| `types.h` | 公共类型：`A`、`CNAME`、`Result`、`IPAddressVec` |
| `dns_request.h` / `dns_request.cpp` | 内部 `DnsRequest`：底层 UDP DNS 查询，不安装、不对外暴露 |
| `dns_cache.h` / `dns_cache.cpp` | 内部 TTL 缓存：过期、容量淘汰、时间参数注入便于测试 |
| `hosts_table.h` / `hosts_table.cpp` | 内部 hosts 解析：多别名、多 IP、注释、大小写归一 |

## 行为要点

- 查询顺序：hosts -> 缓存 -> DNS。hosts 记录 `ttl=0`，不进入缓存，且总是优先于已缓存的 DNS 结果。
- hosts 文件在 `initialize()` 时加载；变更后需调用 `reloadHosts()`。加载失败保留旧表。
- 正结果按 A/CNAME 的最小 TTL 缓存，clamp 到 `[min_ttl, max_ttl]`；TTL 为 0 不缓存。
- `kDomainError` 在 `negative_ttl > 0` 时负缓存；其它错误不缓存。
- 相同归一化域名的并发查询合并为一次上游请求；全部 waiter 取消时才取消上游。
- 所有回调通过 `Loop::runNext()` 异步投递；投递前用 `LifetimeTag::Watcher` 检查 `Dns` 是否已析构。
- `cleanup()` 静默中止未完成查询，不触发回调。

## 线程模型

- 全部逻辑运行在构造时传入的 `event::Loop` 线程，不创建额外线程。

## 测试

- 测试文件：`dns_cache_test.cpp`、`hosts_table_test.cpp`、`dns_request_test.cpp`、`dns_test.cpp`
- 运行：`./.build/dns/test`
- `DnsCache` 与 `HostsTable` 测试完全离线；`Dns` 的 hosts 用例使用临时 hosts 文件，DNS 用例沿用公共 resolver。

## 示例

- `examples/dns/query`：用法 `query <domain>`，连续查询两次并打印 `Source`，可观察 hosts/cache/dns 的区别。
