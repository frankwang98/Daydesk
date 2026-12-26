#!/bin/sh
set -eu
cd "$(dirname "$0")"
export PATH="$HOME/.cargo/bin:$PATH"
cargo test --offline
cargo build --offline --release
mkdir -p build
swiftc -parse-as-library -O -import-objc-header Desk.h Daydesk.swift target/release/libdaydesk.a -module-cache-path build/cache -o build/Daydesk
sh package.sh build/Daydesk
