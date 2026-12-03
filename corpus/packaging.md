# Packaging

Sailscale is distributed as an RPM. `packaging/` records the inputs the package
is built from.

## Contents

- `sailscale.spec` — the RPM spec. It bundles the pinned Tailscale binaries,
  installs the `sailscale-ctl` control binary, the ConnMan VPN plugin
  (`sailscale.so`) and its plugin `.conf` and provider provisioning `.config`.
- `sailscale.conf` — the ConnMan VPN plugin configuration, installed to
  `/etc/connman/vpn-plugin/sailscale.conf`.
- `sailscale.config` (in `vpn-plugin/`) — the provider provisioning file,
  installed to `/var/lib/connman-vpn/sailscale.config`, which makes the VPN
  appear in the system connectivity UI.

## Business rules

- The plugin `.conf` declares that the helper binary runs as the unprivileged
  `nemo` user with the `vpn` group and the `inet`/`net_admin` supplementary
  groups, so installing and connecting requires no root step.
- The provisioned provider's `Type` is `sailscale`, matching the name the plugin
  registers with `connman-vpnd`; connman-vpnd matches the two by exact string
  equality.
- The Tailscale version in the spec (the `%define tailscale_version` macro) must
  agree with `tailscale/VERSION`.
- The bundled Tailscale binaries install as `tailscaled` under
  `libexec/sailscale/` and as `sailscale-tailscale` in the bindir (the CLI is
  renamed to avoid clashing with any system `tailscale`). `sailscale-ctl`
  execs this renamed CLI.
- The plugin links `json-glib` and execs `sailscale-ctl --socket ... status`
  to read Sailscale's stable status contract; it spawns `tailscaled` from
  `libexec/sailscale/`. The RPM therefore requires `json-glib` (runtime) and
  `json-glib-devel` (build).