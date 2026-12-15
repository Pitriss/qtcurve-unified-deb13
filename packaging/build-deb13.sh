#!/usr/bin/env bash
# Build a local Debian 13 release package set from the current QtCurve Unified checkout.
# Run from the project root. This script never installs packages or changes desktop settings.
set -Eeuo pipefail
export LC_ALL=C
umask 022

die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
need() { command -v "$1" >/dev/null 2>&1 || die "Missing command: $1"; }
for cmd in git cmake ctest dpkg dpkg-deb dpkg-query dpkg-architecture dpkg-shlibdeps readelf nm c++filt realpath find sort awk grep mktemp cp install pkg-config python3 sha256sum md5sum sed date apt-get du cut tee tail tr dirname cat mv chmod xargs mkdir rm; do need "$cmd"; done

root=$(pwd -P)
[[ $(git rev-parse --show-toplevel 2>/dev/null || true) == "$root" ]] || die 'Run from the QtCurve Unified Git root.'
[[ -d "$root/.log" && -d "$root/.tmp" ]] || die 'Bridge-managed .log and .tmp must exist.'
exec > >(tee "$root/.log/qtcurve-release-package.log") 2>&1
# The root is the only source checkout. Never clone or read the old validation tree.
upstream="$root"
[[ -z ${QTC_UPSTREAM:-} ]] || die 'QTC_UPSTREAM is obsolete; unset it and use the root checkout.'
tmp=$(realpath "$root/.tmp")
build="$tmp/build-deb13-full"
[[ ! -L "$build" ]] || die "Build directory must not be a symlink: $build"
[[ ! -e "$build" || -d "$build" ]] || die "Invalid build directory: $build"
if [[ -f "$build/CMakeCache.txt" ]]; then
    cached_source=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build/CMakeCache.txt")
    [[ "$cached_source" == "$root" ]] || die "Build cache belongs to another source tree: $cached_source"
fi
for file in CMakeLists.txt COPYING qt4/common/common.h qt5/common/common.h qt6/common/common.h qt6/config/standalone.cpp qt6/config/CMakeLists.txt qt6/configurator/CMakeLists.txt qt6/kwin6/decoration.cpp gtk3/generate-theme.py gtk3/test_generate_theme.py widget-gallery/gtk3-gallery.py widget-gallery/gtk4-gallery.py widget-gallery/capture-screenshots.sh; do
    [[ -f "$root/$file" ]] || die "Full source tree is missing: $file"
