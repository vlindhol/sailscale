#!/bin/sh
# Compile all QML files of the app and the Settings page against stub
# Sailfish.Silica and Nemo.DBus modules (ci/qml/stubs). The check fails on a
# syntax error, an unknown type or an unknown property.
#
# Needs Qt 5 qmltestrunner. On Debian/Ubuntu: qtdeclarative5-dev-tools
# qml-module-qttest qml-module-qtquick2.
set -eu

repo="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

mkdir "$work/src" "$work/test"
cp -R "$repo/harbour-sailscale/qml" "$work/src/app"
cp -R "$repo/settings-plugin" "$work/src/settings"

# EnterKey is an attached property from C++. QML cannot declare one, so use
# plain properties of the TextField stub instead.
find "$work/src" -name '*.qml' -exec sed -i.bak \
    -e 's/EnterKey\.iconSource:/enterKeyIconSource:/' \
    -e 's/EnterKey\.onClicked:/onEnterKeyClicked:/' {} +
find "$work/src" -name '*.bak' -delete

# Sailfish OS has Qt 5.6. Qt here is newer, so look for newer syntax by hand.
if grep -rnE '^\s*required property|\?\.|\?\?|=>|^\s*(let|const) |^\s*enum |^\s*component [A-Z]' \
    --include='*.qml' "$repo/harbour-sailscale/qml" "$repo/settings-plugin"; then
    echo "QML syntax above is not in Qt 5.6 (Sailfish OS)" >&2
    exit 1
fi

cp "$repo/ci/qml/tst_load.qml" "$work/test/"
{
    echo ".pragma library"
    echo "var list = ["
    find "$work/src" -name '*.qml' | sort | sed 's|^|    "file://|; s|$|",|'
    echo "]"
} > "$work/test/files.js"

QT_QPA_PLATFORM=offscreen qmltestrunner \
    -import "$repo/ci/qml/stubs" \
    -input "$work/test"
