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
| `login` | `tailscale login` (auth URL parsed from stderr, re-emitted as JSON) |
| `logout` | `tailscale logout` (with `--purge`: removes local state and keys) |
| `status` | `tailscale status --json` (parsed, re-emitted) |
| `version` | `tailscale version --json` (parsed, re-emitted) |

## Business rules

- The bundled CLI is at `--tailscale PATH` (default `/usr/bin/sailscale-tailscale`,
  the RPM-installed rename).
- `--socket PATH` targets a specific `tailscaled` control socket. The flag is
  forwarded to the CLI for all commands. The ConnMan plugin runs `tailscaled`
  on a non-default socket. If omitted, the CLI uses its own default socket.
- `login` runs `tailscale up --json --timeout=5s` and parses the structured
  JSON output. The CLI emits a JSON block with `AuthURL` when login is needed.
  The 5-second timeout lets the CLI print the auth URL before we return; actual
  browser approval happens asynchronously. The UI renders the URL as a link and
  a QR code. The caller polls `status` to detect when the user approves the
  device.
- `logout` signs the device out of the tailnet. If `--purge` is set, the state
  file (`tailscaled.state`) is removed. Re-auth then creates a fresh node
  identity.
- `status`, `version`, and `login` emit stable JSON. Only the fields Sailscale
  surfaces are kept. Consumers (including the ConnMan plugin) do not depend on
  the CLI's text output, which Tailscale marks as subject to change.
- The CLI's JSON schemas live under `testdata/` and are pinned by tests. CI
  re-runs them when the bundled Tailscale version changes.

## Boundary rule

`sailscale-ctl` owns no Tailscale logic: no peer negotiation, DERP, WireGuard,
routing, or DNS. All of that lives in the bundled `tailscaled`. Every action
here is delegated to the bundled CLI.