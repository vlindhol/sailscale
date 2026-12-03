# Sailscale ConnMan VPN plugin

This directory builds the Sailscale ConnMan VPN plugin (`sailscale.so`), the
shared library that `connman-vpnd` loads to make Tailscale appear as a
first-class VPN provider on Sailfish OS.

The plugin is a thin **supervisor + status relay** between `connman-vpnd` and
the bundled `tailscaled`. It owns no tun device and reimplements no Tailscale
logic — see `../../corpus/connman-vpn-plugin.md` for the full picture.

## Files

| File | Purpose |
|------|---------|
| `sailscale.c` | The plugin: `connect()` spawns `tailscaled`, `disconnect()` stops it, and a poller relays its state via `sailscale-ctl status`. |
| `sailscale-status.[ch]` | Pure status-parsing logic (glib/json-glib only), unit-tested. |
| `sailscale-status-test.c` | Unit tests for `sailscale-status` (run with `make test`). |
| `Makefile` | Builds and runs the `sailscale-status` unit tests. |
| `sailscale.config` | Provider provisioning file, installed to `/var/lib/connman-vpn/`. |

The plugin is compiled (as part of the RPM build) against ConnMan's **installed**
plugin header `<connman/vpn/plugins/vpn.h>`, provided by `connman-devel` — the
same mechanism external Sailfish VPN plugins use. See `../rpm/sailscale.spec`
for the exact build command and `BuildRequires`.

## How ConnMan VPN plugins work

ConnMan (the Sailfish OS connection manager) runs a dedicated daemon,
`connman-vpnd`, for VPNs. VPNs are provided by loadable `.so` plugins that
register a `struct vpn_driver` with a `connect()` / `disconnect()` / `notify()`
interface. The plugin is the link between `connman-vpnd` (network lifecycle)
and a helper binary (the actual tunnel).

This project starts from the official Sailfish OS ConnMan, whose VPN model is
documented below. The closest in-tree reference plugin is `openvpn.c`.

## Links

### Official Sailfish OS developer docs

- [VPN daemon overview](https://sailfishos.org/develop/docs/connman/vpn-overview.html) — how `connman-vpnd`, the Manager/Connection/Agent D-Bus interfaces, and plugins fit together.
- [Plugin programming interface](https://sailfishos.org/develop/docs/connman/plugin-api.html) — `CONNMAN_PLUGIN_DEFINE` and the plugin init/exit model.
- [VPN configuration file format](https://sailfishos.org/develop/docs/connman/vpn-config-format.html) — the `.config` provider provisioning format (`Type`, `Host`, `Domain`, …).
- [VPN connection API](https://sailfishos.org/develop/docs/connman/vpn-connection-api.html) — the `net.connman.vpn.Connection` states (`idle`, `ready`, `failure`, …) and properties the OS surface.
- [VPN agent API](https://sailfishos.org/develop/docs/connman/vpn-agent-api.html) — the credential-prompting agent Sailscale intentionally does not use.

### Sailfish OS ConnMan source (authoritative reference)

- [connman](https://github.com/sailfishos/connman) — the Sailfish OS fork of ConnMan.
- [`vpn/plugins/vpn.h`](https://github.com/sailfishos/connman/blob/master/connman/vpn/plugins/vpn.h) — the `struct vpn_driver` interface and `VPN_FLAG_*` flags our plugin implements.
- [`vpn/vpn-provider.h`](https://github.com/sailfishos/connman/blob/master/connman/vpn/vpn-provider.h) — provider state/error enums and the `vpn_provider_*` helpers.
- [`vpn/plugins/openvpn.c`](https://github.com/sailfishos/connman/blob/master/connman/vpn/plugins/openvpn.c) — the canonical in-tree plugin to model a new one on.

### Upstream ConnMan reference

- [ConnMan VPN docs (`doc/`)](https://github.com/chewitt/connman/tree/master/doc) — `vpn-overview.txt`, `vpn-provider.txt`, `vpn-config-format.txt`, and the plugin API text docs.
- [ConnMan VPN plugin API (`vpn/plugins/vpn.h`)](https://github.com/chewitt/connman/blob/master/vpn/plugins/vpn.h) — the same `vpn_driver` interface, in the upstream tree.

### Community examples

- [connman-plugin-vpn-wireguard](https://github.com/javitonino/connman-plugin-vpn-wireguard) — a third-party Sailfish OS VPN plugin, useful as a real-world build/package example.