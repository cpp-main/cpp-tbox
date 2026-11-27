# mdns

IPv4 mDNS (RFC 6762) / DNS-SD (RFC 6763) module for LAN service publication and discovery.

- No external dependency (no avahi/D-Bus).
- Single-threaded: everything runs in an `event::Loop`.
- Responder: probing, conflict detection/renaming, announcing, query answering (QU/known-answer), goodbye.
- Browser: PTR browse, SRV/TXT/A resolution, found/lost callbacks, TTL cache with refresh.

## Quick Start

```cpp
#include <tbox/mdns/mdns.h>

tbox::mdns::Mdns mdns(loop);
if (!mdns.initialize())
    return;

tbox::mdns::ServiceInfo info;
info.instance = "My Service";
info.type = "_myservice._tcp";
info.port = 8080;
mdns.publish(info);

mdns.browse("_myservice._tcp",
    [] (tbox::mdns::Mdns::BwsToken, const tbox::mdns::ServiceInstance &s) {
        // s.host, s.port, s.addrs, s.txt
    });
```

See `examples/mdns/publish` and `examples/mdns/browse`, and
`documents/modules/mdns.md` for the full API and limitations (IPv4 only in phase 1).

The browse example accepts an optional service type and model filter:

```bash
./browse                     # default demo type, no filter
./browse _ws._tcp            # all _ws instances, model printed
./browse _ws._tcp R2         # only devices whose model is R2 (client-side filter)
```

DNS-SD has no wildcard query; filtering by model is done in the callback using the
`model` TXT field or the `<sn>.<model>` instance suffix. See the docs for details.

## Test

```bash
make -C modules/mdns test ENABLE_ASAN=1
./.build/mdns/test
```