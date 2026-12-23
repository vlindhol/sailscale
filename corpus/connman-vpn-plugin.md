# ConnMan VPN plugin

The shared library (`sailscale.so`) that makes Tailscale appear as a first-class
VPN provider in the Sailfish OS networking stack. It is loaded into `connman-vpnd`
(the `net.connman.vpn` D-Bus service).

## Role

- A **supervisor + status relay** between connman-vpnd (network lifecycle) and the
  bundled `tailscaled`. It does **not** own the tunnel device.
- On `connect()` it spawns `tailscaled` (via `connman_task`) pointed at the state
  and socket paths under `<owner home>/.local/share/sailscale/`.
- On `disconnect()` it stops `tailscaled`.
- It polls `sailscale-ctl --socket ... status` and mirrors `tailscaled`'s
  self-reported state into connman-vpnd's vocabulary (address, `ready`/`failure`),
  so the OS shows "VPN ready" with the 100.x address.

## Business rules

- `tailscaled` runs as root. It needs `CAP_NET_ADMIN` for the tun device and the
  routes. On this platform the groups `net_admin` and `inet` do not give a normal user
  that capability: the daemon started as the device owner, had no capabilities, and
  failed with `tstun.New: operation not permitted`. The plugin config
  `/etc/connman/vpn-plugin/sailscale.conf` uses the section `[DACPrivileges]` (any
  other section name is ignored) with `User = root`.
- The plugin creates the state directory in the home of the device owner (UID 100000)
  and gives it to the owner. After tailscaled answers, the plugin runs
  `sailscale-ctl set --operator=<owner>`. Then the app and `sailscale-ctl` (they run as
  the owner) can change settings and log in. tailscaled runs as root, so it accepts
  only root or its operator for changes.
- Provider identity is `sailscale`; the provider provisioning `.config` uses
  `Type = sailscale`, which must match the name passed to `vpn_register()`.
- `Host` and `Domain` in the provisioning `.config` have no meaning for
  Tailscale. But ConnMan makes the service path from them
  (`vpn_<Host>_<Domain>`), and the app and the Settings page use this path.
  CI (`ci/check-connman-path.sh`) fails if the values and the path do not agree.
- Tailscale owns its own tun and route table; the plugin sets `VPN_FLAG_NO_TUN`
  so connman-vpnd never creates or hands off a tun device. It runs a daemon
  (`tailscaled`), so `VPN_FLAG_NO_DAEMON` is intentionally not set.
- The tun interface is named `sailscale0`, not Tailscale's default
  `tailscale0`, so it never clashes with another Tailscale install.
- Before it starts `tailscaled`, `connect()` runs `sailscale-ctl conflict`. If
  another Tailscale runs on the device, the connection fails and the daemon is
  not started. Two Tailscale daemons use the same routing table and rules, so
  running both could break the network for both of them.
- The plugin reimplements no Tailscale logic — no peer negotiation, DERP,
  WireGuard, routing, or DNS. All of that lives in `tailscaled`.
- The plugin compiles against ConnMan's installed plugin header
  `<connman/vpn/plugins/vpn.h>` (`BuildRequires: connman-devel`), not against a
  private ConnMan source-tree include.
- Connect/disconnect maps: ConnMan → plugin `connect()`/`disconnect()` →
  `tailscaled` up/down.
- Clients start and stop the VPN with `Connect` and `Disconnect` on the ConnMan
  service (`net.connman.Service`, path `/net/connman/service/vpn_tailscale_sailscale`).
  `connman-vpnd` refuses these calls on its own `Connection` objects.
- Tailscale's state is mirrored into `Connection.State` (`idle` → `ready`/
  `failure`), so the OS reflects status and can auto-connect on network change
  or roaming.

## Boundary rule

The plugin owns no Tailscale logic and parses no third-party JSON. Its only
transport to `tailscaled` state is `sailscale-ctl --socket ... status`, which
emits Sailscale's own stable `status` contract; the plugin reads the `state`
string and the first `tailscaleIPs` entry with json-c. The CLI's
"subject to change" JSON schema is owned by `sailscale-ctl`'s translation layer
(`internal/schema`) alone, not by the plugin.

## Testability

The status parsing (`state` string → enum, plus json-c extraction of the
first `tailscaleIPs`) is split out into a pure module, `sailscale-status.[ch]`,
that depends only on GLib and json-c — no ConnMan, D-Bus, or spawning. It is
unit-tested by `sailscale-status-test.c`, built and run with the `vpn-plugin/`
Makefile (`make test`), and exercised by CI. The daemon-supervisor logic in
`sailscale.c` (spawning via `connman_task`, provider-state transitions) is not
unit-tested; it requires the ConnMan/Sailfish SDK and is covered by on-device
verification instead.