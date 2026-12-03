# Sailscale RPM spec (Sailfish OS 5.x, aarch64).
#
# Build-ready (unlike the earlier skeleton): this actually compiles the control
# binary, fetches the pinned Tailscale bundle, builds the ConnMan VPN plugin,
# and installs everything. It follows the layout `mb2`/`sfdk` expect: the spec
# lives in rpm/, and the project is packaged as the Source0 tarball (tar_git).
#
# Built with:
#   mb2 --target SailfishOS-<ver>-aarch64 build
# or in CI via the coderus/github-sfos-build action (arch aarch64).

Name:       sailscale
Version:    0.1.0
Release:    1
Summary:    Tailscale client for Sailfish OS
License:    BSD-3-Clause
Group:      System
Url:        https://github.com/vlindhol/sailscale

Source0:    %{name}-%{version}.tar.gz

# Bundled Tailscale version (single source of truth: tailscale/VERSION).
%define tailscale_version 1.104.7

BuildRequires: connman-devel >= 1.32
BuildRequires: pkgconfig(glib-2.0)
BuildRequires: pkgconfig(json-glib-1.0)
BuildRequires: pkgconfig(dbus-1)
BuildRequires: golang
BuildRequires: curl
BuildRequires: tar
BuildRequires: gzip

Requires:      connman >= 1.32
Requires:      json-glib
Requires:      sailjail

%description
Sailscale wraps the official Tailscale on Sailfish OS: a ConnMan VPN plugin
supervises the bundled tailscaled daemon, and a short-lived Go helper
(sailscale-ctl) controls it over Tailscale's LocalAPI.

%prep
%setup -q

%build
# 1. The short-lived control binary (pure Go, no cgo): cross-compile for the
#    aarch64 target and inject the pinned Tailscale version.
pushd sailscale-ctl
CGO_ENABLED=0 GOOS=linux GOARCH=arm64 \
    go build -ldflags "-X main.bundledTailscaleVersion=%{tailscale_version}" \
    -o ../sailscale-ctl .
popd

# 2. The bundled Tailscale (pinned tarball, downloaded + checksum-verified by
#    the fetch script, then extracted under build/tailscale/).
sh tailscale/fetch.sh

# 3. The ConnMan VPN plugin (sailscale.so) + its pure status helper.
gcc $(pkg-config --cflags --libs glib-2.0 dbus-1 json-glib-1.0) \
    -fPIC -shared \
    vpn-plugin/sailscale.c vpn-plugin/sailscale-status.c \
    -o sailscale.so

%install
rm -rf %{buildroot}

# Control binary
install -d %{buildroot}%{_bindir}
install -m 0755 sailscale-ctl %{buildroot}%{_bindir}/sailscale-ctl

# Bundled Tailscale
install -d %{buildroot}%{_libexecdir}/sailscale
install -m 0755 build/tailscale/tailscale_%{tailscale_version}_arm64/tailscaled \
    %{buildroot}%{_libexecdir}/sailscale/tailscaled
install -m 0755 build/tailscale/tailscale_%{tailscale_version}_arm64/tailscale \
    %{buildroot}%{_bindir}/sailscale-tailscale

# ConnMan VPN plugin + privilege-model config
install -d %{buildroot}%{_libdir}/connman/plugins-vpn
install -m 0755 sailscale.so %{buildroot}%{_libdir}/connman/plugins-vpn/sailscale.so
install -d %{buildroot}%{_sysconfdir}/connman/vpn-plugin
install -m 0644 packaging/sailscale.conf \
    %{buildroot}%{_sysconfdir}/connman/vpn-plugin/sailscale.conf

# Provider provisioning .config (VPN_STORAGEDIR)
install -d %{buildroot}/var/lib/connman-vpn
install -m 0644 vpn-plugin/sailscale.config \
    %{buildroot}/var/lib/connman-vpn/sailscale.config

%check
# Unit-test the pure plugin logic (glib/json-glib only), already portable.
make -C vpn-plugin test

%files
%defattr(-,root,root,-)
%{_bindir}/sailscale-ctl
%{_bindir}/sailscale-tailscale
%{_libexecdir}/sailscale/tailscaled
%{_libdir}/connman/plugins-vpn/sailscale.so
%config %{_sysconfdir}/connman/vpn-plugin/sailscale.conf
%config /var/lib/connman-vpn/sailscale.config

%changelog
* Thu Dec 03 2026 Ville Lindholm <ville@lindholm.dev> - 0.1.0-1
- Build-ready: bundle Tailscale, build sailscale-ctl and the ConnMan VPN plugin