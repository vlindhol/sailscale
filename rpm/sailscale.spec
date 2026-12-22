# Sailscale RPM spec for Sailfish OS (OBS/Chum build)
#
# Builds:
# - The ConnMan VPN plugin (sailscale.so) from C source
# - The control binary (sailscale-ctl) from Rust source
# - The standalone Silica app (harbour-sailscale) from C++/QML source
# - Bundles pre-built Tailscale static binaries from pkgs.tailscale.com
#
# Supports aarch64 and armv7hl architectures.

Name:       sailscale
Version:    0.1.0
Release:    1
Summary:    Tailscale client for Sailfish OS
License:    BSD-3-Clause
Group:      System
URL:        https://github.com/vlindhol/sailscale

Source0:    %{name}-%{version}.tar.gz

BuildRequires: connman-devel
BuildRequires: pkgconfig(glib-2.0)
BuildRequires: pkgconfig(json-c)
BuildRequires: pkgconfig(dbus-1)
BuildRequires: pkgconfig(sailfishapp) >= 1.0.2
BuildRequires: pkgconfig(Qt5Core)
BuildRequires: pkgconfig(Qt5Qml)
BuildRequires: pkgconfig(Qt5Quick)
BuildRequires: pkgconfig(Qt5DBus)
BuildRequires: desktop-file-utils
BuildRequires: curl
BuildRequires: rust
BuildRequires: cargo

Requires:      connman
Requires:      json-c
Requires:      sailfishsilica-qt5 >= 0.10.9

%description
Sailscale is a Tailscale client for Sailfish OS. A ConnMan VPN plugin
supervises the bundled tailscaled daemon, and a control binary (sailscale-ctl)
provides a stable interface for the UI.

# Map RPM arch to Tailscale/Go arch names and Rust targets (the SDK rustc is an
# i686 host compiler and emits i686 binaries unless --target is given)
%ifarch aarch64
%global ts_arch arm64
%global rust_target aarch64-unknown-linux-gnu
%endif
%ifarch armv7hl armv7tnhl
%global ts_arch arm
%global rust_target armv7-unknown-linux-gnueabihf
%endif
%ifarch i486 i586
%global ts_arch 386
%global rust_target i686-unknown-linux-gnu
%endif

%prep
%setup -q

%build
# --- Fetch Tailscale binaries ---
# Read pinned version from source file
TS_VERSION="$(cat tailscale/VERSION)"

mkdir -p build/tailscale
TS_TARBALL="tailscale_${TS_VERSION}_%{ts_arch}.tgz"
TS_URL="https://pkgs.tailscale.com/stable/${TS_TARBALL}"

echo "Downloading Tailscale ${TS_VERSION} for %{ts_arch}..."
curl -fsSL -o "build/tailscale/${TS_TARBALL}" "${TS_URL}"

# Verify checksum (read expected SHA from fetch.sh for arm64)
%ifarch aarch64
EXPECTED_SHA="$(grep '^EXPECTED_SHA256=' tailscale/fetch.sh | cut -d'"' -f2)"
%else
EXPECTED_SHA=""
%endif

if [ -n "${EXPECTED_SHA}" ]; then
    echo "Verifying checksum..."
    ACTUAL_SHA="$(sha256sum "build/tailscale/${TS_TARBALL}" | awk '{print $1}')"
    if [ "${ACTUAL_SHA}" != "${EXPECTED_SHA}" ]; then
        echo "Checksum mismatch for ${TS_TARBALL}" >&2
        echo "Expected: ${EXPECTED_SHA}" >&2
        echo "Actual:   ${ACTUAL_SHA}" >&2
        exit 1
    fi
fi

echo "Extracting Tailscale..."
tar -xzf "build/tailscale/${TS_TARBALL}" -C build/tailscale

# --- Build sailscale-ctl (Rust) ---
# OBS builds are offline and need vendored deps. GitHub Actions CI can fetch online.
echo "Building sailscale-ctl..."
TS_VERSION="$(cat tailscale/VERSION)"
cd sailscale-ctl
if [ -d vendor ]; then
    echo "Using vendored dependencies (offline build)..."
    SAILSCALE_TAILSCALE_VERSION="${TS_VERSION}" cargo build --release --offline --target %{rust_target}
else
    echo "Fetching dependencies online..."
    SAILSCALE_TAILSCALE_VERSION="${TS_VERSION}" cargo build --release -j1 --target %{rust_target}
fi
cd ..

# --- Build the ConnMan VPN plugin (C) ---
echo "Building ConnMan VPN plugin..."
gcc -Wall -Wextra -O2 \
    $(pkg-config --cflags glib-2.0 dbus-1 json-c) \
    -fPIC -shared \
    vpn-plugin/sailscale.c vpn-plugin/sailscale-status.c \
    -o sailscale.so \
    $(pkg-config --libs glib-2.0 dbus-1 json-c)

