#!/usr/bin/env bash
# Destructive ONLY inside a disposable, freshly created Debian 13 container.
set -Eeuo pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C
[[ ${QTC_DISPOSABLE_TEST_CONTAINER:-} == yes && -f /.dockerenv && $(id -u) == 0 ]]
. /etc/os-release
[[ $ID == debian && $VERSION_ID == 13 ]]
cd /packages
sha256sum -c SHA256SUMS
shopt -s nullglob
packages=(./*.deb)
[[ ${#packages[@]} == 11 ]]
arch=$(dpkg --print-architecture)
names=()
for deb in "${packages[@]}"; do
  name=$(dpkg-deb -f "$deb" Package)
  package_arch=$(dpkg-deb -f "$deb" Architecture)
  [[ $package_arch == "$arch" || $package_arch == all ]]
  if dpkg-query -W -f='${db:Status-Status}' "$name" 2>/dev/null | grep -qx installed; then
    printf 'Refusing to overwrite preinstalled %s in test container\n' "$name" >&2
    exit 1
  fi
  names+=("$name")
done
apt-get update
apt-get install -y --no-install-recommends fonts-dejavu-core
apt-get -s install "${packages[@]}"
apt-get --no-remove install -y --no-install-recommends "${packages[@]}"
for deb in "${packages[@]}"; do
  name=$(dpkg-deb -f "$deb" Package)
  [[ $(dpkg-query -W -f='${db:Status-Status}' "$name") == installed ]]
  [[ $(dpkg-query -W -f='${Version}' "$name") == $(dpkg-deb -f "$deb" Version) ]]
done
multiarch=$(dpkg-query -W -f='${Architecture}' libc6)
case "$multiarch" in amd64) libdir=/usr/lib/x86_64-linux-gnu;; arm64) libdir=/usr/lib/aarch64-linux-gnu;; *) exit 1;; esac
for elf in /usr/bin/qtcurve-configurator "$libdir/qt6/plugins/styles/qtcurve.so" "$libdir/qt5/plugins/styles/qtcurve.so" /usr/bin/qtcurve-configurator-kf6 "$libdir/qt6/plugins/kstyle_qtcurve6_config.so" "$libdir/qt6/plugins/org.kde.kdecoration3/liborg.kde.qtcurve.so" "$libdir/gtk-2.0/2.10.0/engines/libqtcurve.so" /usr/bin/qtc-widget-gallery-qt6; do
  printf '\n=== INSTALLED ELF: %s ===\n' "$elf"
  test -f "$elf"
  dependencies=$(ldd "$elf")
  printf '%s\n' "$dependencies"
  if grep -Fq 'not found' <<< "$dependencies"; then exit 1; fi
  if [[ $elf == /usr/bin/qtcurve-configurator || $elf == "$libdir/qt6/plugins/styles/qtcurve.so" ]]; then
    if grep -Eq 'libKF6' <<< "$dependencies"; then exit 1; fi
  fi
done
[[ -f /usr/share/kxmlgui5/QtCurve/QtCurveui.rc ]]
[[ -f /usr/share/applications/qtcurve-configurator.desktop && -f /usr/share/applications/qtcurve-configurator-kf6.desktop ]]
[[ -x /usr/share/qtcurve/generate-theme.py ]]
profile=$(mktemp -d)
trap 'rm -rf -- "$profile"' EXIT
mkdir -p "$profile/config" "$profile/data" "$profile/runtime"
chmod 0700 "$profile/runtime"
# No development libraries, no build-tree plugin paths, no user configuration.
export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" XDG_RUNTIME_DIR="$profile/runtime" QT_QPA_PLATFORM=offscreen
unset LD_LIBRARY_PATH QT_PLUGIN_PATH QT_QPA_PLATFORMTHEME QT_STYLE_OVERRIDE QTCURVE_CONFIG_FILE QTCURVE_CONFIG_DIR QTCURVE_PREVIEW_CONFIG
timeout 120 /usr/bin/qtcurve-configurator --self-test
/usr/bin/python3 /usr/share/qtcurve/generate-theme.py --help >/dev/null
apt-get purge -y "${names[@]}"
[[ ! -e /usr/bin/qtcurve-configurator && ! -e /usr/bin/qtcurve-configurator-kf6 ]]
printf '\nINSTALLED DEB RUNTIME AND PURGE: PASS (%s)\n' "$arch"
