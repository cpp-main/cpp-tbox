# mDNS / DNS-SD Module (mdns)

## What is it?

The `mdns` module implements a subset of mDNS (RFC 6762) and DNS-SD (RFC 6763) for IPv4, providing LAN service publication and discovery without any external dependency (no avahi/D-Bus).

- **Responder**: publish/update/withdraw services (`PTR`/`SRV`/`TXT`/`A`), with probing, conflict detection/renaming, announcing and goodbye.
- **Browser**: browse a service type, resolve `SRV`/`TXT`/`A`, report `found`/`lost`, and cache records with TTL-based refresh.

All work runs in a single `event::Loop` thread; no extra threads are created.

## Dependencies

`event`, `network`, `util`, `base`.

## Header Files

```cpp
#include <tbox/mdns/mdns.h>
```

## Core API

```cpp
struct ServiceInfo {
    std::string instance;          // "Living Room Speaker" (single label, <=63 bytes)
    std::string type;              // "_http._tcp" or "_http._tcp.local"
    std::string domain = "local";
    std::string host;              // empty = module hostname
    uint16_t port = 0;
    std::vector<std::pair<std::string,std::string>> txt;
    uint32_t ttl = 0;              // 0 = default TTL
};

struct ServiceInstance {           // discovery result
    std::string instance, type, domain, host, full_name;
    std::vector<network::IPAddress> addrs;
    uint16_t port;
    std::vector<std::pair<std::string,std::string>> txt;
    uint32_t ttl;
};

class Mdns {
  public:
    struct Config { /* hostname, interfaces, TTLs, tick/query intervals, ... */ };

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

- `initialize()` / `cleanup()` follow the usual module lifecycle and are idempotent.
- `PubToken`/`BwsToken` are `cabinet::Token`; stale tokens are rejected.
- Call `withdrawService()` (or `cleanup()`) to send mDNS goodbye (`TTL=0`).
- Browse callbacks fire on the loop thread; `found` is reported once per instance, `lost` when the PTR disappears (goodbye or TTL expiry).

## Usage

### Publish a service

```cpp
Mdns mdns(loop);
Mdns::Config cfg;
// cfg.interfaces = {"eth0"};   // empty = all multicast-capable non-loopback interfaces
if (!mdns.initialize(cfg))
    return;

ServiceInfo info;
info.instance = "cpp-tbox demo";
info.type = "_tbox-demo._tcp";
info.port = 12345;
info.txt = {{"path", "/"}, {"version", "1.0"}};

auto token = mdns.publish(info);   // probing -> announcing -> running
```

### Browse a service type

```cpp
auto browse_token = mdns.browse("_tbox-demo._tcp",
    [] (Mdns::BwsToken, const ServiceInstance &s) {
        // s.host, s.port, s.addrs, s.txt
    },
    [] (Mdns::BwsToken, const ServiceInstance &s) {
        // service lost
    });
```

Full examples: `examples/mdns/publish`, `examples/mdns/browse`.

### Filter devices by model (client side)

DNS-SD has no wildcard query: you cannot query `*.<model>._ws._tcp.local`. A PTR query for `_ws._tcp.local` returns **all** instances, so a model filter is applied by the client:

```cpp
const std::string want_model = "R2";

mdns.browse("_ws._tcp",
    [&] (Mdns::BwsToken, const ServiceInstance &s) {
        // Prefer the TXT field; fall back to the <sn>.<model> instance suffix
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

        // use s.host / s.addrs / s.port
    });
```

Notes:

- `<sn>.<model>` must be encoded as **one DNS label** (standard textual form: `sn\.model._ws._tcp.local`). `ServiceInstance::instance` is the raw label (`SN1.R2`), while `full_name` escapes dots (`SN1\.R2._ws._tcp.local`).
- Prefer the TXT `model` field when the serial number may itself contain dots.
- For large fleets the scalable alternative is a DNS-SD subtype: publish `_<model>._sub._ws._tcp.local` and browse that name instead of filtering locally. `ServiceInfo::subtypes` is reserved but not implemented in phase 1.

Example usage:

```bash
./browse _ws._tcp R2     # only devices whose model is R2
./browse _ws._tcp        # all _ws instances, with model printed
```

## Configuration notes

| Field | Default | Description |
|------|---------|-------------|
| `hostname` | system hostname | published as `<hostname>.local` |
| `interfaces` | auto | empty selects all `UP | MULTICAST` non-loopback interfaces; `{"lo"}` can be used for local tests |
| `host_record_ttl` | 120 s | TTL for `A`/`SRV` |
| `service_record_ttl` | 4500 s | TTL for `PTR`/`TXT` |
| `query_start_interval` / `query_max_interval` | 1 s / 60 s | browse query backoff |
| `ignore_local_packets` | false | set true to ignore packets from local addresses (this also hides other instances on the same host) |
| `check_ttl_255` | true | verify multicast packets have IP TTL 255 |
| `cache_max_keys` | 1024 | maximum number of cache keys; new keys are dropped beyond this |
| `cache_max_records_per_key` | 8 | maximum records kept per cache key |

## Scope and limitations (phase 1)

- IPv4 only (`224.0.0.251:5353`); IPv6 (`ff02::fb`/`AAAA`) is reserved but not implemented.
- Service subtypes (`_sub._sub._type`) and wide-area DNS-SD are not implemented.
- Known-answer suppression, probe tie-breaking, probe-only conflict renaming, duplicate-question deduplication and multicast response rate limiting are implemented.
- `stopBrowse()` and `cleanup()` may be called from browse/resolve callbacks; the actual deletion is deferred until the callback returns.
- The socket is shared with other mDNS responders via `SO_REUSEADDR`/`SO_REUSEPORT`, but in production only one responder per host should publish the same names. When avahi-daemon is present it is usually the host's responder.

## Testing

- Unit tests: `dns_name_test`, `dns_record_test`, `dns_message_test`, `record_cache_test`, `query_sender_test`, `responder_test`, `browser_test` (all injected time/packets, no real network).
- Integration: `mdns_test.cpp` runs two `Mdns` instances on loopback; it is skipped automatically if multicast is unavailable.

```bash
make -C modules/mdns test ENABLE_ASAN=1
./.build/mdns/test
```