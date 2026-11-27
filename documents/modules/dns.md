# DNS Module

## What is it?

The `dns` module provides asynchronous domain-name resolution with the following lookup order:

1. `/etc/hosts`
2. TTL cache
3. DNS servers

Internally it contains the low-level `DnsRequest` helper (UDP DNS query for A/CNAME records), which
previously lived in the `network` module; it is no longer exposed publicly.

All logic runs in the `event::Loop` passed to the constructor; no extra threads are created.

## Dependencies

`network`, `eventx`, `event`, `util`, `base`.

## Header

```cpp
#include <tbox/dns/dns.h>    //! Dns facade
#include <tbox/dns/types.h>  //! A, CNAME, Result
```

## API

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
        std::vector<network::IPAddress> servers; //!< empty = read /etc/resolv.conf
        std::string hosts_file = "/etc/hosts";   //!< empty = disable hosts lookup
        bool     enable_cache = true;
        uint32_t min_ttl = 1;
        uint32_t max_ttl = 86400;
        uint32_t negative_ttl = 30;              //!< NXDOMAIN negative cache, 0 = off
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
    class Impl;          //!< members are hidden in the implementation
    Impl *impl_ = nullptr;
};
```

- `query()` returns a token; a null token means not initialized, empty domain, or empty callback.
- All callbacks are delivered asynchronously through `Loop::runNext()`, including hosts and cache hits.
- `cancel()` only removes the given waiter; other waiters for the same domain are unaffected.

## Lookup and caching

- **hosts**: checked first on every `query()`; a hit returns `status=kSuccess` with `ttl=0`
  (permanent) and is not stored in the TTL cache.
- **TTL cache**: successful answers are cached using the smallest A/CNAME TTL, clamped to
  `[min_ttl, max_ttl]`; a TTL of 0 disables caching for that answer.
- **Negative cache**: `kDomainError` is cached when `negative_ttl > 0`.
- **Coalescing**: concurrent queries for the same normalized domain share one upstream request.
- **Capacity**: expired entries are pruned before insertion; when full, the earliest-expiring entry
  is evicted.

## hosts file

- Loaded by `initialize()` from `Config::hosts_file`.
- Supports `<ip> <hostname> [alias...]`, `#` comments, multiple aliases per line, and multiple IPs
  for the same hostname.
- Hostnames are case-insensitive and a trailing `.` is ignored; only IPv4 is parsed, IPv6 lines are
  skipped.
- Call `reloadHosts()` after the file changes; a failed reload keeps the old table and returns false.

## Implementation notes

- `Dns` uses pimpl: the public header only exposes the interface and value types such as
  `A`/`CNAME`/`Result`; all members live in `Dns::Impl`.
- `DnsRequest`, `DnsCache` and `HostsTable` are internal implementation details and are not installed
  or exposed. The low-level requester also uses the public `Result` types.

## Example

```cpp
tbox::dns::Dns dns(loop);
if (!dns.initialize()) {
    // neither a DNS server nor any hosts entry is available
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

See `examples/dns/query`.

## Thread model

- `initialize()`, `cleanup()`, `query()`, `cancel()` and `reloadHosts()` must be called on the Loop
  thread.
- Use `Loop::runInLoop()` for cross-thread calls.
- It is safe to call `query()`, `cancel()`, or even destroy `Dns` from inside a callback.

## Limitations

- IPv4 / A records only; AAAA is not handled.
- CNAME chains are not followed actively (CNAMEs in a recursive answer are returned as-is).
- No DoT / DoH or EDNS.
- No background TTL refresh; expiry is handled on the next query.