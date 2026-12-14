#!/usr/bin/env python3
"""Check that the standalone Qt6 frontend covers the upstream QtCurve editor."""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path


def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)
    raise SystemExit(1)


def read(root: Path, relative: str) -> str:
    path = root / relative
    if not path.is_file():
        fail(f"required source file is missing: {relative}")
    return path.read_text(encoding="utf-8")


def function_body(source: str, signature: str) -> str:
    start = source.find(signature)
    if start < 0:
        fail(f"cannot find C++ function: {signature}")
    opening = source.find("{", start + len(signature))
    if opening < 0:
        fail(f"cannot find function body: {signature}")

    depth = 0
    state = "code"
    index = opening
    while index < len(source):
        char = source[index]
        next_char = source[index + 1] if index + 1 < len(source) else ""

        if state == "code":
            if char == "/" and next_char == "/":
                state = "line-comment"
                index += 2
                continue
            if char == "/" and next_char == "*":
                state = "block-comment"
                index += 2
                continue
            if char == '"':
                state = "string"
            elif char == "'":
                state = "character"
            elif char == "{":
                depth += 1
            elif char == "}":
                depth -= 1
                if depth == 0:
                    return source[opening + 1:index]
        elif state == "line-comment":
            if char == "\n":
                state = "code"
        elif state == "block-comment":
            if char == "*" and next_char == "/":
                state = "code"
                index += 2
                continue
        elif state in ("string", "character"):
            if char == "\\":
                index += 2
                continue
            if (state == "string" and char == '"') or (state == "character" and char == "'"):
                state = "code"
        index += 1

    fail(f"unterminated function body: {signature}")
    return ""


def option_references(source: str) -> set[str]:
    return set(re.findall(r"\bopts\s*\.\s*([A-Za-z_]\w*)", source))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-root", required=True, type=Path)
    root = parser.parse_args().source_root.resolve()

    config_file = read(root, "qt6/common/config_file.cpp")
    editor_file = read(root, "qt6/config/qtcurveconfig.cpp")
    ui_file = read(root, "qt6/config/qtcurveconfigbase.ui")
    standalone_file = read(root, "qt6/config/standalone.cpp")
    cmake_file = read(root, "qt6/configurator/CMakeLists.txt")

    writer = function_body(
        config_file,
        "bool qtcWriteConfig(KConfig *cfg, const Options &opts, const Options &def, bool exportingStyle)",
    )
    persisted = option_references(writer)
    persisted.update(
        re.findall(r"\bCFG_WRITE_[A-Z0-9_]+\s*\(\s*([A-Za-z_]\w*)", writer)
    )
    if not persisted:
        fail("could not discover persisted QtCurve Options fields")

    getter = function_body(editor_file, "void QtCurveConfig::setOptions(Options &opts)")
    setter = function_body(editor_file, "void QtCurveConfig::setWidgetOptions(const Options &opts)")
    shades = function_body(editor_file, "void QtCurveConfig::populateShades(const Options &opts)")

    getter_fields = option_references(getter)
    setter_fields = option_references(setter) | option_references(shades)
    missing_getter = sorted(persisted - getter_fields)
    missing_setter = sorted(persisted - setter_fields)
    if missing_getter:
        fail("persisted options not collected from the UI: " + ", ".join(missing_getter))
    if missing_setter:
        fail("persisted options not restored into the UI: " + ", ".join(missing_setter))

    stack = function_body(editor_file, "void QtCurveConfig::setupStack()")
    pages = set(re.findall(
        r'new\s+CStackItem\s*\(\s*stackList\s*,\s*i18n\s*\(\s*"([^"]+)"',
        stack,
    ))
    required_pages = {
        "Presets and Preview", "General", "Rounding", "Opacity", "Group Boxes",
        "Combos", "Spin Buttons", "Splitters", "Sliders and Scrollbars",
        "Progressbars", "Default Button", "Mouse-over", "Item Views", "Scrollviews",
        "Tabs", "Checks and Radios", "Windows", "Window Manager", "Window buttons",
        "Window button colors", "Menubars", "Popup menus", "Toolbars", "Statusbars",
        "Dock windows", "Advanced Settings", "Applications", "Legacy", "Custom Gradients",
        "Custom Shades", "GTK", "TDE",
    }
    missing_pages = sorted(required_pages - pages)
    if missing_pages:
        fail("full editor pages are missing: " + ", ".join(missing_pages))

    widget_count = len(re.findall(r"<widget\b", ui_file))
    if widget_count < 450:
        fail(f"Designer UI is unexpectedly incomplete ({widget_count} widgets; expected at least 450)")

    if "QTC_QT6_FULL_STANDALONE" not in cmake_file:
        fail("Qt6 target is not compiled with the full upstream editor")
    if "../config/qtcurveconfig.cpp" not in cmake_file or "../config/qtcurveconfigbase.ui" not in cmake_file:
        fail("Qt6 target does not compile the upstream editor and Designer UI")
    if "--self-test" not in standalone_file:
        fail("headless editor self-test entry point is missing")
    if "qtcurve-configurator-check" not in cmake_file:
        fail("automated configurator check target is missing")

    print(f"Persisted Options fields: {len(persisted)}")
    print(f"UI getter coverage: {len(persisted)}/{len(persisted)}")
    print(f"UI setter coverage: {len(persisted)}/{len(persisted)}")
    print(f"Upstream and integration pages: {len(required_pages)}/{len(required_pages)}")
    print(f"Designer widgets: {widget_count}")
    print("FULL QT6 EDITOR SOURCE PARITY: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