# --- Build the standalone app (harbour-sailscale) ---
echo "Building the standalone app..."
mkdir -p build/app
cd build/app
%qmake5 ../../harbour-sailscale/harbour-sailscale.pro
make %{?_smp_mflags}
cd ../..

%install
rm -rf %{buildroot}

TS_VERSION="$(cat tailscale/VERSION)"

# Control binary (Rust)
install -D -m 0755 sailscale-ctl/target/%{rust_target}/release/sailscale-ctl \
    %{buildroot}%{_bindir}/sailscale-ctl
%{__strip} %{buildroot}%{_bindir}/sailscale-ctl

# Bundled Tailscale binaries
TS_DIR="build/tailscale/tailscale_${TS_VERSION}_%{ts_arch}"
install -D -m 0755 ${TS_DIR}/tailscaled \
    %{buildroot}%{_libexecdir}/sailscale/tailscaled
install -D -m 0755 ${TS_DIR}/tailscale \
    %{buildroot}%{_bindir}/sailscale-tailscale
# Note: Tailscale binaries are pre-built static Go binaries, stripping
# them may break them so we leave them as-is.

# ConnMan VPN plugin
install -D -m 0755 sailscale.so \
    %{buildroot}%{_libdir}/connman/plugins-vpn/sailscale.so
%{__strip} %{buildroot}%{_libdir}/connman/plugins-vpn/sailscale.so

# Plugin privilege config
install -D -m 0644 packaging/sailscale.conf \
    %{buildroot}%{_sysconfdir}/connman/vpn-plugin/sailscale.conf

# ConnMan VPN provider provisioning. %post copies it to the connman directories.
install -D -m 0644 vpn-plugin/sailscale.config \
    %{buildroot}%{_datadir}/sailscale/sailscale.config

# Standalone app
make -C build/app install INSTALL_ROOT=%{buildroot}

# Sailjail permission that lets the app run sailscale-ctl
install -D -m 0644 packaging/Sailscale.permission \
    %{buildroot}%{_sysconfdir}/sailjail/permissions/Sailscale.permission

# Settings-app integration
install -D -m 0644 settings-plugin/sailscale.json \
    %{buildroot}%{_datadir}/jolla-settings/entries/sailscale.json
install -d %{buildroot}%{_datadir}/jolla-settings/pages/sailscale
install -D -m 0644 settings-plugin/SailscaleSettings.qml \
    %{buildroot}%{_datadir}/jolla-settings/pages/sailscale/SailscaleSettings.qml

%post
# Run tailscaled as the device owner (UID 100000). Its name differs between devices.
OWNER="$(getent passwd 100000 | cut -d: -f1)"
if [ -n "$OWNER" ]; then
    sed -i "s/@OWNER@/$OWNER/" %{_sysconfdir}/connman/vpn-plugin/sailscale.conf
fi
# Sailfish OS reads VPN provisioning from the system storage of connman. It needs
# the file in both directories, and the directories are root-only (0700).
for d in connman connman-vpn; do
    if [ -d /home/.system/var/lib/$d ]; then
        cp %{_datadir}/sailscale/sailscale.config /home/.system/var/lib/$d/sailscale.config
    fi
done
# Reload the plugin and the provisioning.
systemctl try-restart connman-vpn.service >/dev/null 2>&1 || :

%postun
if [ "$1" = 0 ]; then
    rm -f /home/.system/var/lib/connman/sailscale.config \
          /home/.system/var/lib/connman-vpn/sailscale.config
    systemctl try-restart connman-vpn.service >/dev/null 2>&1 || :
fi

%files
%defattr(-,root,root,-)
%license LICENSE
%{_bindir}/sailscale-ctl
%{_bindir}/sailscale-tailscale
%dir %{_libexecdir}/sailscale
%{_libexecdir}/sailscale/tailscaled
%{_libdir}/connman/plugins-vpn/sailscale.so
%config %{_sysconfdir}/connman/vpn-plugin/sailscale.conf
%{_sysconfdir}/sailjail/permissions/Sailscale.permission
%{_datadir}/jolla-settings/entries/sailscale.json
%dir %{_datadir}/sailscale
%{_datadir}/sailscale/sailscale.config
%{_bindir}/harbour-sailscale
%{_datadir}/applications/harbour-sailscale.desktop
%{_datadir}/harbour-sailscale
%dir %{_datadir}/jolla-settings/pages/sailscale
%{_datadir}/jolla-settings/pages/sailscale/SailscaleSettings.qml

%changelog
* Tue Dec 08 2026 Ville Lindholm <ville@lindholm.dev> - 0.1.0-1
- Initial release
- ConnMan VPN plugin for tailscaled supervision
- sailscale-ctl Rust binary for stable CLI interface
- Bundled Tailscale 1.104.7 binaries
