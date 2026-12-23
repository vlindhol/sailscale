# Settings-app integration

A lightweight Sailscale entry in the Sailfish OS Settings app. It shows status,
lets users connect/disconnect, and links to the standalone app for advanced
configuration.

## Role

- Provides quick access to Sailscale state without opening the full app.
- Appears under Connectivity in Settings (`system_settings/connectivity/sailscale`).
- Does **not** duplicate the full settings UI; advanced configuration stays in the
  standalone Sailscale app.

## Files

| File | Installed to |
|------|--------------|
| `settings-plugin/sailscale.json` | `/usr/share/jolla-settings/entries/sailscale.json` |
| `settings-plugin/SailscaleSettings.qml` | `/usr/share/jolla-settings/pages/sailscale/SailscaleSettings.qml` |

## Business rules

- The page reads the VPN as a ConnMan service: `net.connman` at
  `/net/connman/service/vpn_tailscale_sailscale` (the name comes from `Host` and
  `Domain` in `vpn-plugin/sailscale.config`; CI makes sure that they agree). It polls `Service.GetProperties` every
  5 seconds while visible.
- The page shows the service state (`ready` or `online` is connected; `association` or
  `configuration` is connecting; `failure`; `idle`) and the `IPv4` address. It does
  not run `sailscale-ctl`: QML on Sailfish OS cannot start processes.
- Connect/Disconnect calls `net.connman.Service` on that path. `connman-vpnd` refuses
  `Connect` on its own `net.connman.vpn.Connection` objects, even for root.
  Connect can wait for the login and then time out, so the page checks the state
  after the call.
- If the connection fails, or ConnMan refuses the connect call, the page shows a message. A
  failure can mean that login is needed or that another Tailscale app runs on the
  device (see the conflict rule in `connman-vpn-plugin.md`).
- If no connection exists, the page shows "Not set up" and disables Connect.
- Peers, login, and exit nodes are only in the standalone app. The page links to it
  with a `sailscale://` URL.

## Boundary rule

The Settings page owns no Tailscale logic. It is a thin view over ConnMan's VPN
D-Bus API.
