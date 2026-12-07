# Sailscale RPM spec (Sailfish OS 5.x, aarch64).
#
# Compiles the ConnMan VPN plugin (sailscale.so) and packages it with two
# inputs built outside the Sailfish SDK: a pure-Go control binary and the
# pre-fetched static Tailscale binaries. Those land in dist/ before this runs.
#
# Build with mb2:
#   mb2 --target SailfishOS-<ver>-aarch64 build
# or via the coderus/github-sfos-build GitHub Action.

Name:       sailscale
Version:    0.1.0
Release:    1
Summary:    Tailscale client for Sailfish OS
License:    BSD-3-Clause
Group:      System
URL:        https://github.com/vlindhol/sailscale

# mb2 synthesizes the tarball from the working copy; this line is declarative.
Source0:    %{name}-%{version}.tar.gz

BuildRequires: connman-devel
BuildRequires: pkgconfig(glib-2.0)
BuildRequires: pkgconfig(json-c)
BuildRequires: pkgconfig(dbus-1)

Requires:      connman
Requires:      json-c
Requires:      sailjail

%description
Sailscale wraps the official Tailscale on Sailfish OS: a ConnMan VPN plugin
supervises the bundled tailscaled daemon, and a Go helper (sailscale-ctl)
controls it over Tailscale's LocalAPI.

%prep
%setup -q

%build
# Only the ConnMan VPN plugin is compiled here; everything else is pre-built.
gcc -Wall -Wextra \
    $(pkg-config --cflags glib-2.0 dbus-1 json-c) \
    -fPIC -shared \
    vpn-plugin/sailscale.c vpn-plugin/sailscale-status.c \
    -o sailscale.so \
    $(pkg-config --libs glib-2.0 dbus-1 json-c)

%install
rm -rf %{buildroot}

# Control binary (pre-built, pure Go / arm64)
install -D -m 0755 dist/sailscale-ctl %{buildroot}%{_bindir}/sailscale-ctl

# Bundled Tailscale (pre-fetched)
install -D -m 0755 dist/tailscaled %{buildroot}%{_libexecdir}/sailscale/tailscaled
install -D -m 0755 dist/tailscale  %{buildroot}%{_bindir}/sailscale-tailscale

# ConnMan VPN plugin
install -D -m 0755 sailscale.so %{buildroot}%{_libdir}/connman/plugins-vpn/sailscale.so

# Plugin privilege config (noreplace: preserve user edits on upgrade)
install -D -m 0644 packaging/sailscale.conf \
    %{buildroot}%{_sysconfdir}/connman/vpn-plugin/sailscale.conf

# Settings-app integration (jolla-settings entry + QML page)
install -D -m 0644 settings-plugin/sailscale.json \
    %{buildroot}%{_datadir}/jolla-settings/entries/sailscale.json
install -d %{buildroot}%{_datadir}/jolla-settings/pages/sailscale
install -D -m 0644 settings-plugin/SailscaleSettings.qml \
    %{buildroot}%{_datadir}/jolla-settings/pages/sailscale/SailscaleSettings.qml

%check
make -C vpn-plugin test

%files
%defattr(-,root,root,-)
%license LICENSE
%{_bindir}/sailscale-ctl
%{_bindir}/sailscale-tailscale
%dir %{_libexecdir}/sailscale
%{_libexecdir}/sailscale/tailscaled
%{_libdir}/connman/plugins-vpn/sailscale.so
%config(noreplace) %{_sysconfdir}/connman/vpn-plugin/sailscale.conf
%{_datadir}/jolla-settings/entries/sailscale.json
%dir %{_datadir}/jolla-settings/pages/sailscale
%{_datadir}/jolla-settings/pages/sailscale/SailscaleSettings.qml
