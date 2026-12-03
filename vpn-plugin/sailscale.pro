# Sailscale ConnMan VPN plugin (sailscale.so).
#
# A shared library loaded into connman-vpnd. It is a thin supervisor + status
# relay between connman-vpnd and the bundled tailscaled; it owns no tunnel
# device and reimplements no Tailscale logic (see spec 003).
#
# ConnMan third-party VPN plugins are external to ConnMan's own build tree,
# yet they consume ConnMan's *internal* VPN plugin headers (vpn/plugins/vpn.h
# and vpn/vpn-provider.h) which are not installed or exposed by pkg-config.
# A real build must therefore point CONNMAN_VPN_INCLUDE at a checkout of the
# ConnMan source (or an SDK package that ships those headers), e.g. via:
#
#   qmake CONNMAN_VPN_INCLUDE=/path/to/connman
#
# The plugin sources include "vpn-provider.h"/"vpn.h" directly; both the
# vpn/plugins/ and vpn/ directories must be on the include path, exactly as
# ConnMan's own openvpn.c resolves them from within its tree.

TEMPLATE = lib
CONFIG += plugin hide_symbols
TARGET = sailscale
QT -= gui

CONFIG += link_pkgconfig
PKGCONFIG += glib-2.0 gobject-2.0 dbus-1 json-glib-1.0

# Internal ConnMan VPN plugin headers (vpn/plugins/vpn.h and vpn/vpn-provider.h)
# are not installed; the plugin includes "vpn-provider.h"/"vpn.h" directly and
# both directories must be on the include path. Override at qmake time with the
# location of the ConnMan source/internal-header package.
CONNMAN_VPN_INCLUDE = /usr/src/connman
INCLUDEPATH += $$CONNMAN_VPN_INCLUDE/vpn/plugins $$CONNMAN_VPN_INCLUDE/vpn

SOURCES += sailscale.c sailscale-status.c

# ConnMan loadable VPN plugins live under the connman libdir.
target.path = $$[QT_INSTALL_LIBS]/connman/plugins-vpn
INSTALLS += target