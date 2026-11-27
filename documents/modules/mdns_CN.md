# mDNS / DNS-SD 模块（mdns）

## 这是什么？

`mdns` 模块实现 mDNS（RFC 6762）与 DNS-SD（RFC 6763）的 IPv4 子集，用于局域网内服务的发布与发现，不依赖 avahi/D-Bus 等外部组件。

- **Responder**：发布/更新/撤销服务（`PTR`/`SRV`/`TXT`/`A`），包含 probing、冲突检测与自动改名、announcing、goodbye。
- **Browser**：按服务类型浏览，解析 `SRV`/`TXT`/`A`，回调 `found`/`lost`，并按 TTL 缓存与刷新。

所有逻辑运行在同一个 `event::Loop` 线程内，不创建额外线程。

## 依赖关系

`event`、`network`、`util`、`base`。

## 头文件

```cpp
#include <tbox/mdns/mdns.h>
```

## 核心接口

```cpp
struct ServiceInfo {
    std::string instance;          // 实例名（单个 label，UTF-8，<=63 字节）
    std::string type;              // "_http._tcp" 或 "_http._tcp.local"
    std::string domain = "local";
    std::string host;              // 空 = 使用模块主机名
    uint16_t port = 0;
    std::vector<std::pair<std::string,std::string>> txt;
    uint32_t ttl = 0;              // 0 = 使用默认 TTL
};

struct ServiceInstance {           // 发现结果
    std::string instance, type, domain, host, full_name;
    std::vector<network::IPAddress> addrs;
    uint16_t port;
    std::vector<std::pair<std::string,std::string>> txt;
    uint32_t ttl;
};

class Mdns {
  public:
    struct Config { /* hostname、interfaces、TTL、tick/查询间隔等 */ };

    explicit Mdns(event::Loop *wp_loop);
    bool initialize(const Config &cfg = Config());
    void cleanup();
    bool setHostname(const std::string &hostname);

    PubToken    publish(const ServiceInfo &info);
    bool        updateService(PubToken token, const ServiceInfo &info);
    bool        withdrawService(PubToken token);

    BwsToken    browse(const std::string &type,
                       const FoundCallback &on_found,
                       const LostCallback  &on_lost = nullptr,
                       const std::string &domain = "local");
    bool        stopBrowse(BwsToken token);

    bool        resolve(const std::string &full_name, const ResolveCallback &cb);
};
```

- `initialize()` / `cleanup()` 遵循模块惯例，可重复调用。
- `PubToken`/`BwsToken` 为 `cabinet::Token`，失效后相关接口返回 false。
- `withdrawService()`（或 `cleanup()`）会发送 mDNS goodbye（`TTL=0`）。
- 浏览回调在 Loop 线程触发；`found` 每个实例只回调一次，`lost` 在 PTR 消失（goodbye 或 TTL 到期）时回调。

## 使用示例

### 发布服务

```cpp
Mdns mdns(loop);
Mdns::Config cfg;
// cfg.interfaces = {"eth0"};   // 空 = 所有支持组播的非 lo 网卡
if (!mdns.initialize(cfg))
    return;

ServiceInfo info;
info.instance = "cpp-tbox demo";
info.type = "_tbox-demo._tcp";
info.port = 12345;
info.txt = {{"path", "/"}, {"version", "1.0"}};

auto token = mdns.publish(info);   // probing -> announcing -> running
```

### 浏览服务

```cpp
auto browse_token = mdns.browse("_tbox-demo._tcp",
    [] (Mdns::BwsToken, const ServiceInstance &s) {
        // s.host、s.port、s.addrs、s.txt
    },
    [] (Mdns::BwsToken, const ServiceInstance &s) {
        // 服务消失
    });
```

完整示例：`examples/mdns/publish`、`examples/mdns/browse`。

### 按 model 筛选（客户端过滤）

