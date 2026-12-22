# Packaging

Sailscale is distributed as an RPM for Sailfish OS 5.x (aarch64).

## Contents

- `rpm/sailscale.spec` — the build-ready RPM spec. One RPM holds the whole product:
  the ConnMan VPN plugin (`sailscale.so`, C), the `sailscale-ctl` control binary
  (Rust, built with `--target` for the RPM architecture), the standalone app
  (`harbour-sailscale`, C++/QML, built with qmake), and the Settings page. The
  build downloads the pinned Tailscale binaries and checks their checksum.
- `packaging/sailscale.conf` — the ConnMan VPN plugin configuration, installed
  to `/etc/connman/vpn-plugin/sailscale.conf`.
- `packaging/Sailscale.permission` — the sailjail permission, installed to
  `/etc/sailjail/permissions/`. Sailfish OS runs the app in a sandbox that shows
  only the binaries that the permission allows. Without it, the app cannot run
  `sailscale-ctl` or reach the socket directory of `tailscaled`.
- `settings-plugin/sailscale.json` — the jolla-settings entry descriptor,
  installed to `/usr/share/jolla-settings/entries/sailscale.json`.
- `settings-plugin/SailscaleSettings.qml` — the Settings-app page, installed to
  `/usr/share/jolla-settings/pages/sailscale/SailscaleSettings.qml`.
- `vpn-plugin/sailscale.config` — the provider provisioning file, installed to
  `/usr/share/sailscale/sailscale.config`. The `%post` script copies it to
  `/home/.system/var/lib/connman/` and `/home/.system/var/lib/connman-vpn/`. On
  Sailfish OS, connman-vpnd finds the provider name in the second directory and
  reads the content from the first. The directories are root-only, so the RPM does
  not own them. `%post` and `%postun` restart `connman-vpn.service`.

The spec lives in `rpm/` per the `mb2`/`sfdk` (and Sailfish OBS `tar_git`)
convention, and is built with `mb2 --target SailfishOS-<ver>-aarch64 build` or
in CI via the `coderus/github-sfos-build` action (see `.github/workflows/ci.yml`).

## Build split

The Sailfish SDK target compiles only what must link against Sailfish libraries
(the `sailscale.so` plugin). The portable inputs are built ahead of time:

- `sailscale-ctl` is pure Go; it cross-compiles (`GOOS=linux GOARCH=arm64`) on
  any Ubuntu runner, so it is not built inside the SDK (which has no Go toolchain).
- The static aarch64 `tailscaled`/`tailscale` from Tailscale's CDN are fetched
  (not built) by `tailscale/fetch.sh`.

CI's `prebuild` job produces these into `dist/`, uploads them, and the
`build-rpm` job downloads them before entering the SDK. Only `sailscale.so` is
compiled by the SDK job.

## Business rules

- The plugin `.conf` declares that the helper binary runs as the unprivileged
  device owner (UID 100000; `nemo` or `defaultuser` depending on the device) with the `vpn` group and the `inet`/`net_admin` supplementary
  groups, so installing and connecting requires no root step.
- The provisioned provider's `Type` is `sailscale`, matching the name the plugin
  registers with `connman-vpnd`; connman-vpnd matches the two by exact string
  equality.
- The Tailscale version in the spec (the `%define tailscale_version` macro) must
  agree with `tailscale/VERSION`; CI verifies this.
- The plugin builds against ConnMan's **installed** plugin header
  `<connman/vpn/plugins/vpn.h>`, provided by `BuildRequires: connman-devel`
  (this is how external Sailfish VPN plugins are built; see the reference
  `connman-plugin-vpn-wireguard`).
- The bundled Tailscale binaries install as `tailscaled` under
  `libexec/sailscale/` and as `sailscale-tailscale` in the bindir (the CLI is
  renamed to avoid clashing with any system `tailscale`). `sailscale-ctl`
  execs this renamed CLI.
- The plugin links `json-c` and execs `sailscale-ctl --socket ... status`
  to read Sailscale's stable status contract; it spawns `tailscaled` from
  `libexec/sailscale/`. The RPM therefore requires `json-c` (runtime) and
  `pkgconfig(json-c)` (build). json-c is chosen because it is the JSON library
  Sailfish's own ConnMan already depends on.
- The specification's `%check` stage runs the plugin's portable unit tests
  (`make -C vpn-plugin test`), which need only glib + json-c.