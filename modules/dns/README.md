# dns

Caching domain-name resolver for IPv4.

- Lookup order: `/etc/hosts` -> TTL cache -> DNS server.
- The hosts file is loaded at `initialize()` and can be refreshed with `reloadHosts()`.
- DNS results are cached according to their TTL (with configurable lower/upper bounds).
- NXDOMAIN can be negatively cached (`negative_ttl`, default 30s).
- Concurrent queries for the same domain share a single upstream DNS request.
- Everything runs in the `event::Loop` passed to the constructor; callbacks are always asynchronous.

Public headers are `dns.h` (the `Dns` facade) and `types.h` (`A`, `CNAME`, `Result`).
`DnsRequest`, `DnsCache` and `HostsTable` are internal implementation details;
`Dns` itself uses pimpl, so its members are not exposed.

## Quick Start

```cpp
#include <tbox/dns/dns.h>

tbox::dns::Dns dns(loop);
if (!dns.initialize())
    return;

dns.query("www.example.com",
    [] (const tbox::dns::Result &result, tbox::dns::Dns::Source source) {
        if (result.status != tbox::dns::Result::Status::kSuccess)
            return;
        for (const auto &a : result.a_vec)
            std::cout << a.ip.toString() << " ttl=" << a.ttl << std::endl;
    });
```

Inspect the returned `Source` to know whether the answer came from hosts, the cache, or a live DNS request.

See `examples/dns/query`, and `documents/modules/dns.md` for the full API and limitations (IPv4/A records only).

## Test

```bash
make modules test ENABLE_ASAN=1
./.build/dns/test
```

The cache and hosts parsing tests are fully offline; the DNS integration tests use public resolvers
(`114.114.114.114` / `8.8.8.8`), consistent with the existing test style.