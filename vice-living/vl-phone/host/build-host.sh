#!/usr/bin/env bash
# Builds ViceLivingPhone.exe (target/release) without your Windows user folder's path in it: Rust writes the full path of
# every source file into the program (panic messages), which would put your user name in a public download.
cd "$(dirname "$0")" || exit 1
sep=$'\x1f'; home="$(cygpath -w "$USERPROFILE")"; here="$(cygpath -w "$PWD")"
export CARGO_ENCODED_RUSTFLAGS="--remap-path-prefix=$home=home${sep}--remap-path-prefix=$here=host"
cargo build --release || exit 1
if grep -aqi 'Users[\\/]' target/release/ViceLivingPhone.exe; then echo "a user path is still in the program"; exit 1; fi
echo "Built host, no user path in it"
