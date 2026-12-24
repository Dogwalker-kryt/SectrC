#!/usr/bin/env bash
# Packs ./sectrc into sectrc_<version>_<arch>.deb. Use it through: make deb
#
#   v0.7.12                 -> 0.7.12
#   v0.7.12-3-ga8059e0      -> 0.7.12+3+ga8059e0   (newer than 0.7.12, older than 0.7.13)
#   no tag                  -> 0~development
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")/.."
umask 022

for tool in dpkg-deb dpkg-shlibdeps; do
    command -v "$tool" >/dev/null || { echo "$tool not found, install dpkg-dev" >&2; exit 1; }
done
[[ -x sectrc ]] || { echo "./sectrc not found, run: make deb" >&2; exit 1; }

version=${1:-development}
if [[ $version == v[0-9]* ]]; then version=${version#v}; else version="0~$version"; fi
version=${version//-/+}
arch=$(dpkg --print-architecture)

work=build/deb
pkg=$work/pkg
install -d "$work/debian" "$pkg/DEBIAN"
install -D -m 755 sectrc  "$pkg/usr/bin/sectrc"
install -D -m 644 LICENSE "$pkg/usr/share/doc/sectrc/copyright"
chmod 755 "$pkg" "$pkg/DEBIAN" "$pkg/usr" "$pkg/usr/bin" "$pkg/usr/share" "$pkg/usr/share/doc" "$pkg/usr/share/doc/sectrc"

# dpkg-shlibdeps finds the needed library packages and only runs next to a debian/control
printf 'Source: sectrc\n\nPackage: sectrc\nArchitecture: any\n' > "$work/debian/control"
depends=$(cd "$work" && dpkg-shlibdeps -O pkg/usr/bin/sectrc)
depends=${depends#shlibs:Depends=}

cat > "$pkg/DEBIAN/control" <<EOF
Package: sectrc
Version: $version
Architecture: $arch
Maintainer: Dogwalker-kryt <215691531+Dogwalker-kryt@users.noreply.github.com>
Installed-Size: $(du -k --apparent-size -s "$pkg/usr" | cut -f1)
Depends: $depends
Section: admin
Priority: optional
Homepage: https://github.com/Dogwalker-kryt/SectrC
Description: small, fast command-line disk tool
 Lists disks and partitions, shows SMART health, I/O statistics and partition
 tables, and mounts, clones and erases disks or writes ISO images to them.
EOF

# "apt remove" keeps the log, "apt purge" removes it
cat > "$pkg/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = purge ] && [ -d "$DPKG_ROOT/var/log/sectrc" ]; then
    rm -f "$DPKG_ROOT/var/log/sectrc/log.txt"
    rmdir --ignore-fail-on-non-empty "$DPKG_ROOT/var/log/sectrc"
fi
EOF
chmod 755 "$pkg/DEBIAN/postrm"

dpkg-deb --root-owner-group --build "$pkg" "sectrc_${version}_${arch}.deb"
