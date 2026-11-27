# 域名解析模块（dns）

## 这是什么？

`dns` 模块提供异步域名解析，按以下顺序取结果：

1. `/etc/hosts`
2. TTL 缓存
3. DNS 服务器

模块内部包含底层的 `DnsRequest`（UDP DNS 查询，支持 A/CNAME 记录），它原先位于 `network` 模块；现在不对外暴露。

所有逻辑运行在构造时传入的 `event::Loop` 线程内，不创建额外线程。

## 依赖关系

`network`、`eventx`、`event`、`util`、`base`。

## 头文件

```cpp
#include <tbox/dns/dns.h>    //! Dns 门面
#include <tbox/dns/types.h>  //! A、CNAME、Result
```

## 核心接口

```cpp
// types.h
struct A     { uint32_t ttl; network::IPAddress ip; };
struct CNAME { uint32_t ttl; std::string cname; };
struct Result {
    enum class Status { kSuccess, kDomainError, kAllDnsFail, kTimeout, kFail };
    Status status = Status::kSuccess;
    std::vector<A>     a_vec;
    std::vector<CNAME> cname_vec;
};

// dns.h
class Dns {
  public:
    using Token = cabinet::Token;
    enum class Source { kHosts, kCache, kDns };
    using Callback = std::function<void(const Result &result, Source source)>;

    struct Config {
        std::vector<network::IPAddress> servers; //!< 空 = 读取 /etc/resolv.conf
        std::string hosts_file = "/etc/hosts";   //!< 空 = 关闭 hosts 查询
        bool     enable_cache = true;
        uint32_t min_ttl = 1;
        uint32_t max_ttl = 86400;
        uint32_t negative_ttl = 30;              //!< NXDOMAIN 负缓存，0 = 关闭
        size_t   max_cache_entries = 1024;
    };

    explicit Dns(event::Loop *wp_loop);

    bool initialize();
    bool initialize(const Config &cfg);
    void cleanup();
    bool isInitialized() const;

    Token query(const std::string &domain, const Callback &cb);
    bool  cancel(Token token);

    bool reloadHosts();

    void   clearCache();
    size_t cacheSize() const;

  private:
    class Impl;          //!< 成员变量隐藏在实现中
    Impl *impl_ = nullptr;
};
```

- `query()` 返回查询凭据；空 `Token` 表示未初始化、域名为空或回调为空。
- 所有回调都通过 `Loop::runNext()` 异步触发，包括 hosts 命中与缓存命中。
- `cancel()` 只取消指定查询；同一域名的其它等待者不受影响。

## 查询顺序与缓存

- **hosts**：每次 `query()` 先查内存中的 hosts 表；命中返回 `status=kSuccess`，`A` 记录 `ttl=0`（永久），不写入缓存。
- **TTL 缓存**：正结果按 A/CNAME 记录中的最小 TTL 缓存，clamp 到 `[min_ttl, max_ttl]`；任一条 TTL 为 0 则不缓存。
- **负缓存**：`kDomainError` 在 `negative_ttl > 0` 时缓存，避免短时间内重复查询不存在的域名。
- **并发合并**：相同域名的多个未完成查询只发一次上游请求，结果分发给所有等待者。
- **容量控制**：插入前清理过期项；超过 `max_cache_entries` 时淘汰最早到期项。

## hosts 文件

- `initialize()` 时加载 `Config::hosts_file`。
- 支持 `<ip> <hostname> [alias...]`、`#` 注释、一行多别名、同一域名多 IP。
- 域名大小写不敏感，末尾 `.` 被忽略；仅解析 IPv4，IPv6 行跳过。
- 文件变化后调用 `reloadHosts()`；重载失败时保留旧表并返回 false。

## 实现说明

- `Dns` 使用 pimpl：公共头文件只暴露接口与 `A`/`CNAME`/`Result` 等数据类型，成员变量全部隐藏在 `Dns::Impl` 中。
- `DnsRequest`、`DnsCache`、`HostsTable` 都是模块内部实现，不安装、不对外暴露；底层查询结果也使用公共的 `Result`。

## 使用示例

```cpp
tbox::dns::Dns dns(loop);
if (!dns.initialize()) {
    // 既没有可用 DNS 服务器，也没有 hosts 记录
    return;
}

dns.query("www.example.com",
    [] (const tbox::dns::Result &result, tbox::dns::Dns::Source source) {
        if (result.status != tbox::dns::Result::Status::kSuccess)
            return;

        for (const auto &a : result.a_vec)
            std::cout << a.ip.toString() << " ttl=" << a.ttl << std::endl;
    });
```

完整示例：`examples/dns/query`。

## 线程模型

- `initialize()`、`cleanup()`、`query()`、`cancel()`、`reloadHosts()` 都必须在 Loop 线程调用。
- 跨线程调用请先使用 `Loop::runInLoop()`。
- 回调中可以安全地再次 `query()`、`cancel()`，甚至析构 `Dns`。

## 限制

- 仅支持 IPv4 / A 记录；不处理 AAAA。
- 不做 CNAME 链主动跟随（服务器递归结果中的 CNAME 会原样返回）。
- 不支持 DoT / DoH、EDNS。
- 不做后台 TTL 预刷新，过期后由下一次查询触发。