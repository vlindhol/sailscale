#!/bin/sh
# Make sure that the app and the Settings page use the ConnMan service path
# that vpn-plugin/sailscale.config gives.
#
# ConnMan names a VPN service "vpn_<Host>_<Domain>" and changes each character
# that is not a letter or a digit to "_". If Host or Domain changes, the path
# changes, and the app and the page cannot find the VPN.
set -eu

repo="$(cd "$(dirname "$0")/.." && pwd)"
config="$repo/vpn-plugin/sailscale.config"

value() {
    sed -n '/^\[provider_sailscale\]/,/^\[/p' "$config" |
        sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" | tr -d '[:space:]'
}

host="$(value Host)"
domain="$(value Domain)"
if [ -z "$host" ] || [ -z "$domain" ]; then
    echo "$config: no Host or Domain in [provider_sailscale]" >&2
    exit 1
fi
ident="$(printf '%s_%s' "$host" "$domain" | tr -c 'A-Za-z0-9' '_')"
expected="/net/connman/service/vpn_$ident"
echo "expected ConnMan service path: $expected"

users="harbour-sailscale/src/sailscalecontroller.cpp settings-plugin/SailscaleSettings.qml"
status=0

for f in $users; do
    if ! grep -qF "\"$expected\"" "$repo/$f"; then
        echo "$f does not use $expected" >&2
        status=1
    fi
done

# Every service path in the code and the corpus must be the expected one.
found="$(cd "$repo" && grep -rnoE '/net/connman/service/[A-Za-z0-9_]+' \
    harbour-sailscale settings-plugin corpus || true)"
wrong="$(printf '%s\n' "$found" | grep -v ":$expected\$" | grep -v '^$' || true)"
if [ -n "$wrong" ]; then
    echo "these ConnMan service paths do not agree with $config:" >&2
    echo "$wrong" >&2
    status=1
fi

exit "$status"