DNS-SD 没有通配符查询，无法直接查 `*.<model>._ws._tcp.local`；一次 `_ws._tcp.local` 的 PTR 查询会返回**全部**实例，因此按型号筛选需在客户端完成：

```cpp
const std::string want_model = "R2";

mdns.browse("_ws._tcp",
    [&] (Mdns::BwsToken, const ServiceInstance &s) {
        // 优先取 TXT 字段；退化时按 <sn>.<model> 取实例名后缀
        std::string model;
        for (const auto &kv : s.txt) {
            std::string key = kv.first;
            for (char &ch : key) ch = static_cast<char>(std::tolower(ch));
            if (key == "model") model = kv.second;
        }
        if (model.empty()) {
            auto pos = s.instance.rfind('.');
            if (pos != std::string::npos)
                model = s.instance.substr(pos + 1);
        }
        if (model != want_model)
            return;

        // 使用 s.host / s.addrs / s.port
    });
```

注意：

- `<sn>.<model>` 必须编码为**一个 DNS label**（标准文本形式为 `sn\.model._ws._tcp.local`）。`ServiceInstance::instance` 是原始 label（如 `SN1.R2`），而 `full_name` 会把点转义（`SN1\.R2._ws._tcp.local`）。
- 若 SN 本身可能包含 `.`，优先使用 TXT 的 `model` 字段。
- 设备数量很大时，可改用 DNS-SD 子类型：发布 `_<model>._sub._ws._tcp.local` 并直接浏览该名字，由 responder 侧完成过滤。当前 `ServiceInfo::subtypes` 仅预留，一期未实现。

示例用法：

```bash
./browse _ws._tcp R2     # 只显示 model 为 R2 的设备
./browse _ws._tcp        # 显示全部 _ws 实例，并附带 model
```

## 配置说明

| 字段 | 默认值 | 说明 |
|------|--------|------|
| `hostname` | 系统主机名 | 以 `<hostname>.local` 发布 |
| `interfaces` | 自动 | 空表示选取所有 `UP | MULTICAST` 的非 lo 网卡；测试时可指定 `{"lo"}` |
| `host_record_ttl` | 120 s | `A`/`SRV` 的 TTL |
| `service_record_ttl` | 4500 s | `PTR`/`TXT` 的 TTL |
| `query_start_interval` / `query_max_interval` | 1 s / 60 s | 浏览查询退避 |
| `ignore_local_packets` | false | 置 true 时忽略源地址为本机的报文（会同时屏蔽同机其它实例） |
| `check_ttl_255` | true | 校验组播报文 IP TTL 是否为 255 |
| `cache_max_keys` | 1024 | 记录缓存的键上限，超出后丢弃新键 |
| `cache_max_records_per_key` | 8 | 同一键下的记录数上限 |

## 一期范围与限制

- 仅 IPv4（`224.0.0.251:5353`）；IPv6（`ff02::fb`/`AAAA`）仅预留。
- 未实现服务子类型（`_sub._sub._type`）与广域 DNS-SD。
- 已实现 known-answer 抑制、probe tie-break、仅 Probe 阶段的冲突改名，以及重复问题去重与组播应答限速。
- 浏览/解析回调内可以安全调用 `stopBrowse()`、`cleanup()`；实际的删除会延迟到回调返回后执行。
- 通过 `SO_REUSEADDR`/`SO_REUSEPORT` 可与其他 mDNS responder 共享端口，但生产环境同一主机上建议只保留一个 responder。若已运行 avahi-daemon，通常应由 avahi 承担该角色。

## 测试

- 单元测试：`dns_name_test`、`dns_record_test`、`dns_message_test`、`record_cache_test`、`query_sender_test`、`responder_test`、`browser_test`（注入时间/报文，不依赖真实网络）。
- 集成测试：`mdns_test.cpp` 在回环上运行两个 `Mdns` 实例；组播不可用时自动跳过。

```bash
make -C modules/mdns test ENABLE_ASAN=1
./.build/mdns/test
```