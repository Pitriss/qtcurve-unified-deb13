#!/usr/bin/env bash
# Package QtCurve engines, standalone Qt6 configurator and GTK-NoCSD for Debian 13 / Devuan Excalibur.
# Usage: bash qtcurve-build-deb13-v5.sh [path-to-GTK-NoCSD-checkout]
# Run from the checkout root. No sudo, installs, git writes or config changes.
set -euo pipefail
export LC_ALL=C
umask 022

die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
for cmd in git cmake dpkg dpkg-deb dpkg-query dpkg-architecture dpkg-shlibdeps readelf find sort awk grep mktemp cp make tar install pkg-config python3 cmp sed; do
    command -v "$cmd" >/dev/null || die "Missing command: $cmd (dpkg-shlibdeps is in dpkg-dev)"
done
root=$(pwd -P)
[[ $(git rev-parse --show-toplevel) == "$root" && -f qt6/CMakeLists.txt && -f COPYING ]] || die 'Run from the QtCurve checkout root.'
build="$root/build"
[[ -f "$build/CMakeCache.txt" ]] || die 'Configure and compile build/ first.'
[[ -f "$build/qt5/style/qtcurve.so" && -f "$build/qt6/style/qtcurve.so" && -f "$build/gtk2/style/libqtcurve.so" ]] || die 'GTK2, Qt5 and Qt6 must all be built.'
config_build="$build/configurator"
[[ -f "$config_build/CMakeCache.txt" ]] || die 'Configure build/configurator first (Qt6 with KF6 enabled).'
[[ -f qt6/config/standalone.cpp && -f gtk3/generate-theme.py && -f gtk3/test_generate_theme.py ]] || die 'Apply the standalone configurator and GTK generator patches first.'
grep -q 'gtkStandardWindowDecorations' qt6/config/standalone.cpp || die 'Apply the NoCSD Advanced Settings update first (UI v3 or later).'
grep -q 'qtcurveUnifiedGtkPage' qt6/config/qtcurveconfig.cpp && grep -q 'gtk_settings_main' gtk3/generate-theme.py || die 'Apply the GTK settings page patch first.'
[[ $# -le 1 ]] || die 'Usage: qtcurve-build-deb13-v5.sh [GTK-NoCSD checkout]'
nocsd_src=${1:-"$root/../GTK-NoCSD"}
[[ -d "$nocsd_src" ]] || die "GTK-NoCSD source checkout missing: $nocsd_src"
nocsd_src=$(cd "$nocsd_src" && pwd -P)
[[ $(git -C "$nocsd_src" rev-parse --show-toplevel) == "$nocsd_src" && -f "$nocsd_src/Makefile" ]] || die 'GTK-NoCSD must be an upstream source checkout.'
git -C "$nocsd_src" diff --quiet HEAD -- || die 'GTK-NoCSD has uncommitted tracked source changes; build a known commit.'
pkg-config --exists libadwaita-1 gobject-2.0 gio-2.0 || die 'GTK-NoCSD build dependencies missing: libadwaita-1-dev libglib2.0-dev pkg-config.'
nocsd_commit=$(git -C "$nocsd_src" rev-parse HEAD)
nocsd_date=$(git -C "$nocsd_src" show -s --format=%cs HEAD | tr -d '-')
nocsd_tag=$(git -C "$nocsd_src" describe --tags --exact-match HEAD 2>/dev/null || true)
if [[ ${nocsd_tag#v} =~ ^[0-9]+(\.[0-9]+)+$ ]]; then
    nocsd_version="${nocsd_tag#v}-1~deb13u1"
else
    nocsd_version="0~git${nocsd_date}.${nocsd_commit:0:12}-1~deb13u1"
fi
out="$build/debs-v5"
[[ ! -e "$out" && ! -L "$out" ]] || die "$out already exists; move it aside before rebuilding packages."
arch=$(dpkg --print-architecture)
multiarch=$(dpkg-architecture -a"$arch" -qDEB_HOST_MULTIARCH)
commit=$(git rev-parse HEAD)
date=$(git show -s --format=%cs HEAD | tr -d '-')
version="1.9+git${date}.${commit:0:12}-1~deb13u5"
work=$(mktemp -d "$build/qtcurve-deb.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
stage="$work/stage"
pkgroot="$work/debian"
mkdir -p "$stage" "$pkgroot" "$work/output"

packages=(libqtcurve-utils2 libqtcurve-cairo1 gtk2-engines-qtcurve kde-style-qtcurve-qt5 kde-style-qtcurve-qt6 libgtk-nocsd0 qtcurve-configurator qtcurve)
maintainer='Local QtCurve rebuild <local@localhost>'
for p in "${packages[@]}"; do
    pversion=$version
    [[ "$p" != libgtk-nocsd0 ]] || pversion=$nocsd_version
    old=$(dpkg-query -W -f='${Version}' "$p:$arch" 2>/dev/null || true)
    if [[ -z "$old" ]]; then old=$(dpkg-query -W -f='${Version}' "$p" 2>/dev/null || true); fi
    if [[ -n "$old" ]] && dpkg --compare-versions "$old" gt "$pversion"; then
        die "$p has newer version $old; refusing to prepare a downgrade to $pversion."
    fi
    mkdir -p "$pkgroot/$p/DEBIAN" "$pkgroot/$p/usr/share/doc/$p"
    [[ "$p" != libgtk-nocsd0 ]] || continue
    { printf 'QtCurve upstream: https://invent.kde.org/system/qtcurve\nSource commit: %s\n\n' "$commit"; cat COPYING; } > "$pkgroot/$p/usr/share/doc/$p/copyright"
    if [[ -f AUTHORS ]]; then cp AUTHORS "$pkgroot/$p/usr/share/doc/$p/AUTHORS"; fi
    printf 'Built from local QtCurve checkout, commit %s.\nGTK2, Qt5 and Qt6; local compatibility changes may be present.\n' "$commit" > "$pkgroot/$p/usr/share/doc/$p/build-info"
done

# Fresh install staging; cmake's existing build configuration is preserved.
printf '=== Rebuild and stage %s ===\n' "$version"
cmake --build "$build" --parallel "${JOBS:-2}"
DESTDIR="$stage" cmake --install "$build"
lib="usr/lib/$multiarch"
for path in "$lib/libqtcurve-utils.so.2.0" "$lib/libqtcurve-utils.so.2" "$lib/libqtcurve-cairo.so.1.0" "$lib/libqtcurve-cairo.so.1" "$lib/qt5/plugins/styles/qtcurve.so" "$lib/qt6/plugins/styles/qtcurve.so" "$lib/gtk-2.0/2.10.0/engines/libqtcurve.so" usr/share/themes/QtCurve/gtk-2.0/gtkrc; do
    [[ -e "$stage/$path" ]] || die "Missing staged path: $path"
done
readelf -d "$stage/$lib/libqtcurve-utils.so.2.0" | grep -q 'Library soname: \[libqtcurve-utils.so.2\]' || die 'Unexpected utils SONAME'
readelf -d "$stage/$lib/libqtcurve-cairo.so.1.0" | grep -q 'Library soname: \[libqtcurve-cairo.so.1\]' || die 'Unexpected cairo SONAME'

# Split only the verified runtime paths; do not install unversioned development links.
declare -A transfers=()
while IFS= read -r -d '' f; do
    rel=${f#"$stage/"}
    case "$rel" in
        "$lib"/libqtcurve-utils.so.2|"$lib"/libqtcurve-utils.so.2.0) p=libqtcurve-utils2 ;;
        "$lib"/libqtcurve-cairo.so.1|"$lib"/libqtcurve-cairo.so.1.0) p=libqtcurve-cairo1 ;;
        "$lib"/libqtcurve-utils.so|"$lib"/libqtcurve-cairo.so) [[ -L "$f" ]] || die "Expected development symlink: $rel"; continue ;;
        "$lib"/qt5/plugins/styles/qtcurve.so) p=kde-style-qtcurve-qt5 ;;
        "$lib"/qt6/plugins/styles/qtcurve.so) p=kde-style-qtcurve-qt6 ;;
        "$lib"/gtk-2.0/2.10.0/engines/libqtcurve.so|usr/share/themes/QtCurve/gtk-2.0/*|usr/share/themes/QtCurve/mozilla/*) p=gtk2-engines-qtcurve ;;
        *) die "Unexpected staged file (not silently discarded): $rel" ;;
    esac
    owners=$(dpkg-query -S "/$rel" 2>/dev/null || true)
    if [[ -n "$owners" ]]; then
        while IFS= read -r line; do
            [[ "$line" == *": /$rel" ]] || die "Unexpected ownership/diversion: $line"
            ownerlist=${line%": /$rel"}
            IFS=',' read -ra owner_array <<< "$ownerlist"
            for owner in "${owner_array[@]}"; do
                owner=${owner#"${owner%%[![:space:]]*}"}
                base=${owner%%:*}
                [[ "$base" == "$p" ]] && continue
                case "$base" in
                    libqtcurve-utils2|libqtcurve-cairo1|gtk2-engines-qtcurve|kde-style-qtcurve-qt5|kde-style-qtcurve-qt6)
                        old=$(dpkg-query -W -f='${Version}' "$owner")
                        dpkg --compare-versions "$old" lt "$version" || die "Collision with $owner $old: /$rel"
                        transfers["$p:$base"]=1
                        printf 'File transfer: %s -> %s: /%s\n' "$owner" "$p" "$rel" ;;
                    *) die "File belongs to unrelated package $owner: /$rel" ;;
                esac
            done
        done <<< "$owners"
    fi
    dest="$pkgroot/$p/$rel"
    mkdir -p "$(dirname "$dest")"
    cp -a -- "$f" "$dest"
done < <(find "$stage" \( -type f -o -type l \) -print0)

# The standalone configurator is built with KF6, unlike the general Qt6
# widget style. Ship the matching preview plugin privately, not in Qt's global
# plugin directory. Keep the existing layout expected by standalone.cpp.
printf '\n=== Test generator and build standalone configurator ===\n'
python3 -B gtk3/test_generate_theme.py
cmake -S "$root" -B "$config_build"
cmake --build "$config_build" --target qtcurve-configurator --parallel "${JOBS:-2}"
config_artifacts="$config_build/qt6/config"
private="usr/lib/$multiarch/qtcurve-configurator"
config_pkg="$pkgroot/qtcurve-configurator"
for rel in qtcurve-configurator kstyle_qtcurve6_config.so plugins/styles/qtcurve.so preview-data/kxmlgui6/QtCurve/QtCurveui.rc generate-theme.py; do
    [[ -f "$config_artifacts/$rel" ]] || die "Missing configurator artifact: $rel"
done
cmp -s gtk3/generate-theme.py "$config_artifacts/generate-theme.py" || die 'Build-tree GTK generator is stale; reconfigure build/configurator.'
install -D -m 0755 "$config_artifacts/qtcurve-configurator" "$config_pkg/$private/qtcurve-configurator"
install -D -m 0644 "$config_artifacts/kstyle_qtcurve6_config.so" "$config_pkg/$private/kstyle_qtcurve6_config.so"
install -D -m 0644 "$config_artifacts/plugins/styles/qtcurve.so" "$config_pkg/$private/plugins/styles/qtcurve.so"
install -D -m 0644 "$config_artifacts/preview-data/kxmlgui6/QtCurve/QtCurveui.rc" "$config_pkg/$private/preview-data/kxmlgui6/QtCurve/QtCurveui.rc"
install -D -m 0644 "$config_artifacts/generate-theme.py" "$config_pkg/$private/generate-theme.py"

# CMake's build-tree binaries can contain an absolute RPATH into the checkout.
# Strip it on the package copies only. No patchelf or source-tree changes.
cat > "$work/remove-rpath.cmake" <<'EOF'
if(NOT DEFINED ELF_FILE)
  message(FATAL_ERROR "ELF_FILE is required")
endif()
file(RPATH_REMOVE FILE "${ELF_FILE}")
EOF
for rel in qtcurve-configurator kstyle_qtcurve6_config.so plugins/styles/qtcurve.so; do
    f="$config_pkg/$private/$rel"
    readelf -h "$f" >/dev/null || die "Not an ELF file: $rel"
    cmake "-DELF_FILE=$f" -P "$work/remove-rpath.cmake"
    dynamic=$(readelf -d "$f")
    if grep -Eq '\((RPATH|RUNPATH)\)' <<< "$dynamic"; then
        die "Build-tree runtime path still present: $rel"
    fi
    if grep -Eq 'Shared library: \[.*[/]' <<< "$dynamic"; then
        die "Unexpected path-qualified ELF dependency: $rel"
    fi
    if [[ "$rel" != qtcurve-configurator ]] && ! grep -Fq 'Shared library: [libqtcurve-utils.so.2]' <<< "$dynamic"; then
        die "Unexpected QtCurve utility library linkage: $rel"
    fi
done

# A normal launch is live mode; explicit --profile and --live remain supported.
# The private executable receives its own path as argv[0], as expected by the
# existing resource lookup in standalone.cpp.
install -d "$config_pkg/usr/bin" "$config_pkg/usr/share/applications"
cat > "$config_pkg/usr/bin/qtcurve-configurator" <<EOF
#!/bin/sh
if [ "\$#" -eq 0 ]; then
    set -- --live
fi
exec /$private/qtcurve-configurator "\$@"
EOF
chmod 0755 "$config_pkg/usr/bin/qtcurve-configurator"
/bin/sh -n "$config_pkg/usr/bin/qtcurve-configurator"
cat > "$config_pkg/usr/share/applications/qtcurve-configurator.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=QtCurve Unified
GenericName=Widget Style Settings
GenericName[cs]=Nastaveni vzhledu aplikaci
Comment=Configure QtCurve and generate GTK3 and GTK4 themes
Exec=qtcurve-configurator
TryExec=qtcurve-configurator
Icon=qtcurve-configurator
Terminal=false
Categories=Settings;DesktopSettings;Qt;
StartupNotify=true
EOF
install -d "$config_pkg/usr/share/icons/hicolor/scalable/apps"
cat > "$config_pkg/usr/share/icons/hicolor/scalable/apps/qtcurve-configurator.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">
  <defs>
    <linearGradient id="g" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#8199b3"/>
      <stop offset="0.499" stop-color="#687e96"/>
      <stop offset="0.5" stop-color="#566b83"/>
      <stop offset="1" stop-color="#7189a2"/>
    </linearGradient>
  </defs>
  <rect x="3" y="3" width="58" height="58" rx="10" fill="#353c4a"/>
  <rect x="10" y="10" width="44" height="44" rx="7" fill="url(#g)" stroke="#b9c9dc"/>
  <path d="M16 43C24 43 23 21 32 21S40 43 48 43" fill="none" stroke="#fff" stroke-width="3.5" stroke-linecap="round"/>
  <circle cx="16" cy="43" r="3" fill="#fff"/>
  <circle cx="32" cy="21" r="3" fill="#fff"/>
  <circle cx="48" cy="43" r="3" fill="#fff"/>
</svg>
EOF
cat > "$config_pkg/usr/share/doc/qtcurve-configurator/README.Debian" <<'EOF'
Launch qtcurve-configurator for the normal user configuration, or pass
--profile DIRECTORY for a separate test profile. The GTK3/GTK4 generator,
configuration module and matching preview style are installed privately.
The ordinary Qt6 style remains in kde-style-qtcurve-qt6. No build tree is
required at runtime. GTK theme generation uses the existing TDE palette
reader (QTCURVE_TDE_GLOBALS can select an alternative compatible file).
The GTK-NoCSD setting is managed by the libgtk-nocsd0 package's activation
mechanism and is independent of TDE. Installing this package does not select
a desktop theme or rewrite any user's settings. Apply generates the GTK
CSS files. Select GTK2/GTK3/GTK4 themes and fonts independently in the GTK
page. Only native GTK user settings are written; desktop-specific settings
are not modified. Restart applications; existing XSettings managers, portals
and environment overrides may take precedence.
EOF
# Check that a different package does not already own any private payload.
while IFS= read -r -d '' f; do
    rel=${f#"$config_pkg/"}
    owners=$(dpkg-query -S "/$rel" 2>/dev/null || true)
    if [[ -n "$owners" ]]; then
        while IFS= read -r line; do
            [[ "$line" == "qtcurve-configurator: /$rel" || "$line" == "qtcurve-configurator:$arch: /$rel" ]] || die "Configurator path collision: $line"
        done <<< "$owners"
    elif [[ -e "/$rel" || -L "/$rel" ]]; then
        die "Configurator path already exists outside package management: /$rel"
    fi
done < <(find "$config_pkg/usr" \( -type f -o -type l \) -print0)

# Build the tested upstream NoCSD source from a clean Git snapshot.
# Runtime does not depend on the source checkout or on TDE.
printf '\n=== Build GTK-NoCSD %s ===\n' "$nocsd_version"
mkdir -p "$work/nocsd-source"
git -C "$nocsd_src" archive HEAD | tar -xf - -C "$work/nocsd-source"
make -C "$work/nocsd-source" -j"${JOBS:-2}"
nocsd_so="$work/nocsd-source/libgtk-nocsd.so.0"
[[ -f "$nocsd_so" ]] || die 'GTK-NoCSD build did not produce libgtk-nocsd.so.0.'
readelf -d "$nocsd_so" | grep -q 'Library soname: \[libgtk-nocsd.so.0\]' || die 'Unexpected NoCSD SONAME.'
elf_arch() { readelf -h "$1" | awk '/^[[:space:]]*(Class|Data|Machine):/{print}'; }
[[ $(elf_arch "$nocsd_so") == "$(elf_arch "$stage/$lib/libqtcurve-utils.so.2.0")" ]] || die 'NoCSD architecture differs from QtCurve.'
nocsd_pkg="$pkgroot/libgtk-nocsd0"
install -D -m 0644 "$nocsd_so" "$nocsd_pkg/$lib/libgtk-nocsd.so.0"
# Standard systemd user-session activation, as in Debian's newer package.
install -d "$nocsd_pkg/usr/lib/environment.d"
cat > "$nocsd_pkg/usr/lib/environment.d/50-gtk-nocsd.conf" <<'EOF'
LD_PRELOAD=libgtk-nocsd.so.0${LD_PRELOAD:+:$LD_PRELOAD}
EOF
# Debian's Xsession is also used without systemd (Devuan, X11).
# Sourced before dbus_update-activation-env; no TDE/KDE-specific hooks.
install -d "$nocsd_pkg/etc/X11/Xsession.d"
hook="$nocsd_pkg/etc/X11/Xsession.d/80qtcurve_gtk_nocsd"
cat > "$hook" <<'EOF'
# QtCurve Unified: enable GTK-NoCSD for the X11 graphical session.
# Honor the standard environment.d override for this package.
# Never stack the old gtk3-nocsd and the new GTK-NoCSD library.
if [ -r /usr/lib/@MULTIARCH@/libgtk-nocsd.so.0 ] &&
   [ ! -e /etc/environment.d/50-gtk-nocsd.conf ] &&
   [ ! -L /etc/environment.d/50-gtk-nocsd.conf ] &&
   [ ! -e "${XDG_CONFIG_HOME:-$HOME/.config}/environment.d/50-gtk-nocsd.conf" ] &&
   [ ! -L "${XDG_CONFIG_HOME:-$HOME/.config}/environment.d/50-gtk-nocsd.conf" ]; then
    case "${LD_PRELOAD-}" in
        *libgtk3-nocsd.so*|*libgtk-nocsd.so*) ;;
        *) export LD_PRELOAD="libgtk-nocsd.so.0${LD_PRELOAD:+:$LD_PRELOAD}" ;;
    esac
fi
EOF
sed -i "s|@MULTIARCH@|$multiarch|g" "$hook"
/bin/sh -n "$hook"
printf '/etc/X11/Xsession.d/80qtcurve_gtk_nocsd\n' > "$nocsd_pkg/DEBIAN/conffiles"
printf 'activate-noawait ldconfig\n' > "$nocsd_pkg/DEBIAN/triggers"
# Do not overwrite another package's library or activation files.
for rel in "$lib/libgtk-nocsd.so.0" usr/lib/environment.d/50-gtk-nocsd.conf etc/X11/Xsession.d/80qtcurve_gtk_nocsd; do
    owners=$(dpkg-query -S "/$rel" 2>/dev/null || true)
    if [[ -n "$owners" ]]; then
        while IFS= read -r line; do
            [[ "$line" == "libgtk-nocsd0: /$rel" || "$line" == "libgtk-nocsd0:$arch: /$rel" ]] || die "NoCSD path collision: $line"
        done <<< "$owners"
    elif [[ -e "/$rel" || -L "/$rel" ]]; then
        die "NoCSD path already exists outside package management: /$rel"
    fi
done
nocsd_doc="$nocsd_pkg/usr/share/doc/libgtk-nocsd0"
{
    printf 'Upstream: GTK-NoCSD (MorsMortium)\nSource: https://codeberg.org/MorsMortium/GTK-NoCSD\nGit commit: %s\n' "$nocsd_commit"
    printf 'License: GPL-3.0-or-later (see /usr/share/common-licenses/GPL-3).\n'
} > "$nocsd_doc/copyright"
for f in COPYING LICENSE LICENSE.txt LICENSE.md README README.md; do
    [[ ! -f "$work/nocsd-source/$f" ]] || cp "$work/nocsd-source/$f" "$nocsd_doc/$f"
done
cat > "$nocsd_doc/README.Debian" <<'EOF'
Locally rebuilt GTK-NoCSD, installed by QtCurve Unified.
Automatic activation: Debian Xsession (X11, including Devuan without systemd)
and environment.d (systemd user services). Start a new graphical login session.
The upstream library may intentionally skip some desktops/apps; a compositor
must support server-side decorations. Existing processes are not changed.
To disable default activation, mask 50-gtk-nocsd.conf with an empty file in
/etc/environment.d or ~/.config/environment.d, then log out and back in.
The Xsession hook also honors XDG_CONFIG_HOME. It skips any matching override.
Do not use the older gtk3-nocsd simultaneously. Only the built architecture
is supplied. Foreign-architecture programs can warn about a missing preload.
No /etc/ld.so.preload or desktop-specific user login files are modified.
EOF

# Native private ABI dependencies. These are provided by the system Qt core packages.
qt5_abi=$(dpkg-query -W -f='${Provides}\n' "libqt5core5t64:$arch" | grep -oE 'qtbase-abi-[0-9-]+' | sort -u) || die 'Cannot determine Qt5 private ABI.'
qt6_abi=$(dpkg-query -W -f='${Provides}\n' "libqt6core6t64:$arch" | grep -oE 'qt6-base-private-abi \(= [^)]+\)' | sort -u) || die 'Cannot determine Qt6 private ABI.'
[[ -n "$qt5_abi" && "$qt5_abi" != *$'\n'* && -n "$qt6_abi" && "$qt6_abi" != *$'\n'* ]] || die 'Ambiguous Qt private ABI.'

# Tell dpkg-shlibdeps about the new libraries, rather than linking package
# dependencies against the older system copy of QtCurve.
printf 'libqtcurve-utils 2 libqtcurve-utils2 (= %s)\n' "$version" > "$pkgroot/libqtcurve-utils2/DEBIAN/shlibs"
printf 'libqtcurve-cairo 1 libqtcurve-cairo1 (= %s)\n' "$version" > "$pkgroot/libqtcurve-cairo1/DEBIAN/shlibs"
cat "$pkgroot/libqtcurve-utils2/DEBIAN/shlibs" "$pkgroot/libqtcurve-cairo1/DEBIAN/shlibs" > "$pkgroot/shlibs.local"
for p in libqtcurve-utils2 libqtcurve-cairo1; do
    printf 'activate-noawait ldconfig\n' > "$pkgroot/$p/DEBIAN/triggers"
done

# Minimal source control metadata required by dpkg-shlibdeps. No debian/
# directory in the actual checkout is modified.
{
    printf 'Source: qtcurve\nSection: misc\nPriority: optional\nMaintainer: %s\nStandards-Version: 4.7.0\n\n' "$maintainer"
    for p in "${packages[@]}"; do
        a=any; [[ "$p" == qtcurve ]] && a=all
        printf 'Package: %s\nArchitecture: %s\nDescription: Local QtCurve rebuild\n\n' "$p" "$a"
    done
} > "$pkgroot/control"

# Append a relation if it is not already present (exact match).
append_relation() {
    local current=$1 item=$2
    case ", $current, " in
        *", $item, "*) printf '%s' "$current" ;;
        *) printf '%s%s%s' "$current" "${current:+, }" "$item" ;;
    esac
}

printf '\n=== Build packages and calculate dependencies ===\n'
for p in "${packages[@]}"; do
    a=$arch; section=libs; depends=; breaks=; replaces=; conflicts=
    pversion=$version; homepage=https://invent.kde.org/system/qtcurve
    longdesc="Locally rebuilt QtCurve from the GTK2/Qt5/Qt6 checkout."
    if [[ "$p" != qtcurve ]]; then
        elf_args=()
        while IFS= read -r -d '' f; do
            if readelf -h "$f" >/dev/null 2>&1; then elf_args+=("-e$f"); fi
        done < <(find "$pkgroot/$p" -type f -print0)
        ((${#elf_args[@]} > 0)) || die "No ELF objects in $p"
        vars=$(cd "$work" && dpkg-shlibdeps -O "-L$pkgroot/shlibs.local" "-l$stage/$lib" "-l/$lib" "-S$pkgroot/libqtcurve-utils2" "-S$pkgroot/libqtcurve-cairo1" "-x$p" "${elf_args[@]}") || die "dpkg-shlibdeps failed for $p"
        depends=$(printf '%s\n' "$vars" | sed -n 's/^shlibs:Depends=//p')
        [[ -n "$depends" ]] || die "No runtime dependency information for $p"
    fi
    case "$p" in
        libqtcurve-utils2)
            desc='QtCurve common runtime library';
            breaks="gtk2-engines-qtcurve (<< $version), kde-style-qtcurve-qt5 (<< $version), kde-style-qtcurve-qt6 (<< $version)" ;;
        libqtcurve-cairo1) desc='QtCurve Cairo runtime library' ;;
        gtk2-engines-qtcurve)
            section=gnome; desc='QtCurve GTK2 theme and widget engine'
            depends=$(append_relation "$depends" "libqtcurve-utils2 (= $version)")
            depends=$(append_relation "$depends" "libqtcurve-cairo1 (= $version)")
            depends=$(append_relation "$depends" perl) ;;
        kde-style-qtcurve-qt5)
            section=kde; desc='QtCurve Qt5 widget style (standalone)'
            depends=$(append_relation "$depends" "libqtcurve-utils2 (= $version)")
            depends=$(append_relation "$depends" "$qt5_abi") ;;
        kde-style-qtcurve-qt6)
            section=kde; desc='QtCurve Qt6 widget style (standalone)'
            depends=$(append_relation "$depends" "libqtcurve-utils2 (= $version)")
            depends=$(append_relation "$depends" "$qt6_abi") ;;
        libgtk-nocsd0)
            pversion=$nocsd_version; homepage=https://codeberg.org/MorsMortium/GTK-NoCSD
            desc='Disable GTK client-side decorations'; conflicts='gtk3-nocsd, libgtk3-nocsd0'
            longdesc='GTK3, GTK4 and libadwaita server-side decorations; automatic graphical-session activation.' ;;
        qtcurve-configurator)
            section=kde; desc='QtCurve Unified standalone style configurator'
            longdesc='Qt6 style editor, private live preview, GTK3/GTK4 generator, independent GTK2/GTK3/GTK4 theme and font settings, and GTK-NoCSD settings.'
            depends=$(append_relation "$depends" "libqtcurve-utils2 (= $version)")
            depends=$(append_relation "$depends" "kde-style-qtcurve-qt6 (= $version)")
            depends=$(append_relation "$depends" "$qt6_abi")
            depends=$(append_relation "$depends" python3)
            depends=$(append_relation "$depends" hicolor-icon-theme)
            depends=$(append_relation "$depends" "libgtk-nocsd0 (>= $nocsd_version)") ;;
        qtcurve)
            a=all; section=kde; desc='QtCurve Unified styles, configurator and GTK-NoCSD (metapackage)'
            depends="gtk2-engines-qtcurve (= $version), kde-style-qtcurve-qt5 (= $version), kde-style-qtcurve-qt6 (= $version), qtcurve-configurator (= $version), qtcurve-l10n, libgtk-nocsd0 (>= $nocsd_version)" ;;
    esac
    for other in "${packages[@]}"; do
        if [[ ${transfers["$p:$other"]:-0} == 1 ]]; then
            breaks=$(append_relation "$breaks" "$other (<< $version)")
            replaces=$(append_relation "$replaces" "$other (<< $version)")
        fi
    done
    {
        printf 'Package: %s\nVersion: %s\nArchitecture: %s\nSection: %s\nPriority: optional\nMaintainer: %s\n' "$p" "$pversion" "$a" "$section" "$maintainer"
        [[ -z "$depends" ]] || printf 'Depends: %s\n' "$depends"
        [[ -z "$breaks" ]] || printf 'Breaks: %s\n' "$breaks"
        [[ -z "$replaces" ]] || printf 'Replaces: %s\n' "$replaces"
        [[ -z "$conflicts" ]] || printf 'Conflicts: %s\n' "$conflicts"
        printf 'Homepage: %s\nInstalled-Size: %s\nDescription: %s\n %s\n' "$homepage" "$(du -sk "$pkgroot/$p" | cut -f1)" "$desc" "$longdesc"
    } > "$pkgroot/$p/DEBIAN/control"
    # Debian package verification data, limited to regular payload files, excluding conffiles.
    (cd "$pkgroot/$p" && find usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums)
    file="$work/output/${p}_${pversion}_${a}.deb"
    dpkg-deb --root-owner-group --build "$pkgroot/$p" "$file"
    [[ $(dpkg-deb -f "$file" Package) == "$p" && $(dpkg-deb -f "$file" Version) == "$pversion" ]] || die "Metadata mismatch: $p"
    dpkg-deb --contents "$file" >/dev/null
    printf '%s: %s\n' "$p" "$depends"
done

# Publish the complete set only after every package has passed its checks.
[[ ! -e "$out" && ! -L "$out" ]] || die "Output directory appeared during build: $out"
mv -T -- "$work/output" "$out"
printf '\n=== OK: all eight packages ===\n'
printf '%s\n' "$out"/*.deb
printf '\nSimulate installation from the checkout root:\n  apt-get -s install ./build/debs-v5/*.deb\n'
printf '\nGTK-NoCSD: log out and back in after installing. No TDE-specific setup.\n'
printf '\nNote: existing QtCurve translations and TDE plugin are not rebuilt.\nThe Qt6 configurator includes its own private preview and configuration module. No global KDE configuration plugin is installed.\nLaunch after installation: qtcurve-configurator\n'
