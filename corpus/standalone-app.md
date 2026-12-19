# Standalone app (harbour-sailscale)

A Silica QML app that provides the native Sailfish OS interface for Sailscale.

## Role

The standalone app is the primary UI for Sailscale. It shows connection status,
peers, and settings. It communicates with `tailscaled` by running `sailscale-ctl`
commands and parsing their JSON output.

## Screens

| Screen | Purpose |
|--------|---------|
| Home | Online state, IP (100.x), key expiry countdown, self status, peer list |
| Login | Auth URL and QR code; waits for browser approval, then transitions to connected |
| Settings | Hostname, exit node picker, accept-routes toggle, MagicDNS toggle, logout |
| Advanced | Version info, network diagnostics, placeholders for deferred server features |
| Cover | Quick status view on the Sailfish home screen with connect/disconnect actions |

## Business rules

- Primary CTA reflects state: **Log in** → **Connecting** → **Connected** (with IP) → **Disconnect**.
- When another Tailscale app runs on the device (`sailscale-ctl conflict`),
  the home screen shows a warning and Connect is disabled until it stops.
- MagicDNS is **on** by default for a fresh install.
- Exit node default is **none**, but the app remembers the last-chosen node and
  offers a quick "use last exit node" action.
- Logout offers a wipe/keep-keys choice (default: wipe, for quick re-auth).
- Errors (auth timeout, network change, key expiry) appear **inline** on the
  relevant screen. Key events also trigger a Sailfish notification.
- Roaming and network changes re-establish the tunnel silently; the status shows
  "reconnecting" without user action.

## Communication

The app polls `sailscale-ctl status` every 2 seconds to stay current. Settings
changes call `sailscale-ctl set` with the relevant flags. The app never talks to
the LocalAPI directly — all Tailscale logic is delegated through `sailscale-ctl`
to the bundled CLI and `tailscaled`.

## Out of scope

- Tailnet-wide ACL/policy management (device-local controls only).
- Server roles (subnet router, exit node hosting), ACL tags, and Tailscale SSH
  are deferred; the Advanced screen shows disabled placeholders.
