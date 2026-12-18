# Architecture

Sailscale wraps the official Tailscale rather than reimplementing it.
There is no resident Sailscale controller daemon.

## What exists today

| Piece | Language | Role |
|-------|----------|------|
| `tailscale/` (bundled) | — | Pin + fetch a `tailscaled`/`tailscale` build to vendor into the RPM |
| `sailscale-ctl` | Go | Short-lived control binary; execs the bundled `tailscale` CLI's local features |
| `vpn-plugin/` | C | ConnMan VPN plugin (`sailscale.so`); supervises `tailscaled` and relays its state |
| `harbour-sailscale/` | C++/QML | Standalone Silica app; status, peers, login, and settings UI |
| `rpm/` | — | Build-ready RPM spec (built with `mb2`/the Sailfish SDK) |
| `packaging/` | — | The plugin `.conf` shipped by the package |

## How it fits together

```mermaid
flowchart LR
    APP[harbour-sailscale] -->|runs| CTL[sailscale-ctl]
    VPND[connman-vpnd] -->|loads| PLUGIN[sailscale.so]
    PLUGIN -->|spawns/stops| TSD[tailscaled]
    PLUGIN -->|polls status| CTL
    CTL -->|execs| CLI[tailscale CLI]
    CLI -->|LocalAPI over unix socket| TSD
    TSD -->|Tailscale control plane| TS[login.tailscale.com]
```

- `harbour-sailscale` is the standalone Silica app. It runs `sailscale-ctl`
  commands (up, down, login, logout, set, status, version) and parses their JSON
  output to display status, peers, and settings. It polls status every 2 seconds.
- `sailscale.so` is a supervisor + status relay loaded by `connman-vpnd`: it
  spawns `tailscaled` on connect and polls its state via `sailscale-ctl status`
  (the stable contract), mirroring it into connman's provider state so the OS
  shows the VPN and its 100.x address. It owns no tun device and reimplements no
  Tailscale logic.
- `sailscale-ctl` performs on-demand control (up/down/login/logout/set/status/version)
  by exec'ing the bundled `tailscale` CLI's local features; it does not speak the
  LocalAPI itself and is not a service. The control socket location is pinned to
  `/home/defaultuser/.local/share/sailscale/tailscaled.sock` by both the plugin and
  `tailscaled`'s own invocation, so the two agree; `sailscale-ctl --socket`
  targets it.
- Tailscale is bundled in the Sailscale RPM; `rpm/sailscale.spec` records where
  its binaries and the plugin files are installed.