# Packaging

Sailscale is distributed as an RPM for Sailfish OS 5.x (aarch64).

## Contents

- `rpm/sailscale.spec` — the build-ready RPM spec. It compiles the
  `sailscale-ctl` control binary (Go), fetches and bundles the pinned Tailscale
  binaries, builds the ConnMan VPN plugin (`sailscale.so`) from source, and
  installs the plugin `.conf` and provider provisioning `.config`.
- `packaging/sailscale.conf` — the ConnMan VPN plugin configuration, installed
  to `/etc/connman/vpn-plugin/sailscale.conf`.
- `vpn-plugin/sailscale.config` — the provider provisioning file, installed to
  `/var/lib/connman-vpn/sailscale.config`, which makes the VPN appear in the
  system connectivity UI.

The spec lives in `rpm/` per the `mb2`/`sfdk` (and Sailfish OBS `tar_git`)
convention, and is built with `mb2 --target SailfishOS-<ver>-aarch64 build` or
in CI via the `coderus/github-sfos-build` action (see `.github/workflows/ci.yml`).

## Business rules

- The plugin `.conf` declares that the helper binary runs as the unprivileged
  `nemo` user with the `vpn` group and the `inet`/`net_admin` supplementary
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
- The plugin links `json-glib` and execs `sailscale-ctl --socket ... status`
  to read Sailscale's stable status contract; it spawns `tailscaled` from
  `libexec/sailscale/`. The RPM therefore requires `json-glib` (runtime) and
  `pkgconfig(json-glib-1.0)` (build).
- The specification's `%check` stage runs the plugin's portable unit tests
  (`make -C vpn-plugin test`), which need only glib + json-glib.