done
[[ -x /usr/bin/python3 ]] || die 'Debian system Python not found: /usr/bin/python3'
[[ ${JOBS:-2} =~ ^[1-9][0-9]*$ ]] || die 'JOBS must be a positive integer.'
[[ $(dpkg --print-architecture) == amd64 || $(dpkg --print-architecture) == arm64 ]] || die 'This release helper targets Debian amd64/arm64.'
if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    [[ ${ID:-} == debian && ${VERSION_ID:-} == 13 ]] || die 'This package set must be built on Debian 13.'
fi
# Downstream release tags are independent of QtCurve's internal format version.
commit=$(git -C "$upstream" rev-parse --short=12 HEAD)
tag=${QTC_RELEASE_TAG:-$(git -C "$upstream" describe --exact-match --tags HEAD 2>/dev/null || true)}
[[ "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || die 'A normal release tag vMAJOR.MINOR.PATCH is required.'
[[ $(git -C "$upstream" rev-parse --verify "refs/tags/$tag^{commit}") == $(git -C "$upstream" rev-parse HEAD) ]] || die 'Release tag does not identify HEAD.'
git -C "$upstream" diff --quiet HEAD -- || die 'Tracked source changes are not allowed in a release build.'
describe="$tag"
version="1.9.0~rc1+unified.${tag}-1~deb13u1"
dpkg --compare-versions "$version" eq "$version" || die "Invalid Debian package version: $version"
out="$build/debs-release-${version}"
[[ ! -e "$out" && ! -L "$out" ]] || die "Output already exists: $out. Remove that exact release output directory before rebuilding."


printf 'Source root: %s\nPhysical build directory: %s\n' "$root" "$build"
printf '=== CONFIGURE FULL SOURCE TREE ===\n'
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR="lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)" -DENABLE_QT4=OFF -DENABLE_QT5=ON -DENABLE_QT6=ON -DENABLE_GTK2=ON -DQTC_QT5_ENABLE_KDE=OFF -DQTC_QT6_ENABLE_KDE=OFF -DQTC_QT6_ENABLE_KF6_CONFIGURATOR=ON -DQTC_QT6_ENABLE_STANDALONE_CONFIGURATOR=ON -DQTC_QT6_ENABLE_KWIN6=ON -DQTC_ENABLE_X11=ON -DQTC_BUILD_WIDGET_GALLERY=ON -DQTC_INSTALL_PO=OFF -DQTC_UTILSLIB_INFIX= -DBUILD_TESTING=ON -DPython3_EXECUTABLE=/usr/bin/python3 2>&1 | tee "$root/.log/qtcurve-release-configure.log"

cache_bool() {
    local key=$1 expected=$2 entry actual cache_type
    # qtc_option() variables are supplied with -D but are not declared with
    # option(); CMake therefore stores them as UNINITIALIZED, not BOOL.
    # Native option() variables are normally BOOL. Accept either cache type
    # while still validating the exact effective ON/OFF value.
    entry=$(grep -m 1 "^${key}:" "$build/CMakeCache.txt" || true)
    [[ -n "$entry" ]] || die "$key is missing from $build/CMakeCache.txt. Reconfigure with -D${key}=${expected}."
    cache_type=${entry%%=*}
    cache_type=${cache_type#*:}
    actual=${entry#*=}
    [[ "${actual^^}" == "${expected^^}" ]] || die "$key must be $expected in $build/CMakeCache.txt (found: ${actual:-unset}, cache type: $cache_type)."
    printf 'CMake option %-42s %s (cache type: %s)\n' "$key" "${actual^^}" "$cache_type"
}
cache_bool ENABLE_QT4 OFF
cache_bool ENABLE_QT5 ON
cache_bool ENABLE_QT6 ON
cache_bool ENABLE_GTK2 ON
cache_bool QTC_QT5_ENABLE_KDE OFF
cache_bool QTC_QT6_ENABLE_KDE OFF
cache_bool QTC_QT6_ENABLE_KF6_CONFIGURATOR ON
cache_bool QTC_QT6_ENABLE_KWIN6 ON
cache_bool QTC_QT6_ENABLE_STANDALONE_CONFIGURATOR ON
cache_bool QTC_BUILD_WIDGET_GALLERY ON
cache_bool QTC_INSTALL_PO OFF
cache_bool BUILD_TESTING ON

cache_bool QTC_ENABLE_X11 ON


arch=$(dpkg --print-architecture)
multiarch=$(dpkg-architecture -a"$arch" -qDEB_HOST_MULTIARCH)
maintainer='Pitriss <5106460+Pitriss@users.noreply.github.com>'
homepage='https://github.com/Pitriss/qtcurve-unified-deb13'
packages=(libqtcurve-utils2 libqtcurve-cairo1 gtk2-engines-qtcurve kde-style-qtcurve-qt5 kde-style-qtcurve-qt6 kwin-decoration-qtcurve qtcurve-gtk-theme-generator qtcurve-configurator qtcurve-kf6-support qtcurve-widget-gallery qtcurve)

work=$(mktemp -d "$build/qtcurve-release.XXXXXX")
cleanup() { rm -rf -- "$work"; }
trap cleanup EXIT
stage="$work/stage"
pkgroot="$work/debian"
output="$work/output"
mkdir -p "$stage" "$pkgroot" "$output"

printf '=== BUILD ALL ENABLED COMPONENTS ===\n'
(set -o pipefail; cmake --build "$build" --parallel "${JOBS:-2}" 2>&1 | tee "$root/.log/qtcurve-release-build.log")
printf '\n=== RUN CTEST ===\n'
(set -o pipefail; ctest --test-dir "$build" --output-on-failure 2>&1 | tee "$root/.log/qtcurve-release-ctest.log")
printf '\n=== RUN FULL STANDALONE CONFIGURATOR AND GTK GENERATOR TESTS ===\n'
cmake --build "$build" --target qtcurve-configurator-check --parallel "${JOBS:-2}" 2>&1 | tee "$root/.log/qtcurve-release-configurator-tests.log"

# Stage the actual CMake install tree under /usr without touching the host filesystem.
printf '\n=== STAGE INSTALL TREE ===\n'
(set -o pipefail; DESTDIR="$stage" cmake --install "$build" --prefix /usr 2>&1 | tee "$root/.log/qtcurve-release-stage-install.log")

# Verify every required runtime artifact before splitting the stage into packages.
find_one() {
    local name=$1 result
    result=$(find "$stage" -type f -name "$name" -print -quit)
    [[ -n "$result" ]] || die "Required staged file is missing: $name"
    printf '%s' "$result"
}
utils_file=$(find_one 'libqtcurve-utils.so.2*')
cairo_file=$(find_one 'libqtcurve-cairo.so.1*')
qt5_file=$(find "$stage" -type f -path '*/qt5/plugins/styles/qtcurve.so' -print -quit)
qt6_file=$(find "$stage" -type f -path '*/qt6/plugins/styles/qtcurve.so' -print -quit)
kwin_file=$(find "$stage" -type f -name 'liborg.kde.qtcurve.so' -print -quit)
expected_kwin_file="$stage/usr/lib/$multiarch/qt6/plugins/org.kde.kdecoration3/liborg.kde.qtcurve.so"
[[ "$kwin_file" == "$expected_kwin_file" ]] || die "KDecoration3 plugin is not in Debian's Qt6 plugin path: ${kwin_file#"$stage"/} (expected: usr/lib/$multiarch/qt6/plugins/org.kde.kdecoration3/liborg.kde.qtcurve.so). Reconfigure with the Qt6 plugin root as KDE_INSTALL_PLUGINDIR."
gtk2_file=$(find "$stage" -type f -path '*/gtk-2.0/2.10.0/engines/libqtcurve.so' -print -quit)
configurator_file=$(find "$stage" -type f -path '*/bin/qtcurve-configurator' -print -quit)
kf6_configurator_file=$(find "$stage" -type f -path '*/bin/qtcurve-configurator-kf6' -print -quit)
kf6_module_file=$(find "$stage" -type f -path '*/qt6/plugins/*kstyle_qtcurve6_config.so' -print -quit)
kf6_rc_file=$(find "$stage" -type f -path '*/share/kxmlgui5/QtCurve/QtCurveui.rc' -print -quit)
gallery_file=$(find "$stage" -type f -path '*/bin/qtc-widget-gallery-qt6' -print -quit)
generator_file=$(find "$stage" -type f -path '*/share/qtcurve/generate-theme.py' -print -quit)
[[ -n "$qt5_file" ]] || die 'Qt5 style plugin not found in staged install tree.'
[[ -n "$qt6_file" ]] || die 'Qt6 style plugin not found in staged install tree.'
[[ -n "$kwin_file" ]] || die 'KDecoration3 plugin liborg.kde.qtcurve.so not found in staged install tree.'
[[ -n "$gtk2_file" ]] || die 'GTK2 engine not found in staged install tree.'
[[ -n "$configurator_file" ]] || die 'Standalone Qt6 configurator not found in staged install tree.'
[[ -n "$kf6_configurator_file" && -n "$kf6_module_file" && -n "$kf6_rc_file" ]] || die 'KF6 launcher, config module or XMLGUI resource is missing from staged install tree.'
[[ -f "$stage/usr/share/applications/qtcurve-configurator-kf6.desktop" ]] || die 'KF6 configurator desktop entry is missing.'

printf '\n=== VERIFY GRADIENT SYMBOL ISOLATION AND KF6 SEPARATION ===\n'
for plugin in "$qt5_file" "$qt6_file"; do
    # Capture the complete symbol table before grep: avoid pipefail/SIGPIPE.
    nm -D -C --defined-only "$plugin" > "$work/gradient-symbols.txt"
    if grep -E '(^|[[:space:]])(Gradient|GradientStop|GradientStopCont)::' "$work/gradient-symbols.txt"; then
        die "Global gradient symbol leaked from $plugin"
    fi
    printf 'PASS: no global Gradient symbols in %s\n' "${plugin#"$stage"/}"
done
for component in "$qt6_file" "$configurator_file"; do
    readelf -d "$component" > "$work/elf-dynamic.txt"
    if grep -E 'NEEDED.*libKF6' "$work/elf-dynamic.txt"; then
        die "Pure Qt6 component has a direct KF6 dependency: $component"
    fi
done
readelf -d "$kf6_module_file" > "$work/elf-dynamic.txt"
grep -E 'NEEDED.*libKF6' "$work/elf-dynamic.txt" >/dev/null || die 'KF6 module does not link to KF6.'
nm -D --defined-only "$kf6_module_file" > "$work/kf6-symbols.txt"
grep -E '[[:space:]]allocate_kstyle_config$' "$work/kf6-symbols.txt" >/dev/null || die 'KF6 module does not export its configurator factory.'

[[ -n "$gallery_file" ]] || die 'Qt6 Widget Gallery executable not found in staged install tree.'
[[ -n "$generator_file" ]] || die 'GTK3/GTK4 theme generator not found in staged install tree.'
readelf -d "$utils_file" | grep -q 'Library soname: \[libqtcurve-utils.so.2\]' || die 'Unexpected QtCurve utils SONAME.'
readelf -d "$cairo_file" | grep -q 'Library soname: \[libqtcurve-cairo.so.1\]' || die 'Unexpected QtCurve Cairo SONAME.'
for p in "${packages[@]}"; do
    mkdir -p "$pkgroot/$p/DEBIAN" "$pkgroot/$p/usr/share/doc/$p"
    if [[ "$p" != qtcurve ]]; then
        { printf 'QtCurve upstream: https://invent.kde.org/system/qtcurve\nSource commit: %s\nSource description: %s\nLocal source changes: %s\n\n' "$commit" "$describe" "$(git -C "$upstream" status --short | tr '\n' ';')"; cat "$upstream/COPYING"; } > "$pkgroot/$p/usr/share/doc/$p/copyright"
        printf 'QtCurve Unified release build %s\nUpstream commit: %s\nUpstream description: %s\nBuilt on Debian architecture: %s\n' "$version" "$commit" "$describe" "$arch" > "$pkgroot/$p/usr/share/doc/$p/build-info"
    fi
done
printf 'Meta-package for the complete QtCurve Unified Debian 13 release.\n' > "$pkgroot/qtcurve/usr/share/doc/qtcurve/README.Debian"
printf 'The GTK3/GTK4 CSS generator is shipped separately from the native GTK2 engine.\n' > "$pkgroot/qtcurve-gtk-theme-generator/usr/share/doc/qtcurve-gtk-theme-generator/README.Debian"

# Route staged install payloads into their runtime packages. Unknown files are fatal.
while IFS= read -r -d '' f; do
    rel=${f#"$stage/"}
    case "$rel" in
        */libqtcurve-utils.so.2|*/libqtcurve-utils.so.2.*) p=libqtcurve-utils2 ;;
        */libqtcurve-utils.so) [[ -L "$f" ]] || die "Unexpected unversioned utils library: $rel"; continue ;;
        */libqtcurve-cairo.so.1|*/libqtcurve-cairo.so.1.*) p=libqtcurve-cairo1 ;;
        */libqtcurve-cairo.so) [[ -L "$f" ]] || die "Unexpected unversioned Cairo library: $rel"; continue ;;
        */qt5/plugins/styles/qtcurve.so) p=kde-style-qtcurve-qt5 ;;
        */qt6/plugins/styles/qtcurve.so) p=kde-style-qtcurve-qt6 ;;
        */org.kde.kdecoration3/liborg.kde.qtcurve.so) p=kwin-decoration-qtcurve ;;
        */gtk-2.0/2.10.0/engines/libqtcurve.so|usr/share/themes/QtCurve/*) p=gtk2-engines-qtcurve ;;
        usr/bin/qtcurve-configurator|usr/share/applications/qtcurve-configurator.desktop|usr/share/doc/qtcurve-configurator/*|usr/share/doc/qtcurve-qt6-configurator/*) p=qtcurve-configurator ;;
        usr/bin/qtcurve-configurator-kf6|usr/share/applications/qtcurve-configurator-kf6.desktop|*/qt6/plugins/*kstyle_qtcurve6_config.so|usr/share/kxmlgui5/QtCurve/*) p=qtcurve-kf6-support ;;
        usr/share/qtcurve/generate-theme.py) p=qtcurve-gtk-theme-generator ;;
        usr/bin/qtc-widget-gallery-qt6|usr/share/qtcurve/widget-gallery/*|usr/share/doc/qtcurve-widget-gallery/*) p=qtcurve-widget-gallery ;;
        *) die "Unclassified staged install file (will not be discarded): $rel" ;;
    esac
    # Older standalone-only Debian packaging may set this documentation path.
    # Normalize it to the existing full-package name.
    if [[ "$rel" == usr/share/doc/qtcurve-qt6-configurator/* ]]; then
        rel="usr/share/doc/qtcurve-configurator/${rel#usr/share/doc/qtcurve-qt6-configurator/}"
    fi
    dest="$pkgroot/$p/$rel"
    mkdir -p "$(dirname "$dest")"
    cp -a -- "$f" "$dest"
done < <(find "$stage" \( -type f -o -type l \) -print0 | sort -z)

# The upstream capture helper assumes a build tree. Replace it with an installed-layout helper.
gallery_data="$pkgroot/qtcurve-widget-gallery/usr/share/qtcurve/widget-gallery"
[[ -d "$gallery_data" ]] || die 'Widget Gallery data directory missing from package stage.'
[[ -x "$gallery_data/gtk3-gallery.py" && -x "$gallery_data/gtk4-gallery.py" && -x "$gallery_data/capture-screenshots.sh" ]] || die 'One or more GTK gallery frontends are missing from the staged install tree.'
[[ -f "$pkgroot/qtcurve-configurator/usr/share/applications/qtcurve-configurator.desktop" ]] || die 'Configurator desktop entry is missing from the staged install tree.'
cat > "$gallery_data/capture-screenshots.sh" <<'CAPTURE_EOF'
#!/usr/bin/env bash
set -euo pipefail
DATA_DIR=/usr/share/qtcurve/widget-gallery
QT_APP=/usr/bin/qtc-widget-gallery-qt6
OUTPUT_DIR=${1:-"$PWD"}
if [[ ! -d "$OUTPUT_DIR" ]]; then
    printf 'ERROR: screenshot output directory does not exist: %s\n' "$OUTPUT_DIR" >&2
    exit 1
fi
for file in "$DATA_DIR/gtk3-gallery.py" "$DATA_DIR/gtk4-gallery.py" "$QT_APP"; do
    [[ -x "$file" ]] || { printf 'ERROR: required gallery component missing: %s\n' "$file" >&2; exit 1; }
done
PAGES=(buttons inputs ranges containers lists menus states dialogs)
VARIANTS=(light)
if [[ ${QTC_GALLERY_CAPTURE_DARK:-0} == 1 ]]; then VARIANTS+=(dark); fi
for variant in "${VARIANTS[@]}"; do
    theme_args=()
    [[ "$variant" != dark ]] || theme_args+=(--dark)
    for page in "${PAGES[@]}"; do
        gtk3_args=(--page "$page" "${theme_args[@]}")
        gtk4_args=(--page "$page" "${theme_args[@]}")
        [[ -z ${QTC_GALLERY_GTK3_CSS:-} ]] || gtk3_args+=(--css "$QTC_GALLERY_GTK3_CSS")
        [[ -z ${QTC_GALLERY_GTK4_CSS:-} ]] || gtk4_args+=(--css "$QTC_GALLERY_GTK4_CSS")
        python3 "$DATA_DIR/gtk3-gallery.py" "${gtk3_args[@]}" --screenshot "$OUTPUT_DIR/gtk3-$variant-$page.png"
        python3 "$DATA_DIR/gtk4-gallery.py" "${gtk4_args[@]}" --screenshot "$OUTPUT_DIR/gtk4-$variant-$page.png"
        "$QT_APP" --page "$page" --style QtCurve "${theme_args[@]}" --screenshot "$OUTPUT_DIR/qt6-$variant-$page.png"
    done
done
printf '\nScreenshots written to: %s\n' "$OUTPUT_DIR"
CAPTURE_EOF
chmod 0755 "$gallery_data/capture-screenshots.sh"

# Provide simple launchers for the GTK frontends in the gallery package.
install -d "$pkgroot/qtcurve-widget-gallery/usr/bin"
cat > "$pkgroot/qtcurve-widget-gallery/usr/bin/qtcurve-widget-gallery-gtk3" <<'LAUNCH3_EOF'
#!/bin/sh
exec python3 /usr/share/qtcurve/widget-gallery/gtk3-gallery.py "$@"
LAUNCH3_EOF
cat > "$pkgroot/qtcurve-widget-gallery/usr/bin/qtcurve-widget-gallery-gtk4" <<'LAUNCH4_EOF'
#!/bin/sh
exec python3 /usr/share/qtcurve/widget-gallery/gtk4-gallery.py "$@"
LAUNCH4_EOF
cat > "$pkgroot/qtcurve-widget-gallery/usr/bin/qtcurve-widget-gallery-capture" <<'LAUNCHCAP_EOF'
#!/bin/sh
exec /usr/share/qtcurve/widget-gallery/capture-screenshots.sh "$@"
LAUNCHCAP_EOF
chmod 0755 "$pkgroot/qtcurve-widget-gallery/usr/bin/qtcurve-widget-gallery-gtk3" "$pkgroot/qtcurve-widget-gallery/usr/bin/qtcurve-widget-gallery-gtk4" "$pkgroot/qtcurve-widget-gallery/usr/bin/qtcurve-widget-gallery-capture"

# Internal shlibs allow dpkg-shlibdeps to resolve the freshly built QtCurve libraries.
# dpkg-shlibdeps requires debian/control and package build metadata, even with -O.
printf 'libqtcurve-utils 2 libqtcurve-utils2 (= %s)\n' "$version" > "$pkgroot/libqtcurve-utils2/DEBIAN/shlibs"
printf 'libqtcurve-cairo 1 libqtcurve-cairo1 (= %s)\n' "$version" > "$pkgroot/libqtcurve-cairo1/DEBIAN/shlibs"
printf '%s\n%s\n' "$(cat "$pkgroot/libqtcurve-utils2/DEBIAN/shlibs")" "$(cat "$pkgroot/libqtcurve-cairo1/DEBIAN/shlibs")" > "$work/shlibs.local"
printf 'Package: libqtcurve-utils2\nVersion: %s\nArchitecture: %s\nDescription: QtCurve common runtime library\n' "$version" "$arch" > "$pkgroot/libqtcurve-utils2/DEBIAN/control"
printf 'Package: libqtcurve-cairo1\nVersion: %s\nArchitecture: %s\nDescription: QtCurve Cairo runtime library\n' "$version" "$arch" > "$pkgroot/libqtcurve-cairo1/DEBIAN/control"

append_dep() {
    local current=$1 item=$2
    case ", $current, " in
        *", $item,"*) printf '%s' "$current" ;;
        *) printf '%s%s%s' "$current" "${current:+, }" "$item" ;;
    esac
}

# dpkg-shlibdeps requires debian/control even when -O is used. Use the normal
# Debian source-package layout; this temporary metadata is not included in the
# binary package payloads.
mkdir -p "$pkgroot"
{
    printf 'Source: qtcurve-unified\nSection: misc\nPriority: optional\nMaintainer: %s\nStandards-Version: 4.7.0\n\n' "$maintainer"
    for package_name in "${packages[@]}"; do
        package_arch=$arch
        [[ "$package_name" != qtcurve ]] || package_arch=all
        printf 'Package: %s\nArchitecture: %s\nDescription: QtCurve Unified release package\n\n' "$package_name" "$package_arch"
    done
} > "$pkgroot/control"

# dpkg-shlibdeps also expects every debian/<package> build tree to contain its
# DEBIAN/control file before ELF dependency analysis. These provisional
# controls are replaced with final controls containing calculated Depends.
for package_name in "${packages[@]}"; do
    package_arch=$arch
    [[ "$package_name" != qtcurve ]] || package_arch=all
    cat > "$pkgroot/$package_name/DEBIAN/control" <<EOF
Package: $package_name
Version: $version
Architecture: $package_arch
Section: misc
Priority: optional
Maintainer: $maintainer
Description: QtCurve Unified release package
EOF
done

# Search staged package trees, not the DESTDIR tree, so dpkg-shlibdeps can
# associate the ELF objects and their shlibs metadata with binary packages.
# Mandatory arguments to dpkg-shlibdeps short options (-L, -l, -x) are attached.
lib_search_args=()
while IFS= read -r dir; do lib_search_args+=("-l$dir"); done < <(find "$pkgroot" -type f -name '*.so*' -printf '%h\n' | sort -u)
lib_search_args+=("-l/usr/lib/$multiarch" "-l/usr/lib")

# Debian control metadata and runtime dependencies.
for p in "${packages[@]}"; do
    depends= recommends= section=libs description= long_description= architecture=$arch
    case "$p" in
        libqtcurve-utils2) section=libs; description='QtCurve common runtime library'; long_description='Shared runtime library used by the QtCurve Unified engines.' ;;
        libqtcurve-cairo1) section=libs; description='QtCurve Cairo runtime library'; long_description='Cairo drawing support used by the QtCurve GTK2 engine.' ;;
        gtk2-engines-qtcurve) section=gnome; description='QtCurve GTK2 theme and widget engine'; long_description='Native GTK2 engine and GTK2 theme assets for QtCurve Unified.'; depends=$(append_dep "$depends" "libqtcurve-utils2 (= $version)"); depends=$(append_dep "$depends" "libqtcurve-cairo1 (= $version)") ;;
        kde-style-qtcurve-qt5) section=kde; description='QtCurve Qt5 widget style'; long_description='Native Qt5 QStyle plugin for QtCurve Unified.'; depends=$(append_dep "$depends" "libqtcurve-utils2 (= $version)") ;;
        kde-style-qtcurve-qt6) section=kde; description='QtCurve Qt6 widget style'; long_description='Native Qt6 QStyle plugin for QtCurve Unified.'; depends=$(append_dep "$depends" "libqtcurve-utils2 (= $version)") ;;
        kwin-decoration-qtcurve) section=kde; description='QtCurve KWin 6 window decoration'; long_description='KDecoration3 plugin for KWin 6 / KDE Plasma 6.'; depends=$(append_dep "$depends" "kde-style-qtcurve-qt6 (= $version)") ;;
        qtcurve-gtk-theme-generator) section=gnome; description='QtCurve GTK3 and GTK4 theme generator'; long_description='Generates GTK3 and GTK4 CSS themes from QtCurve settings and a KDE/TDE palette.'; depends=$(append_dep "$depends" python3) ;;
        qtcurve-configurator) section=kde; description='QtCurve Unified standalone configurator'; long_description='KDE Frameworks independent Qt6 configurator with GTK3/GTK4 theme generation.'; depends=$(append_dep "$depends" "kde-style-qtcurve-qt6 (= $version)"); depends=$(append_dep "$depends" "qtcurve-gtk-theme-generator (= $version)"); depends=$(append_dep "$depends" python3) ;;
        qtcurve-kf6-support) section=kde; description='QtCurve Unified KDE Frameworks 6 support'; long_description='KF6 configuration module, full KF6 configurator launcher and XMLGUI resources for the QtCurve Qt6 style.'; depends=$(append_dep "$depends" "kde-style-qtcurve-qt6 (= $version)"); depends=$(append_dep "$depends" "qtcurve-gtk-theme-generator (= $version)"); depends=$(append_dep "$depends" "libqtcurve-utils2 (= $version)"); depends=$(append_dep "$depends" python3) ;;
        qtcurve-widget-gallery) section=devel; description='QtCurve Unified widget gallery'; long_description='Qt6, GTK3 and GTK4 widget gallery and screenshot capture tools for visual testing.'; depends=$(append_dep "$depends" "kde-style-qtcurve-qt6 (= $version)"); depends=$(append_dep "$depends" python3); depends=$(append_dep "$depends" python3-gi); depends=$(append_dep "$depends" gir1.2-gtk-3.0); depends=$(append_dep "$depends" gir1.2-gtk-4.0); depends=$(append_dep "$depends" gir1.2-graphene-1.0) ;;
        qtcurve) section=kde; description='QtCurve Unified complete release'; long_description='Complete QtCurve Unified Debian 13 release: GTK2/3/4, Qt5/6, KWin 6 decoration, standalone configurator and widget gallery.'; architecture=all; depends="gtk2-engines-qtcurve (= $version), kde-style-qtcurve-qt5 (= $version), kde-style-qtcurve-qt6 (= $version), kwin-decoration-qtcurve (= $version), qtcurve-gtk-theme-generator (= $version), qtcurve-configurator (= $version), qtcurve-widget-gallery (= $version)"; recommends="qtcurve-kf6-support (= $version)" ;;
    esac

    elf_args=()
    while IFS= read -r -d '' f; do
        if readelf -h "$f" >/dev/null 2>&1; then elf_args+=("-e$f"); fi
    done < <(find "$pkgroot/$p" -type f -print0)
    if ((${#elf_args[@]})); then
        printf 'Calculating ELF dependencies: %s (%s objects)\n' "$p" "${#elf_args[@]}"
        vars=$(cd "$work" && dpkg-shlibdeps -O -L"$work/shlibs.local" "${lib_search_args[@]}" -S"$pkgroot/libqtcurve-utils2" -S"$pkgroot/libqtcurve-cairo1" -x"$p" "${elf_args[@]}") || die "dpkg-shlibdeps failed for $p"
        shlib_depends=$(printf '%s\n' "$vars" | sed -n 's/^shlibs:Depends=//p' | tail -n 1)
        [[ -n "$shlib_depends" ]] || die "dpkg-shlibdeps returned no runtime dependencies for $p"
        depends=$(append_dep "$depends" "$shlib_depends")
    fi

    old=$(dpkg-query -W -f='${Version}' "$p:$arch" 2>/dev/null || true)
    if [[ -z "$old" ]]; then old=$(dpkg-query -W -f='${Version}' "$p" 2>/dev/null || true); fi
    if [[ -n "$old" ]] && dpkg --compare-versions "$old" gt "$version"; then die "$p has newer installed version $old; refusing to prepare a downgrade to $version."; fi

    {
        printf 'Package: %s\nVersion: %s\nArchitecture: %s\nSection: %s\nPriority: optional\nMaintainer: %s\n' "$p" "$version" "$architecture" "$section" "$maintainer"
        [[ -z "$depends" ]] || printf 'Depends: %s\n' "$depends"
        [[ -z "$recommends" ]] || printf 'Recommends: %s\n' "$recommends"
        case "$p" in
            kde-style-qtcurve-qt6|qtcurve-configurator|qtcurve-gtk-theme-generator)
                # The obsolete standalone-only package bundled these same paths.
                printf 'Conflicts: qtcurve-qt6-configurator\nReplaces: qtcurve-qt6-configurator\n' ;;
        esac
        printf 'Homepage: %s\nInstalled-Size: %s\nDescription: %s\n %s\n' "$homepage" "$(du -sk "$pkgroot/$p" | cut -f1)" "$description" "$long_description"
    } > "$pkgroot/$p/DEBIAN/control"
    (cd "$pkgroot/$p" && find usr -type f -print0 | sort -z | xargs -0 -r md5sum > DEBIAN/md5sums)
    file="$output/${p}_${version}_${architecture}.deb"
    dpkg-deb --root-owner-group --build "$pkgroot/$p" "$file" >/dev/null
    [[ $(dpkg-deb -f "$file" Package) == "$p" && $(dpkg-deb -f "$file" Version) == "$version" ]] || die "Package metadata verification failed: $p"
    dpkg-deb --contents "$file" >/dev/null
    printf '%-32s %s\n' "$p" "$(dpkg-deb -f "$file" Depends 2>/dev/null || true)"
done

# Package-set manifest and a non-mutating apt simulation for the complete local set.
{
    printf 'QtCurve Unified Debian 13 release\nVersion: %s\nUpstream: %s\nCommit: %s\nArchitecture: %s\n\n' "$version" "$describe" "$commit" "$arch"
    printf 'Packages:\n'
    for f in "$output"/*.deb; do printf '  %s\n' "$(basename "$f")"; done
    printf '\nGTK3/GTK4 CSS visual parity is still being refined. Plasma Shell Style is not included.\n'
    printf 'The KWin 6 component is a KDecoration3 plugin. The pure Qt6 style and configurator have no direct KF6 dependency; the optional KF6 support package contains the KF6 configurator and module.\n'
} > "$output/README-release.txt"
(cd "$output" && sha256sum ./*.deb README-release.txt > SHA256SUMS)
if apt-get -s install "$output"/*.deb > "$root/.log/qtcurve-release-apt-simulation.log" 2>&1; then
    cp "$root/.log/qtcurve-release-apt-simulation.log" "$output/apt-install-simulation.txt"
    printf '\nAPT INSTALL SIMULATION: PASS\n'
else
    cat "$root/.log/qtcurve-release-apt-simulation.log"
    die "APT install simulation failed; release package set was not published. See .log/qtcurve-release-apt-simulation.log."
fi

mv -T -- "$output" "$out"
printf '\n=== RELEASE PACKAGES READY ===\n%s\n' "$out"
printf '\n=== PACKAGE FILES ===\n'
find "$out" -maxdepth 1 -type f -name '*.deb' -printf '%f\n' | sort
printf '\n=== PACKAGE CHECKSUMS ===\n'
cat "$out/SHA256SUMS"
printf '\nNo packages were installed. To inspect the proposed install transaction:\n  apt-get -s install %s/*.deb\n' "$out"
