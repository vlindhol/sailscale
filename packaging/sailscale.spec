# Sailscale RPM spec (Sailfish OS 5.x).
#
# This is a forward-looking packaging skeleton; it will not build without the
# Sailfish SDK present. It records the intended package layout:
#
#   - Bundles the pinned Tailscale (tailscaled + tailscale) from tailscale/.
#   - Installs the short-lived sailscale-ctl control binary.
#   - Installs the ConnMan VPN plugin configuration (non-root privilege model).
#   - Builds and installs the ConnMan VPN plugin (sailscale.so) and its
#     provider provisioning .config.
#
# The UI apps are not yet implemented and are intentionally not packaged here yet.

Name:       sailscale
Version:    0.1.0
Release:    1
Summary:    Tailscale client for Sailfish OS
License:    BSD-3-Clause
Group:      System
Source0:    sailscale-ctl
Source1:    sailscale.pro
Source2:    sailscale.c
Source3:    sailscale.config

# Bundled Tailscale version (keep in sync with tailscale/README.md).
%define tailscale_version 1.104.7

Requires(post): connman-vpn
Requires:      sailjail
Requires:      json-glib
BuildRequires: connman-vpn-devel
BuildRequires: json-glib-devel

%description
Sailscale wraps the official Tailscale on Sailfish OS: a ConnMan VPN
plugin supervises the bundled tailscaled daemon and a short-lived Go helper
(sailscale-ctl) controls it over Tailscale's LocalAPI.

%prep

%build
echo "sailscale-ctl is built from sailscale-ctl/ via the Go toolchain; see its go.mod."
echo "sailscale.so is built from vpn-plugin/ via qmake; see vpn-plugin/sailscale.pro."

%install
rm -rf %{buildroot}
mkdir -p %{buildroot}%{_bindir}

# Control binary
install -m 0755 %{_sourcedir}/sailscale-ctl %{buildroot}%{_bindir}/sailscale-ctl

# Bundled Tailscale
install -m 0755 %{_sourcedir}/tailscaled %{buildroot}%{_libexecdir}/sailscale/tailscaled
install -m 0755 %{_sourcedir}/tailscale %{buildroot}%{_bindir}/sailscale-tailscale

# ConnMan VPN plugin configuration (privilege model)
mkdir -p %{buildroot}%{_sysconfdir}/connman/vpn-plugin
install -m 0644 %{_sourcedir}/sailscale.conf %{buildroot}%{_sysconfdir}/connman/vpn-plugin/sailscale.conf

# ConnMan VPN plugin (sailscale.so) — loaded by connman-vpnd from
# /usr/lib/connman/plugins-vpn.
mkdir -p %{buildroot}%{_libdir}/connman/plugins-vpn
install -m 0755 %{_sourcedir}/sailscale.so %{buildroot}%{_libdir}/connman/plugins-vpn/sailscale.so

# Provider provisioning .config so the VPN appears in the connectivity UI.
# ConnMan's VPN_STORAGEDIR.
mkdir -p %{buildroot}/var/lib/connman-vpn
install -m 0644 %{_sourcedir}/sailscale.config %{buildroot}/var/lib/connman-vpn/sailscale.config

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
- Add ConnMan VPN plugin (sailscale.so) and provider provisioning .config