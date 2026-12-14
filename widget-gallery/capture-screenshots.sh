#!/usr/bin/env bash
set -euo pipefail

SOURCE_DIR=$(cd -- "$(dirname -- "$0")" && pwd -P)
BUILD_DIR=${QTC_GALLERY_BUILD_DIR:-"$SOURCE_DIR/../build"}
OUTPUT_DIR=${1:-"$BUILD_DIR"}
QT_APP="$BUILD_DIR/widget-gallery/qtc-widget-gallery-qt6"

if [[ ! -x "$QT_APP" ]]; then
    printf 'ERROR: Qt6 gallery executable not found: %s\n' "$QT_APP" >&2
    printf 'Configure with -DQTC_BUILD_WIDGET_GALLERY=ON and build qtc-widget-gallery-qt6.\n' >&2
    exit 1
fi
if [[ ! -d "$OUTPUT_DIR" ]]; then
    printf 'ERROR: screenshot output directory does not exist: %s\n' "$OUTPUT_DIR" >&2
    exit 1
fi

export QT_PLUGIN_PATH="$BUILD_DIR/widget-gallery/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
PAGES=(buttons inputs ranges containers lists menus states dialogs)
VARIANTS=(light)
if [[ ${QTC_GALLERY_CAPTURE_DARK:-0} == 1 ]]; then VARIANTS+=(dark); fi

for variant in "${VARIANTS[@]}"; do
    theme_args=()
    if [[ "$variant" == dark ]]; then theme_args+=(--dark); fi
    for page in "${PAGES[@]}"; do
        gtk3_args=(--page "$page" "${theme_args[@]}")
        gtk4_args=(--page "$page" "${theme_args[@]}")
        if [[ -n ${QTC_GALLERY_GTK3_CSS:-} ]]; then gtk3_args+=(--css "$QTC_GALLERY_GTK3_CSS"); fi
        if [[ -n ${QTC_GALLERY_GTK4_CSS:-} ]]; then gtk4_args+=(--css "$QTC_GALLERY_GTK4_CSS"); fi
        python3 "$SOURCE_DIR/gtk3-gallery.py" "${gtk3_args[@]}" --screenshot "$OUTPUT_DIR/gtk3-$variant-$page.png"
        python3 "$SOURCE_DIR/gtk4-gallery.py" "${gtk4_args[@]}" --screenshot "$OUTPUT_DIR/gtk4-$variant-$page.png"
        "$QT_APP" --page "$page" --style QtCurve "${theme_args[@]}" --screenshot "$OUTPUT_DIR/qt6-$variant-$page.png"
    done
done

printf '\nScreenshots written to: %s\n' "$OUTPUT_DIR"
