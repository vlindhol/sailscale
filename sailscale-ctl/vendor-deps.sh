#!/bin/bash
# Vendor Rust dependencies for OBS builds.
#
# OBS cannot fetch crates during build, so we pre-vendor them and include
# the vendored sources in the tarball.
#
# Run this script before submitting to OBS:
#   ./vendor-deps.sh
#
# This creates:
#   - sailscale-ctl-rs/vendor/        (vendored crates)
#   - sailscale-ctl-rs/.cargo/config.toml  (tells cargo to use vendor/)

set -euo pipefail

cd "$(dirname "$0")"

echo "Vendoring Rust dependencies..."
cargo vendor vendor

# Create .cargo/config.toml to use vendored deps
mkdir -p .cargo
cat > .cargo/config.toml << 'EOF'
[source.crates-io]
replace-with = "vendored-sources"

[source.vendored-sources]
directory = "vendor"
EOF

echo "Done. Vendored dependencies are in vendor/"
echo "The .cargo/config.toml is configured to use them."
