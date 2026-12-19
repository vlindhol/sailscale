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

- Status is read by running `sailscale-ctl status` and parsing its JSON
  output. The Settings page polls every 5 seconds while visible.
- When another Tailscale app runs on the device (`sailscale-ctl conflict`),
  the page shows a warning and Connect is disabled until it stops.
- Connect/Disconnect calls the ConnMan VPN D-Bus interface
  (`net.connman.vpn.Connection` on `/net/connman/vpn/connection/sailscale`).
- The status shown matches the standalone app and the connectivity UI: they all
  read from the same source (`tailscaled` via `sailscale-ctl status`).
- The "Open Sailscale" link launches the standalone app via a `sailscale://` URL.

## Boundary rule

The Settings page owns no Tailscale logic. It is a thin view over `sailscale-ctl`
status output and ConnMan's D-Bus API.
