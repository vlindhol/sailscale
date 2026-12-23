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
| Login | Control server field (empty means Tailscale), then Log in; shows the auth URL and QR code; waits for browser approval, then transitions to connected |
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

## Control server

The user can log in to a Headscale server or another control server instead of
Tailscale. The Login page and the Settings page have a "Control server" field. The
app saves the value (empty means the default Tailscale server). A value without a
scheme gets `https://`. The app passes the value to `sailscale-ctl login
--login-server`. The server applies at login only. To change it for a registered
node, log out first.

## Communication

The app reads the connection state from ConnMan (`net.connman`, service
`vpn_tailscale_sailscale`) every 2 seconds. This costs one D-Bus call and needs no daemon.

- **Idle** (the user did not connect): the app shows "Disconnected". It does not run
  `sailscale-ctl status`, because no `tailscaled` runs and the call can only fail.
  It runs `sailscale-ctl conflict` to find out if another Tailscale blocks Connect.
- **Connecting or connected**: the app also polls `sailscale-ctl status` for peers, the
  IP, the login state, and key expiry.
- **Connect and Disconnect** call `Connect` and `Disconnect` on the ConnMan
  service (`net.connman.Service`). The plugin starts and stops `tailscaled`. The app cannot start the
  daemon itself.
- **Failed polls** are not errors. Errors come from a failed user action
  (connect, login, set), a ConnMan `failure` state, or a `sailscale-ctl` that
  does not start.

## App state and errors

The app keeps all of its state in one place (`src/appstate.h`). Each input is
an event: a user action, a ConnMan state, or a `sailscale-ctl` result. One
function (`reduce`) applies an event and gives the new state and the effects,
for example a command to run or a notification to show. The rules are in this
function only, and unit tests examine them (`harbour-sailscale/tests`).

The rules for errors:

- Each user action clears the error.
- Polls and other system events never clear the error.
- A notification shows only when the error text changes.

As a result, a repeated failure shows one notification. After a new user
action, the same failure shows a notification again. The key expiry warning
also shows once, when the key starts to expire soon.

When Connect fails, the app gives the reason. The plugin's error code does not
get to the app, because ConnMan gives only a general error. So the app uses
what it knows when the failure comes:

- Another Tailscale runs (from `sailscale-ctl conflict`).
- The login is not complete (`sailscale-ctl status` gave `NeedsLogin`).
- ConnMan did not permit the call (`net.connman.Error.PermissionDenied`).
- Other errors: the D-Bus error. The message also tells the user to stop
  other Tailscale apps, because the sandbox can hide them from the app.

The Settings page shows one general message for all failures.

Settings changes call `sailscale-ctl set` with the relevant flags. The app never talks
to the LocalAPI directly. All Tailscale logic goes through `sailscale-ctl` to the
bundled CLI and `tailscaled`.

The app runs in a sailjail sandbox. `packaging/Sailscale.permission` allows
`sailscale-ctl`, `sailscale-tailscale`, the socket directory, and D-Bus calls to
`net.connman`. The app has the `privileged` group (all Silica apps get it from
the booster). ConnMan needs this group for `Connect` and `Disconnect`.

## Checks in CI

CI compiles every QML file of the app and the Settings page (`ci/qml/check.sh`).
Stub `Sailfish.Silica` and `Nemo.DBus` modules in `ci/qml/stubs` replace the
real modules. The check fails on a syntax error, an unknown type, an unknown
property, or syntax that Qt 5.6 (Sailfish OS) does not have. When the code uses
a new Silica type or property, add it to the stubs. The check does not run the
pages and does not check D-Bus calls.

CI also runs the unit tests for the app state (`harbour-sailscale/tests`).

## Out of scope

- Tailnet-wide ACL/policy management (device-local controls only).
- Server roles (subnet router, exit node hosting), ACL tags, and Tailscale SSH
  are deferred; the Advanced screen shows disabled placeholders.
