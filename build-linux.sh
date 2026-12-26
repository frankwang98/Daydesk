#!/bin/sh
set -eu
cd "$(dirname "$0")"
cargo test --locked --offline
cargo build --locked --offline --release
mkdir -p build
cc -std=c11 -Wall -O2 native/linux.c target/release/libdaydesk.a \
    $(pkg-config --cflags --libs gtk+-3.0) -lgcc_s -ldl -lpthread -lm -o build/Daydesk
