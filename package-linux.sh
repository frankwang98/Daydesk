#!/bin/sh
# Package the native binary built by build-linux.sh as an installable Debian package.
set -eu
cd "$(dirname "$0")"
binary="$PWD/build/Daydesk"
test -x "$binary" || { echo "Run sh build-linux.sh first." >&2; exit 1; }
version=$(sed -n 's/^version = "\([^"]*\)".*/\1/p' Cargo.toml | head -n 1)
test -n "$version"
arch=$(dpkg --print-architecture)
output="$PWD/build/daydesk_${version}_${arch}.deb"
work=$(mktemp -d "$PWD/build/.deb.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

# dpkg-shlibdeps maps actual linked libraries to distro runtime packages.
# This handles Ubuntu 24.04's t64 library names and minimum versions.
mkdir -p "$work/debian"
cat > "$work/debian/control" <<'CONTROL'
Source: daydesk
Section: utils
Priority: optional
Maintainer: Daydesk project <61041276+frankwang98@users.noreply.github.com>

Package: daydesk
Architecture: any
Description: Local personal workbench
CONTROL
root="$work/debian/daydesk"
install -Dm755 "$binary" "$root/usr/bin/daydesk"
dependency_info=$(cd "$work" && dpkg-shlibdeps -O -e debian/daydesk/usr/bin/daydesk)
depends=$(printf '%s\n' "$dependency_info" | sed -n 's/^shlibs:Depends=//p')
test -n "$depends" || { echo "Unable to determine runtime dependencies." >&2; exit 1; }

install -Dm644 packaging/linux/daydesk.desktop "$root/usr/share/applications/daydesk.desktop"
install -Dm644 packaging/linux/daydesk.svg "$root/usr/share/icons/hicolor/scalable/apps/daydesk.svg"
install -Dm644 LICENSE "$root/usr/share/doc/daydesk/copyright"
mkdir -p "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<CONTROL
Package: daydesk
Version: $version
Architecture: $arch
Maintainer: Daydesk project <61041276+frankwang98@users.noreply.github.com>
Section: utils
Priority: optional
Depends: $depends
Recommends: fonts-noto-cjk
Homepage: https://github.com/frankwang98/Daydesk
Description: Local personal workbench
 Manage daily tasks, focus priorities, and work notes with a native
 desktop interface and a shared Rust core. No account or cloud service.
CONTROL
dpkg-deb --root-owner-group --build "$root" "$output"
dpkg-deb -I "$output"
