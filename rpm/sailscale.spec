# Sailscale RPM spec (Sailfish OS 5.x, aarch64).
#
# Build-ready: it compiles the ConnMan VPN plugin (sailscale.so), then packages
# it together with two inputs that are built OUTSIDE the Sailfish SDK in CI (a
# pure-Go binary that cross-compiles anywhere, and the pre-fetched static
# Tailscale binaries). Those land in dist/ before this spec runs.
#
# Layout follows mb2/sfdk (and Sailfish OBS tar_git): the spec lives in rpm/.
#
#   mb2 --target SailfishOS-<ver>-aarch64 build     (after dist/ is populated)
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

BuildRequires: connman-devel
BuildRequires: pkgconfig(glib-2.0)
BuildRequires: pkgconfig(json-c)
BuildRequires: pkgconfig(dbus-1)

Requires:      connman
Requires:      json-c
Requires:      sailjail

%description
Sailscale wraps the official Tailscale on Sailfish OS: a ConnMan VPN plugin
supervises the bundled tailscaled daemon, and a short-lived Go helper
(sailscale-ctl) controls it over Tailscale's LocalAPI. The Go binary and the
bundled Tailscale binaries are pre-built/ fetched outside the SDK and provided
under dist/.

%prep
%setup -q

%build
# The only thing that must be compiled here is the ConnMan VPN plugin (against
# ConnMan's installed header + glib/dbus/json-c). Everything else is a pre-built
# input from dist/.
gcc $(pkg-config --cflags --libs glib-2.0 dbus-1 json-c) \
    -fPIC -shared \
    vpn-plugin/sailscale.c vpn-plugin/sailscale-status.c \
    -o sailscale.so

%install
rm -rf %{buildroot}

# Control binary (pre-built in CI, pure Go / arm64)
install -d %{buildroot}%{_bindir}
install -m 0755 dist/sailscale-ctl %{buildroot}%{_bindir}/sailscale-ctl

# Bundled Tailscale (pre-fetched in CI)
install -d %{buildroot}%{_libexecdir}/sailscale
install -m 0755 dist/tailscaled %{buildroot}%{_libexecdir}/sailscale/tailscaled
install -m 0755 dist/tailscale %{buildroot}%{_bindir}/sailscale-tailscale

# ConnMan VPN plugin + privilege-model config
install -d %{buildroot}%{_libdir}/connman/plugins-vpn
install -m 0755 sailscale.so %{buildroot}%{_libdir}/connman/plugins-vpn/sailscale.so
install -d %{buildroot}%{_sysconfdir}/connman/vpn-plugin
install -m 0644 packaging/sailscale.conf \
    %{buildroot}%{_sysconfdir}/connman/vpn-plugin/sailscale.conf

# Provider provisioning .config (VPN_STORAGEDIR)
install -d %{buildroot}%{_sharedstatedir}/connman-vpn
install -m 0644 vpn-plugin/sailscale.config \
    %{buildroot}%{_sharedstatedir}/connman-vpn/sailscale.config

%check
# Unit-test the pure plugin logic (glib/json-c only), already portable.
make -C vpn-plugin test

%files
%defattr(-,root,root,-)
%{_bindir}/sailscale-ctl
%{_bindir}/sailscale-tailscale
%{_libexecdir}/sailscale/tailscaled
%{_libdir}/connman/plugins-vpn/sailscale.so
%config %{_sysconfdir}/connman/vpn-plugin/sailscale.conf
%config %{_sharedstatedir}/connman-vpn/sailscale.config