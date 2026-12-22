# sailscale-ctl

The short-lived Go control binary that drives the bundled `tailscaled`.

## Role

- Runs on demand and exits. It is not a service.
- It is a thin shim over the bundled `tailscale` CLI. Every command execs the
  CLI's local features and translates their output. It does not talk to the
  LocalAPI itself and owns no Tailscale logic.

## Command → CLI mapping

| Command | Delegates to |
|---------|--------------|
| `up` | `tailscale up` |
| `down` | `tailscale down` |
| `login` | `tailscale up --json` (interactive auth, returns the auth URL). `--login-server URL` selects a control server such as Headscale; the URL must start with `https://` or `http://`. |
| `logout` | `tailscale logout` (`--purge` removes state, `--keep-keys` preserves keys) |
| `set` | `tailscale set` (exit node, routes, DNS, hostname) |
| `status` | `tailscale status --json` (parsed, re-emitted) |
| `version` | `tailscale version --json` (parsed, re-emitted) |
| `conflict` | none (checks the device itself, see below) |

## Business rules

- The bundled CLI is at `--tailscale PATH` (default `/usr/bin/sailscale-tailscale`,
  the RPM-installed rename).
- `--socket PATH` targets a specific `tailscaled` control socket. The flag is
  forwarded to the CLI for all commands. The ConnMan plugin runs `tailscaled`
  on a non-default socket. If omitted, `sailscale-ctl` uses that same socket,
  found under the home directory of the device owner (UID 100000).
- `login` streams output so the caller (the standalone app) can capture the
  auth URL as it appears.
- `logout` signs the device out of the tailnet:
  - `--purge`: removes the state file (`tailscaled.state`) for fresh re-auth.
  - `--keep-keys`: preserves local keys for quick re-auth.
- `set` passes through flags for exit node, accept-routes, accept-dns (MagicDNS),
  and hostname configuration.
- `conflict` prints `{"otherTailscale": true|false}`. It is true when another
  Tailscale runs on the device: the `tailscale0` interface exists, or a daemon
  answers on `/run/tailscale/tailscaled.sock`. Sailscale uses neither of these
  defaults, so they always belong to another install (such as
  `harbour-tailscale`). A leftover socket file with no daemon does not count.
- `status`, `version` emit stable JSON. Only the fields Sailscale surfaces are
  kept. Consumers (including the ConnMan plugin and standalone app) do not
  depend on the CLI's text output, which Tailscale marks as subject to change.
- The CLI's JSON schemas live under `testdata/` and are pinned by tests. CI
  re-runs them when the bundled Tailscale version changes.

## Boundary rule

`sailscale-ctl` owns no Tailscale logic: no peer negotiation, DERP, WireGuard,
routing, or DNS. All of that lives in the bundled `tailscaled`. Every action
here is delegated to the bundled CLI.
