#!/bin/sh
set -eu
cd "$(dirname "$0")"
cargo rustc --locked --offline --release --target wasm32-unknown-unknown --lib --crate-type cdylib
mkdir -p build/web
cp web/index.html web/style.css web/app.js web/core.mjs web/storage.mjs web/manifest.webmanifest web/icon.svg build/web/
cp target/wasm32-unknown-unknown/release/daydesk.wasm build/web/daydesk.wasm
python3 web/icon.py build/web
id=$( { sha256sum web/sw.js; cd build/web; sha256sum index.html style.css app.js core.mjs storage.mjs manifest.webmanifest icon.svg icon-192.png icon-512.png daydesk.wasm; } | sha256sum | cut -c1-16)
sed "s/__BUILD_ID__/$id/g" web/sw.js > build/web/sw.js
touch build/web/.nojekyll
