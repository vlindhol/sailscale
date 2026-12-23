# Sailscale standalone app

A Silica QML app for Sailfish OS that provides a native UI for Sailscale.

## Features

- **Home screen**: Online state, IP (100.x), key expiry, self status, peer list
- **Login**: Auth URL and QR code, waiting-for-approval state
- **Settings**: Hostname, exit node, accept routes, MagicDNS, logout
- **Advanced**: Version info, network diagnostics, placeholders for future features
- **Cover**: Quick status view and connect/disconnect actions

## Building

The app is part of the `sailscale` RPM. `rpm/sailscale.spec` in the repository
root builds it with qmake. Build the RPM from the repository root with the
Sailfish SDK:

```bash
mb2 --target SailfishOS-5.0.0.21-aarch64 build
```

CI builds the RPM with the coderus/github-sfos-build GitHub Action.

## Dependencies

- `sailscale-ctl` and `tailscaled`, from the same RPM
- `sailfishsilica-qt5`

## Architecture

```
harbour-sailscale
├── src/
│   ├── main.cpp                 # App entry point
│   ├── appstate.*               # App state, events, and the rules (reduce)
│   ├── sailscalecontroller.*    # I/O: ConnMan D-Bus and sailscale-ctl
│   ├── peermodel.*              # QAbstractListModel for peers
│   └── notificationmanager.*    # Sailfish notification integration
├── tests/                       # Unit tests for appstate
├── qml/
│   ├── harbour-sailscale.qml    # ApplicationWindow
│   ├── pages/
│   │   ├── HomePage.qml         # Main status + peer list
│   │   ├── LoginPage.qml        # Auth URL + QR + waiting state
│   │   ├── SettingsPage.qml     # Configuration options
│   │   ├── AdvancedPage.qml     # Diagnostics + deferred features
│   │   └── PeerListPage.qml     # Full peer list view
│   ├── cover/
│   │   └── CoverPage.qml        # Home screen cover
│   └── components/
│       ├── StatusHeader.qml     # Connection status display
│       ├── PeerDelegate.qml     # Single peer list item
│       ├── ExitNodePicker.qml   # Exit node selection
│       └── RouteList.qml        # Advertised routes display
```

## Communication with sailscale-ctl

The app runs `sailscale-ctl` commands and parses their JSON output:

| Action | Command |
|--------|---------|
| Connect | `sailscale-ctl up` |
| Disconnect | `sailscale-ctl down` |
| Login | `sailscale-ctl login` |
| Logout | `sailscale-ctl logout [--keep-keys]` |
| Get status | `sailscale-ctl status` (JSON) |
| Get version | `sailscale-ctl version` (JSON) |
| Change settings | `sailscale-ctl set --exit-node/--accept-routes/--accept-dns/--hostname` |

Status is polled every 2 seconds to keep the UI current.
