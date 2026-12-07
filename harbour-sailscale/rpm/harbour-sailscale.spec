# Sailscale standalone app RPM spec (Sailfish OS 5.x, aarch64).
#
# A Silica QML app providing status, peers, login, and settings UI for Sailscale.
# Communicates with tailscaled via sailscale-ctl.
#
# Build with mb2:
#   mb2 --target SailfishOS-<ver>-aarch64 build

Name:       harbour-sailscale
Version:    0.1.0
Release:    1
Summary:    Sailscale - Tailscale client for Sailfish OS
License:    BSD-3-Clause
Group:      Applications/Network
URL:        https://github.com/vlindhol/sailscale

Source0:    %{name}-%{version}.tar.gz

BuildRequires: pkgconfig(sailfishapp) >= 1.0.2
BuildRequires: pkgconfig(Qt5Core)
BuildRequires: pkgconfig(Qt5Qml)
BuildRequires: pkgconfig(Qt5Quick)
BuildRequires: pkgconfig(Qt5DBus)
BuildRequires: desktop-file-utils

Requires:  sailfishsilica-qt5 >= 0.10.9
Requires:  sailscale >= 0.1.0

%description
Sailscale is a Tailscale client for Sailfish OS. This package provides the
standalone app with status display, peer list, login flow, and settings.

%prep
%setup -q -n %{name}-%{version}

%build
%qmake5
make %{?_smp_mflags}

%install
rm -rf %{buildroot}
%qmake5_install

%files
%defattr(-,root,root,-)
%license LICENSE
%{_bindir}/harbour-sailscale
%{_datadir}/applications/harbour-sailscale.desktop
%{_datadir}/harbour-sailscale/qml/*
%{_datadir}/icons/hicolor/*/apps/harbour-sailscale.png
