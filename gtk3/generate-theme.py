#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Generate a GTK 3.24 or GTK 4 theme from a desktop palette and QtCurve style settings.

The default mode only writes explicitly requested CSS files. The gtk-settings
subcommand edits native GTK settings; neither mode changes desktop settings. Rendering is a CSS approximation, not the Qt engine.
"""
import argparse
import colorsys
import json
import math
import os
from pathlib import Path
import re
import sys
import tempfile

# Gradient stops from qt6/common/common.cpp (qtcGetGradient).
GRADIENTS = {
    "flat": [(0, 1), (1, 1)], "raised": [(0, 1), (1, 1)],
    "soft": [(0, 1.04), (1, .98)], "gradient": [(0, 1.1), (1, .94)],
    "harsh": [(0, 1.3), (1, .925)], "inverted": [(0, .93), (1, 1.04)],
    "darkinverted": [(0, .8), (.7, .95), (1, 1)],
    "dullglass": [(0, 1.05), (.499, .984), (.5, .928), (1, 1)],
    "shinyglass": [(0, 1.2), (.499, .984), (.5, .9), (1, 1.06)],
    "agua": [(0, .6), (1, 1.1)],
    "splitgradient": [(0, 1.06), (.499, 1.004), (.5, .986), (1, .92)],
    "bevelled": [(0, 1.05), (.1, 1.02), (.9, .985), (1, .94)],
    "customgradient1": [(0, 1.2), (.5, 1), (1, 1)],
    "customgradient2": [(0, .9), (.5, 1), (1, 1)],
}
ROLES = {
    "window": "background", "text": "foreground", "base": "windowBackground",
    "base_text": "windowForeground", "alternate": "alternateBackground",
    "button": "buttonBackground", "button_text": "buttonForeground",
    "selected": "selectBackground", "selected_text": "selectForeground",
}
# A desktop palette is optional. These Breeze-like defaults keep GTK export
# usable on systems without TDE or KDE, while an available desktop palette
# always takes precedence.
DEFAULT_PALETTE = {
    "background": "#eff0f1", "foreground": "#232629",
    "windowBackground": "#fcfcfc", "windowForeground": "#232629",
    "alternateBackground": "#f7f7f7", "buttonBackground": "#eff0f1",
    "buttonForeground": "#232629", "selectBackground": "#3daee9",
    "selectForeground": "#ffffff", "linkColor": "#2980b9",
    "visitedLinkColor": "#7f4e9a",
}
APPEARANCES = {
    "appearance": "soft", "bgndAppearance": "flat", "menuBgndAppearance": "flat",
    "menubarAppearance": "flat", "menuitemAppearance": "fade", "toolbarAppearance": "flat",
    "selectionAppearance": "harsh", "lvAppearance": "bevelled", "tabAppearance": "soft",
    "activeTabAppearance": "soft", "sliderAppearance": "soft", "progressAppearance": "dullglass",
    "progressGrooveAppearance": "inverted", "grooveAppearance": "inverted",
    "sunkenAppearance": "soft", "sbarBgndAppearance": "flat", "tooltipAppearance": "gradient",
    "sliderFill": "gradient",
}


def read_entries(path, group=None):
    result = {}
    section = None
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if line.startswith(("#", ";")):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1]
        elif "=" in line and (group is None or group == section):
            key, value = line.split("=", 1)
            result[key.strip()] = value.strip()
    return result


def read_palette(path):
    """Read a legacy TDE palette or translate KDE Plasma color sections."""
    if path is None:
        return {}

    # QtCurve's original TDE exporter stores these keys in [General].
    general = read_entries(path, "General")
    if all(key in general for key in ROLES.values()):
        return general

    # KDE Plasma stores the same roles in separate color groups.
    window = read_entries(path, "Colors:Window")
    view = read_entries(path, "Colors:View")
    button = read_entries(path, "Colors:Button")
    selection = read_entries(path, "Colors:Selection")

    def first(*values):
        return next((value for value in values if value), None)

    translated = {
        "background": first(window.get("BackgroundNormal")),
        "foreground": first(window.get("ForegroundNormal")),
        "windowBackground": first(view.get("BackgroundNormal"), window.get("BackgroundNormal")),
        "windowForeground": first(view.get("ForegroundNormal"), window.get("ForegroundNormal")),
        "alternateBackground": first(view.get("BackgroundAlternate"), window.get("BackgroundAlternate")),
        "buttonBackground": first(button.get("BackgroundNormal"), window.get("BackgroundNormal")),
        "buttonForeground": first(button.get("ForegroundNormal"), window.get("ForegroundNormal")),
        "selectBackground": first(selection.get("BackgroundNormal")),
        "selectForeground": first(selection.get("ForegroundNormal")),
        "linkColor": first(view.get("ForegroundLink"), window.get("ForegroundLink")),
        "visitedLinkColor": first(view.get("ForegroundVisited"), window.get("ForegroundVisited")),
    }
    # Preserve any TDE-compatible values present in [General], then fill the
    # remaining roles from the KDE color groups.
    for key, value in translated.items():
        if value and key not in general:
            general[key] = value
    return general


def rgb(value):
    if re.fullmatch(r"#[0-9a-fA-F]{6}", value):
        return tuple(int(value[i:i + 2], 16) for i in (1, 3, 5))
    fields = value.split(",")
    if len(fields) != 3 or any(not re.fullmatch(r"\s*\d{1,3}\s*", x) for x in fields):
        raise ValueError(f"Invalid RGB value: {value!r}")
    result = tuple(int(x) for x in fields)
    if any(x > 255 for x in result):
        raise ValueError(f"RGB outside 0..255: {value!r}")
    return result


def hexcolor(c):
    return "#%02x%02x%02x" % tuple(c)


def mix(a, b, weight):
    return tuple(round(x * (1 - weight) + y * weight) for x, y in zip(a, b))


def shade(c, factor, mode="hsl"):
    def clamp(x):
        return min(1., max(0., x))
    r, g, b = (x / 255 for x in c)
    if mode == "simple":
        result = (r + factor - 1, g + factor - 1, b + factor - 1)
    elif mode == "hsv":
        h, s, v = colorsys.rgb_to_hsv(r, g, b)
        v *= factor
        result = colorsys.hsv_to_rgb(h, clamp(s - max(0, v - 1)), clamp(v))
    else:
        h, l, s = colorsys.rgb_to_hls(r, g, b)
        result = colorsys.hls_to_rgb(h, clamp(l * factor), clamp(s * factor))
    return tuple(round(clamp(x) * 255) for x in result)


class Theme:
    def __init__(self, general, style):
        self.style = style
        self.warnings = set()
        missing = [key for key in ROLES.values() if key not in general]
        if missing:
            self.warnings.add(
                "No complete desktop palette was found; using built-in defaults for: "
                + ", ".join(missing))
        palette = dict(DEFAULT_PALETTE)
        palette.update(general)
        self.p = {role: rgb(palette[key]) for role, key in ROLES.items()}
        p = self.p
        p["link"] = rgb(palette.get("linkColor", hexcolor(p["selected"])))
        p["visited"] = rgb(palette.get("visitedLinkColor", hexcolor(p["link"])))
        self.mode = style.get("shading", "hsl").lower()
        if self.mode not in ("hsl", "hsv", "simple"):
            self.warnings.add(f"Shading {self.mode!r} approximated using HSL")
            self.mode = "hsl"
        round_value = style.get("round", "extra").lower()
        radii = {"none": 0, "false": 0, "slight": 2, "full": 4, "extra": 6, "max": 10}
        self.radius = radii.get(round_value, 6)
        if round_value not in radii:
            self.warnings.add(f"Unsupported round={round_value!r}; using extra")
        self.square = self.number("square", 0x600, 0, 0xffff)
        self.thin = self.number("thin", 1, 0, 7)
        if "thin" not in style:
            if "thinnerBtns" in style:
                self.thin = (self.thin & ~1) | int(self.boolean("thinnerBtns", True))
            if "thinnerMenuItems" in style:
                self.thin = (self.thin & ~2) | (2 * int(self.boolean("thinnerMenuItems", False)))
        self.slider = self.number("sliderWidth", 15, 5, 31)
        if self.slider % 2 == 0:
            self.slider += 1
        self.hover = 1 + self.number("highlightFactor", 3, -50, 50) / 100
        self.menu = self.shade(p["window"], 1 + self.number("lighterPopupMenuBgnd", 2, -100, 100) / 100)
        p["menu"] = self.menu
        p["border"] = self.shade(p["button"], .65 if self.boolean("darkerBorders", False) else .78)
        p["disabled_text"] = mix(p["text"], p["window"], .48)
        p["disabled_button_text"] = mix(p["button_text"], p["button"], .48)
        p["disabled_base_text"] = mix(p["base_text"], p["base"], .48)
        self.gradients = dict(GRADIENTS)
        for key in style:
            if re.fullmatch(r"customgradient\d+", key):
                self.parse_gradient(key, style[key])

    def number(self, key, default, lo, hi):
        if key not in self.style:
            return default
        try:
            value = int(self.style[key], 10)
            if lo <= value <= hi:
                return value
        except ValueError:
            pass
        self.warnings.add(f"Invalid {key}={self.style[key]!r}; using {default}")
        return default

    def boolean(self, key, default):
        if key not in self.style:
            return default
        value = self.style[key].lower()
        if value in ("true", "1"):
            return True
        if value in ("false", "0"):
            return False
        self.warnings.add(f"Invalid {key}={value!r}; using {default}")
        return default

    def shade(self, color, factor):
        return shade(color, factor, self.mode)

    def parse_gradient(self, key, value):
        fields = value.split(",")
        alpha = "-alpha" in fields[0]
        stride = 3 if alpha else 2
        try:
            if len(fields) < 1 + 2 * stride or (len(fields) - 1) % stride:
                raise ValueError
            stops = [tuple(float(x) for x in fields[i:i + stride]) for i in range(1, len(fields), stride)]
            if any(not (0 <= s[0] <= 1 and 0 <= s[1] <= 2 and (not alpha or 0 <= s[2] <= 1)) for s in stops):
                raise ValueError
            stops.sort(key=lambda s: s[0])
            if stops[0][0] > 0:
                stops.insert(0, (0., *stops[0][1:]))
            if stops[-1][0] < 1:
                stops.append((1., *stops[-1][1:]))
            self.gradients[key] = stops
        except ValueError:
            self.warnings.add(f"Invalid {key}; using fallback gradient if available")
            self.gradients.pop(key, None)

    def radius_for(self, bit=0):
        return f"{0 if self.square & bit else self.radius}px"

    def surface(self, key, color, direction="to bottom", factor=1.):
        appearance = self.style.get(key, APPEARANCES[key]).lower()
        appearance = {"glass": "shinyglass", "lightgradient": "gradient"}.get(appearance, appearance)
        base = self.shade(self.p[color], factor)
        if appearance == "fade":
            # Menu fade approximated as a gradient across the item.
            stops = [(0., 1.), (1., 1., 0.)]
            direction = "to right"
        elif appearance in ("flat", "raised", "none"):
            stops = None
        else:
            stops = self.gradients.get(appearance)
            if stops is None:
                self.warnings.add(f"Unsupported {key}={appearance!r}; using {APPEARANCES[key]}")
                stops = self.gradients.get(APPEARANCES[key])
        image = "none"
        if stops:
            colors = []
            for stop in stops:
                c = self.shade(base, stop[1])
                css = hexcolor(c) if len(stop) == 2 or stop[2] == 1 else f"rgba({c[0]}, {c[1]}, {c[2]}, {stop[2]:g})"
                colors.append(f"{css} {stop[0] * 100:g}%")
            image = f"linear-gradient({direction}, {', '.join(colors)})"
        # A solid base prevents unpainted or white areas under transparent stops.
        background = hexcolor(self.p["menu"] if appearance == "fade" and key == "menuitemAppearance" else base)
        return f"background-color: {background}; background-image: {image};"

    def render(self, gtk_version=3):
        if gtk_version not in (3, 4):
            raise ValueError(f"Unsupported GTK version: {gtk_version}")
        p = self.p
        if gtk_version == 4:
            # Keep GTK3's palette and output unchanged, including when both
            # themes are generated from the same Theme instance.
            p = self.p.copy()
            p["sidebar_border"] = mix(p["window"], p["text"], .22)
            p["disabled_button"] = mix(p["button"], p["window"], .35)
            p["disabled_base"] = mix(p["base"], p["window"], .35)
            p["disabled_selected"] = mix(p["selected"], p["window"], .35)
            p["disabled_border"] = mix(p["border"], p["text"], .18)
            for fg, bg in (("text", "window"), ("button_text", "disabled_button"),
                           ("base_text", "disabled_base"), ("selected_text", "disabled_selected")):
                p["disabled_" + fg] = mix(p[fg], p[bg], .28)
            # Numeric fields should remain legible on dark palettes, without
            # making a disabled field indistinguishable from an enabled one.
            p["disabled_spin"] = mix(p["window"], p["text"], .10)
            p["disabled_spin_text"] = mix(p["base_text"], p["disabled_spin"], .28)
            p["disabled_spin_button_text"] = mix(p["button_text"], p["disabled_spin"], .28)
        else:
            # GTK3's Adwaita has its own dark disabled surfaces. Derive a
            # readable, muted palette from the actual application colors.
            # Keep GTK4 output and the shared Theme instance untouched.
            p = self.p.copy()
            p["gtk3_disabled_button"] = mix(p["button"], p["button_text"], .10)
            p["gtk3_disabled_field"] = mix(p["window"], p["text"], .10)
            p["gtk3_disabled_button_text"] = mix(p["button_text"], p["gtk3_disabled_button"], .28)
            p["gtk3_disabled_field_text"] = mix(p["text"], p["gtk3_disabled_field"], .28)
            p["gtk3_disabled_text"] = mix(p["text"], p["window"], .28)
            p["gtk3_disabled_border"] = mix(p["border"], p["text"], .18)
            p["gtk3_disabled_switch_on"] = mix(p["selected"], p["window"], .35)
            p["gtk3_disabled_switch_on_text"] = mix(p["selected_text"], p["gtk3_disabled_switch_on"], .28)
            p["gtk3_disabled_switch_thumb"] = mix(p["button"], p["button_text"], .40)
        dark = sum(x*y for x,y in zip(p["window"], (.2126, .7152, .0722))) < 128
        suffix = "-dark" if dark else ""
        resource = (f"Adwaita/gtk-contained{suffix}.css" if gtk_version == 3
                    else f"Default/gtk{suffix}.css")
        lines = ["/* Generated by QtCurve Unified; native GTK font settings; edit source settings, not this file. */",
                 f'@import url("resource:///org/gtk/libgtk/theme/{resource}");', ""]
        for role, color in p.items():
            lines.append(f"@define-color qtc_{role} {hexcolor(color)};")
        for name, role in {"theme_bg_color": "window", "theme_fg_color": "text", "theme_base_color": "base",
                           "theme_text_color": "base_text", "theme_selected_bg_color": "selected",
                           "theme_selected_fg_color": "selected_text", "theme_unfocused_bg_color": "window",
                           "theme_unfocused_fg_color": "text", "theme_unfocused_base_color": "base",
                           "theme_unfocused_text_color": "base_text", "theme_unfocused_selected_bg_color": "selected",
                           "theme_unfocused_selected_fg_color": "selected_text", "borders": "border",
                           "link_color": "link", "visited_link_color": "visited"}.items():
            lines.append(f"@define-color {name} @qtc_{role};")
        def rule(selector, *declarations):
            lines.append(f"{selector} {{\n  " + "\n  ".join(declarations) + "\n}")
        def solid(role, foreground):
            return f"background-color: @qtc_{role}; background-image: none; color: @qtc_{foreground};"
        def border(radius=None, enabled=True):
            radius = radius or self.radius_for()
            return f"border: {1 if enabled else 0}px solid @qtc_border; border-radius: {radius}; box-shadow: none; text-shadow: none;"
        def surf(key, role, direction="to bottom", factor=1.):
            return self.surface(key, role, direction, factor)
        def grad_dir(key):
            # QtCurve GT_HORIZ runs across horizontal lines (top to bottom).
            return "to right" if self.style.get(key) == "vert" else "to bottom"
        button_pad = "3px 8px" if self.thin & 1 else "5px 10px"
        rule("*", "text-shadow: none;")
        rule("window, .background, dialog", surf("bgndAppearance", "window", grad_dir("bgndGrad")), "color: @qtc_text;")
        rule("headerbar, titlebar, actionbar, statusbar, toolbar", surf("toolbarAppearance", "window"), "color: @qtc_text;", "box-shadow: none; text-shadow: none;")
        rule("label:disabled", "color: @qtc_disabled_text;")
        rule("link, label link, button.link", "color: @qtc_link;")
        rule("link:visited, label link:visited", "color: @qtc_visited;")
        rule("button, button:backdrop, combobox button, spinbutton button", surf("appearance", "button"), "color: @qtc_button_text;", border(), f"padding: {button_pad}; min-height: 16px; min-width: 16px;")
        rule("button:hover, button:backdrop:hover", surf("appearance", "button", factor=self.hover), "border-color: @qtc_selected;")
        rule("button:active, button:checked, button:backdrop:checked", surf("sunkenAppearance", "button", factor=.92), "color: @qtc_button_text; border-color: @qtc_selected;")
        rule("button:disabled, button:backdrop:disabled", surf("appearance", "button"), "color: @qtc_disabled_button_text; border-color: @qtc_border;")
        rule("button label, button:checked label", "color: inherit;")
        rule("button.flat:not(:hover):not(:checked):not(:active)", "background-color: transparent; background-image: none; border-color: transparent;")
        rule("button:focus, entry:focus, spinbutton:focus", "outline: none; border-color: @qtc_selected; box-shadow: inset 0 0 0 1px @qtc_selected;")
        rule("entry, entry:backdrop, spinbutton, spinbutton entry", solid("base", "base_text"), border(self.radius_for(1)), "padding: 3px 5px; min-height: 16px;")
        rule("entry:disabled, spinbutton:disabled", "color: @qtc_disabled_base_text;")
        rule("entry selection, textview text selection", solid("selected", "selected_text"))
        rule("textview, textview text, treeview.view, treeview.view:backdrop, iconview.view, list, listbox, .view", solid("base", "base_text"))
        rule("treeview.view row:nth-child(even), list row:nth-child(even), listbox row:nth-child(even)", solid("base", "base_text"))
        rule("treeview.view row:nth-child(odd), list row:nth-child(odd), listbox row:nth-child(odd)", solid("alternate", "base_text"))
        rule("treeview.view:selected, treeview.view row:selected, treeview.view row:selected:nth-child(odd), treeview.view row:selected:nth-child(even), iconview.view:selected, list row:selected, listbox row:selected, list row:selected:nth-child(odd), list row:selected:nth-child(even), listbox row:selected:nth-child(odd), listbox row:selected:nth-child(even), row:selected, row:selected:backdrop, .view:selected, .view:selected:backdrop", surf("selectionAppearance", "selected"), "color: @qtc_selected_text;")
        rule("row:selected label, .view:selected label", "color: @qtc_selected_text;")
        rule("treeview header button", surf("lvAppearance", "button"), "color: @qtc_button_text;", border("0px"))
        rule("menubar", surf("menubarAppearance", "window"), "color: @qtc_text;")
        rule("menu, .menu, context-menu, popover", surf("menuBgndAppearance", "menu", grad_dir("menuBgndGrad")), "color: @qtc_text;", border(self.radius_for(0x400), self.boolean("popupBorder", True)))
        rule("menuitem", "color: @qtc_text; background-color: transparent; background-image: none;", f"padding: {'2px' if self.thin & 2 else '4px'} 8px;")
        rule("menuitem:hover, menuitem:selected", surf("menuitemAppearance", "selected"), "color: @qtc_selected_text;")
        rule("menuitem:hover label, menuitem:selected label", "color: @qtc_selected_text;")
        rule("menuitem:disabled, menuitem:disabled label", "color: @qtc_disabled_text;")
        rule("separator", "background-color: @qtc_border; min-height: 1px; min-width: 1px;")
        rule("check, radio", surf("appearance", "button"), "color: @qtc_button_text;", border(self.radius_for()), "min-width: 13px; min-height: 13px;")
        rule("radio", "border-radius: 50%;")
        rule("check:checked, radio:checked, check:indeterminate", "background-color: @qtc_selected; background-image: none; color: @qtc_selected_text; border-color: @qtc_border;")
        rule("check:disabled, radio:disabled", "color: @qtc_disabled_button_text;")
        # Keep Adwaita's symbolic check/radio glyphs and switch layout.
        rule("switch", surf("grooveAppearance", "base"), border(), "color: @qtc_base_text;")
        rule("switch:checked", surf("selectionAppearance", "selected"), "color: @qtc_selected_text;")
        rule("switch slider", surf("appearance", "button"), border())
        rule("notebook, notebook > stack, notebook > stack:not(:only-child)", solid("window", "text"), border(self.radius_for(0x20), self.boolean("borderTab", True)))
        rule("notebook > header", solid("window", "text"), "box-shadow: none;")
        rule("notebook > header tab", surf("tabAppearance", "button"), "color: @qtc_button_text;", border(self.radius_for(), self.boolean("borderInactiveTab", False)), "padding: 4px 9px;")
        rule("notebook > header tab:checked, notebook > header.top > tabs > tab:checked, notebook > header.bottom > tabs > tab:checked, notebook > header.left > tabs > tab:checked, notebook > header.right > tabs > tab:checked", surf("activeTabAppearance", "window"), "color: @qtc_text;", border(), "border-bottom-color: @qtc_selected;")
        rule("notebook > header tab:hover", "border-color: @qtc_selected;")
        rule("scrollbar", surf("sbarBgndAppearance", "window"), "border: none; box-shadow: none;")
        rule("scrollbar trough", surf("grooveAppearance", "base"), border(self.radius_for(0x80), self.boolean("borderSbarGroove", True)))
        # Width refers to the total CSS slider size, including its 1px border.
        size = max(3, self.slider - 2)
        rule("scrollbar slider", surf("sliderAppearance", "button"), border(self.radius_for(0x80)), "margin: 0; padding: 0;")
        rule("scrollbar.vertical slider", f"min-width: {size}px; min-height: 20px;")
        rule("scrollbar.horizontal slider", f"min-height: {size}px; min-width: 20px;")
        rule("scrollbar slider:hover", surf("sliderAppearance", "button", factor=self.hover), "border-color: @qtc_selected;")
        rule("scrollbar slider:active", surf("sunkenAppearance", "button"))
        rule("scale trough, scale.horizontal trough, scale.vertical trough", surf("grooveAppearance", "base"), border(self.radius_for(0x40)), "min-width: 5px; min-height: 5px;")
        rule("scale highlight, scale.horizontal highlight, scale.vertical highlight", surf("sliderFill", "selected") if self.boolean("fillSlider", True) else "background-color: transparent; background-image: none;", "border: none;")
        rule("scale slider, scale.horizontal slider, scale.vertical slider", surf("sliderAppearance", "button"), border(self.radius_for(0x40)), f"min-width: {size}px; min-height: {size}px;")
        rule("scale slider:hover", "border-color: @qtc_selected;")
        rule("scale value", "color: @qtc_text;")
        rule("progressbar trough, progressbar.horizontal trough, progressbar.vertical trough", surf("progressGrooveAppearance", "base"), border(self.radius_for(2), self.boolean("borderProgress", True)), "min-height: 8px; min-width: 8px;")
        rule("progressbar progress, progressbar.horizontal progress, progressbar.vertical progress", surf("progressAppearance", "selected"), border(self.radius_for(2), self.boolean("borderProgress", True)), "min-height: 8px; min-width: 8px;")
        rule("progressbar text", "color: @qtc_text;", f"font-weight: {'bold' if self.boolean('boldProgress', True) else 'normal'};")
        rule("frame > border, scrolledwindow.frame", border(self.radius_for(0x10)))
        rule("tooltip, tooltip.background", surf("tooltipAppearance", "menu"), "color: @qtc_text;", border(self.radius_for(0x200)))
        rule("tooltip label", "color: @qtc_text;")
        if gtk_version == 3:
            # Override the actual GTK 3.24 Adwaita nodes, including its
            # backdrop state. Do not recolor table/list data cells here.
            entry_nodes = ("entry:not(.flat)", "spinbutton:not(.vertical)",
                           "spinbutton.vertical > entry")
            rule(", ".join(node + state for node in entry_nodes
                           for state in (":not(:disabled)", ":backdrop:not(:disabled)")),
                 solid("window", "text"), "caret-color: @qtc_text;")
            text_nodes = ("textview", "textview.view", "textview text", "textview.view text")
            rule(", ".join(node + state for node in text_nodes
                           for state in (":not(:selected):not(:disabled)",
                                         ":backdrop:not(:selected):not(:disabled)")),
                 solid("window", "text"), "caret-color: @qtc_text;")
            rule("textview border, textview.view border", solid("window", "text"))
            rule("textview text selection, textview text selection:focus, "
                 "textview text selection:backdrop, textview text selection:backdrop:focus, "
                 "textview.view text selection, textview.view text selection:backdrop, "
                 "entry selection, entry selection:backdrop", solid("selected", "selected_text"))

            disabled_states = (":disabled", ":backdrop:disabled", ":checked:disabled",
                               ":backdrop:checked:disabled", ":active:disabled",
                               ":backdrop:active:disabled")
            buttons = ("button:not(.flat)",
                       "combobox > box > button.combo", "combobox button.combo")
            disabled_buttons = tuple(node + state for node in buttons for state in disabled_states)
            rule(", ".join(disabled_buttons),
                 solid("gtk3_disabled_button", "gtk3_disabled_button_text"),
                 "border-color: @qtc_gtk3_disabled_border; box-shadow: none; text-shadow: none; "
                 "-gtk-icon-shadow: none; -gtk-icon-effect: none; opacity: 1;")
            # CellView renders the selected label of a GTK3 combobox. Arrow
            # and image nodes have independent insensitive colors in Adwaita.
            rule(", ".join(node + " " + child for node in disabled_buttons
                           for child in ("label", "cellview", "arrow", "image")),
                 "color: @qtc_gtk3_disabled_button_text; opacity: 1; -gtk-icon-effect: none;")
            rule("label:disabled, label:backdrop:disabled", "color: @qtc_gtk3_disabled_text;")

            disabled_fields = tuple(node + state for node in entry_nodes + text_nodes
                                    for state in (":disabled", ":backdrop:disabled"))
            rule(", ".join(disabled_fields),
                 solid("gtk3_disabled_field", "gtk3_disabled_field_text"),
                 "border-color: @qtc_gtk3_disabled_border; box-shadow: none; opacity: 1;")
            # A horizontal spinbutton owns the background; the entry must
            # remain transparent rather than introducing a separate dark box.
            rule("spinbutton:not(.vertical) > entry:disabled, "
                 "spinbutton:not(.vertical) > entry:backdrop:disabled, "
                 "spinbutton:not(.vertical):disabled > entry, "
                 "spinbutton:not(.vertical):backdrop:disabled > entry",
                 "background-color: transparent; background-image: none; "
                 "color: @qtc_gtk3_disabled_field_text; box-shadow: none; opacity: 1;")
            # Adwaita applies alpha(.3) to horizontal insensitive arrows,
            # including an individual arrow disabled by reaching a limit.
            spin_arrows = ("spinbutton:not(.vertical) > button", "spinbutton.vertical > button",
                           "spinbutton.vertical > button:first-child", "spinbutton.vertical > button:last-child")
            disabled_arrows = tuple(node + state for node in spin_arrows
                                   for state in (":disabled", ":backdrop:disabled"))
            rule(", ".join(disabled_arrows), solid("gtk3_disabled_field", "gtk3_disabled_field_text"),
                 "border-color: @qtc_gtk3_disabled_border; box-shadow: none; text-shadow: none; "
                 "-gtk-icon-shadow: none; -gtk-icon-effect: none; opacity: 1;")
            rule(", ".join(node + " image" for node in disabled_arrows),
                 "color: @qtc_gtk3_disabled_field_text; opacity: 1; -gtk-icon-effect: none;")

            # GTK3 Adwaita assigns separate insensitive surfaces to both the
            # switch track and thumb, including the unfocused-window state.
            switch_off = ("switch:disabled", "switch:backdrop:disabled")
            switch_on = ("switch:checked:disabled", "switch:backdrop:checked:disabled")
            switch_finish = ("border-color: @qtc_gtk3_disabled_border; box-shadow: none; "
                             "text-shadow: none; -gtk-icon-shadow: none; opacity: 1;")
            rule(", ".join(switch_off), solid("gtk3_disabled_field", "gtk3_disabled_field_text"),
                 switch_finish)
            rule(", ".join(switch_on), solid("gtk3_disabled_switch_on", "gtk3_disabled_switch_on_text"),
                 switch_finish)
            rule(", ".join(node + " > slider" for node in switch_off + switch_on),
                 solid("gtk3_disabled_switch_thumb", "gtk3_disabled_button_text"), switch_finish)

            # Widget Factory's expanded icon view ends with an inline toolbar.
            # Adwaita gives this class a separate dark surface and gradients
            # on its toolbuttons. Preserve their linked geometry and states.
            inline = "expander toolbar.inline-toolbar"
            rule(inline + ", " + inline + ":backdrop", solid("window", "text"),
                 "border-color: @qtc_border; box-shadow: none;")
            tool = inline + " toolbutton > button"
            # The shared flat-button rule has more pseudo-classes than the
            # generic toolbutton rule. Explicitly match its idle state too.
            idle_flat = tool + ".flat:not(:hover):not(:checked):not(:active)"
            rule(", ".join((tool, tool + ":backdrop", idle_flat + ":not(:disabled)",
                            idle_flat + ":backdrop:not(:disabled)")), surf("appearance", "button"),
                 "color: @qtc_button_text; border-color: @qtc_border; box-shadow: none; "
                 "text-shadow: none; -gtk-icon-shadow: none;")
            rule(tool + ":hover:not(:disabled), " + tool + ":backdrop:hover:not(:disabled)",
                 surf("appearance", "button", factor=self.hover), "border-color: @qtc_selected;")
            rule(", ".join(tool + state for state in (":active", ":checked", ":backdrop:active", ":backdrop:checked")),
                 surf("sunkenAppearance", "button", factor=.92), "border-color: @qtc_selected;")
            disabled_tools = (tuple(tool + state for state in disabled_states) +
                              (idle_flat + ":disabled", idle_flat + ":backdrop:disabled"))
            rule(", ".join(disabled_tools), solid("gtk3_disabled_button", "gtk3_disabled_button_text"),
                 switch_finish + " -gtk-icon-effect: none;")
            rule(", ".join(node + " image" for node in disabled_tools),
                 "color: @qtc_gtk3_disabled_button_text; opacity: 1; -gtk-icon-effect: none;")

            # Match treeview.view header button, not the lower-specificity
            # treeview header button used by the shared stylesheet.
            rule("treeview header, treeview.view header", solid("window", "text"), "box-shadow: none;")
            headers = ("treeview header button", "treeview.view header button")
            rule(", ".join(node + state for node in headers
                           for state in ("", ":hover", ":active", ":checked", ":backdrop", ":backdrop:checked")),
                 solid("window", "text"), "border-color: @qtc_border; border-radius: 0; "
                 "box-shadow: none; text-shadow: none;")
            rule(", ".join(node + state for node in headers for state in disabled_states),
                 solid("window", "gtk3_disabled_text"), "border-color: @qtc_border; box-shadow: none;")
            rule(", ".join(node + " label" for node in headers), "color: inherit;")
            rule(", ".join(node + state + " label" for node in headers for state in disabled_states),
                 "color: @qtc_gtk3_disabled_text;")
        if gtk_version == 4:
            # GTK4 uses listview/gridview/columnview instead of the legacy
            # treeview for many widgets, and popover menus use button.model.
            # Keep GTK3's output unchanged; add overrides only for GTK4.
            # GTK4's default menubar uses :selected for both pointer and
            # keyboard activation. Do not retain its accent after mouse leave.
            # Derive a softer, more readable accent from the desktop palette.
            menu_hover_text = hexcolor(mix(p["link"], p["text"], .25))
            rule("menubar > item, menubar > item:selected, menubar > item.active",
                 "color: @qtc_text; box-shadow: none;")
            rule("menubar > item > label, menubar > item:selected > label, menubar > item.active > label",
                 "color: @qtc_text;")
            rule("menubar > item:hover:not(:disabled)",
                 f"color: {menu_hover_text}; box-shadow: inset 0 -3px {menu_hover_text};")
            rule("menubar > item:hover:not(:disabled) > label", f"color: {menu_hover_text};")
            # A neutral focus outline preserves keyboard navigation without
            # coloring text when no mouse pointer is over the item.
            rule("menubar > item:focus-visible:not(:hover):not(:disabled)",
                 "outline: 1px solid @qtc_text; outline-offset: -2px;")
            rule("menubar > item:disabled, menubar > item:disabled > label, "
                 "menubar > item:selected:disabled, menubar > item:selected:disabled > label, "
                 "menubar > item.active:disabled, menubar > item.active:disabled > label",
                 "color: @qtc_disabled_text; box-shadow: none;")
            rule("listview, gridview, columnview, columnview > listview, dropdown > popover listview", solid("base", "base_text"))
            rule("listview > row, gridview > child, columnview row > cell", "color: @qtc_base_text;")
            rule("listview > row:nth-child(even), columnview listview > row:nth-child(even), gridview > child:nth-child(even)", solid("base", "base_text"))
            rule("listview > row:nth-child(odd), columnview listview > row:nth-child(odd), gridview > child:nth-child(odd)", solid("alternate", "base_text"))
            rule("listview > row:hover, columnview listview > row:hover, gridview > child:hover", "background-color: @qtc_selected; color: @qtc_selected_text;")
            rule("listview > row:selected, listview > row:selected:nth-child(even), listview > row:selected:nth-child(odd), columnview listview > row:selected, columnview listview > row:selected:nth-child(even), columnview listview > row:selected:nth-child(odd), gridview > child:selected, gridview > child:selected:nth-child(even), gridview > child:selected:nth-child(odd)", surf("selectionAppearance", "selected"), "color: @qtc_selected_text;")
            rule("columnview row > cell", "background-color: transparent; background-image: none; color: inherit;")
            rule("listview row:selected label, columnview row:selected label, gridview child:selected label, listview row:hover label, columnview row:hover label, gridview child:hover label", "color: @qtc_selected_text;")
            # GTK4 Default styles columnview.view and treeview.view with
            # more specific selectors than the generic table rules above.
            # Use the application background for the entire header, including
            # the actual header buttons and their hover/backdrop states.
            table_headers = ("columnview > header", "columnview.view > header",
                             "treeview > header", "treeview.view > header")
            header_buttons = tuple(h + " > button" for h in table_headers)
            rule(", ".join(table_headers), solid("window", "text"),
                 "border-bottom: 1px solid @qtc_border; box-shadow: none;")
            rule(", ".join(b + state for b in header_buttons
                           for state in ("", ":hover", ":active", ":checked", ":backdrop",
                                         ":backdrop:hover", ":backdrop:checked")),
                 solid("window", "text"), border("0px"), "border-right: 1px solid @qtc_border;")
            rule(", ".join(b + " > box" for b in header_buttons),
                 "background-color: transparent; background-image: none; color: inherit;")
            rule(", ".join(b + " label" for b in header_buttons), "color: inherit;")
            rule(", ".join(b + state for b in header_buttons
                           for state in (":disabled", ":backdrop:disabled", ":checked:disabled")),
                 solid("window", "disabled_text"), "border-color: @qtc_border; box-shadow: none;")

            # Navigation sidebars are not data tables. Their inner list and
            # alternating rows must not obscure the outer window background.
            sidebars = ("stacksidebar.sidebar", ".sidebar:not(separator)",
                        "list.navigation-sidebar", "listview.navigation-sidebar", "placessidebar")
            rule(", ".join(sidebars), solid("window", "text"), "box-shadow: none;")
            rule(", ".join(s + ":dir(ltr)" for s in sidebars) +
                 ", .sidebar:not(separator).left, .sidebar:not(separator).left:dir(rtl), "
                 "paned .sidebar:not(separator):dir(ltr)",
                 solid("window", "text"),
                 "border-right: 2px solid @qtc_sidebar_border; border-left: none;")
            rule(", ".join(s + ":dir(rtl)" for s in sidebars) +
                 ", .sidebar:not(separator).right, .sidebar:not(separator).right:dir(ltr), "
                 "paned .sidebar:not(separator):dir(rtl)",
                 solid("window", "text"),
                 "border-left: 2px solid @qtc_sidebar_border; border-right: none;")
            sidebar_lists = ("stacksidebar.sidebar > list", ".sidebar:not(separator) list",
                             ".sidebar:not(separator) listview", "placessidebar .navigation-sidebar")
            rule(", ".join(sidebar_lists), solid("window", "text"))
            rule("stacksidebar.sidebar > list, .sidebar:not(separator) .navigation-sidebar, "
                 "placessidebar .navigation-sidebar", "border-left: none; border-right: none;")
            sidebar_rows = tuple(s + " > row" for s in sidebar_lists +
                                 ("list.navigation-sidebar", "listview.navigation-sidebar"))
            rule(", ".join(r + ":not(:selected):not(:hover)" for r in sidebar_rows),
                 solid("window", "text"))
            rule(", ".join(r + state for r in sidebar_rows
                           for state in (":hover:not(:disabled)", ":selected", ":selected:hover")),
                 surf("selectionAppearance", "selected"), "color: @qtc_selected_text;")
            rule(", ".join(r + state + " label" for r in sidebar_rows
                           for state in (":hover:not(:disabled)", ":selected")),
                 "color: @qtc_selected_text;")
            rule(", ".join(r + ":disabled:not(:selected)" for r in sidebar_rows),
                 solid("window", "disabled_text"))
            rule(", ".join(r + ":selected:disabled" for r in sidebar_rows),
                 solid("disabled_selected", "disabled_selected_text"))
            rule(", ".join(r + state + " label" for r in sidebar_rows
                           for state in (":disabled", ":selected:disabled")), "color: inherit;")
            rule("popover > contents", surf("menuBgndAppearance", "menu", grad_dir("menuBgndGrad")), "color: @qtc_text;", border(self.radius_for(0x400), self.boolean("popupBorder", True)))
            # GTK4 menu popups use the application background, not the
            # shaded menu palette or a menu background gradient. Keep
            # the outer popover transparent and paint its contents/arrow.
            # Match both classes: GTK 4.18 Default sets $menu_color on
            # popover.menu.background > contents, which otherwise wins
            # over a selector containing only the .menu class.
            rule("popover.menu > contents, popover.menu > arrow, "
                 "popover.menu.background > contents, popover.menu.background > arrow",
                 solid("window", "text"), border(self.radius_for(0x400), self.boolean("popupBorder", True)))
            rule("popover.menu", "background-color: transparent; background-image: none; border: none; box-shadow: none;")
            rule("popover.menu button.model", "background-color: transparent; background-image: none; color: @qtc_text; border: 1px solid transparent;", f"padding: {'2px' if self.thin & 2 else '4px'} 8px;")
            rule("popover.menu button.model:hover, popover.menu button.model:focus, popover.menu button.model:checked", surf("menuitemAppearance", "selected"), "color: @qtc_selected_text; border-color: @qtc_selected;")
            rule("popover.menu button.model:hover label, popover.menu button.model:focus label, popover.menu button.model:checked label", "color: @qtc_selected_text;")
            rule("popover.menu button.model:disabled, popover.menu button.model:disabled label", "color: @qtc_disabled_text;")
            rule("dropdown > button, menubutton > button", surf("appearance", "button"), "color: @qtc_button_text;", border())
            rule("dropdown > button:hover, menubutton > button:hover", surf("appearance", "button", factor=self.hover), "border-color: @qtc_selected;")
            rule("dropdown > button:checked, menubutton > button:checked", surf("sunkenAppearance", "button", factor=.92), "border-color: @qtc_selected;")
            rule("dropdown > button:disabled, menubutton > button:disabled", "color: @qtc_disabled_button_text; border-color: @qtc_border;")
            rule("checkbutton, checkbutton label", "color: @qtc_text;")
            rule("checkbutton:disabled, checkbutton:disabled label", "color: @qtc_disabled_text;")
            rule("entry > text, spinbutton > text, searchentry > text", "color: @qtc_base_text;")
            rule("entry:disabled > text, spinbutton:disabled > text, searchentry:disabled > text", "color: @qtc_disabled_base_text;")
            rule("entry > text > selection, spinbutton > text > selection, searchentry > text > selection", solid("selected", "selected_text"))
            rule("searchentry", solid("base", "base_text"), border(self.radius_for(1)), "padding: 3px 5px; min-height: 16px;")
            rule("searchentry:focus-within", "border-color: @qtc_selected; box-shadow: inset 0 0 0 1px @qtc_selected;")
            rule("levelbar trough", surf("progressGrooveAppearance", "base"), border(self.radius_for(2)))
            rule("levelbar block.filled", surf("progressAppearance", "selected"), border(self.radius_for(2), self.boolean("borderProgress", True)))
            rule("levelbar block.empty", solid("base", "base_text"), border(self.radius_for(2)))
            # GTK4's imported Default theme has its own insensitive colors
            # and dims icons again. Use explicit palette-derived fills and
            # readable muted foregrounds without making disabled controls
            # look enabled. Do not blanket-change opacity on every CSS node.
            rule("*:disabled", "color: @qtc_disabled_text;")
            rule("label:disabled, label.dim-label:disabled", "color: @qtc_disabled_text; opacity: 1;")
            rule("button:disabled, button:backdrop:disabled, button:checked:disabled, "
                 "button:backdrop:checked:disabled, button:active:disabled, "
                 "dropdown > button:disabled, dropdown > button:backdrop:disabled, "
                 "menubutton > button:disabled, menubutton > button:backdrop:disabled, "
                 "spinbutton > button:disabled, combobox button:disabled",
                 solid("disabled_button", "disabled_button_text"),
                 "border-color: @qtc_disabled_border; box-shadow: none; opacity: 1; -gtk-icon-filter: none;")
            rule("button.flat:disabled, button.flat:backdrop:disabled, "
                 "button.flat:checked:disabled", "background-color: transparent; background-image: none; "
                 "color: @qtc_disabled_text; border-color: transparent;")
            rule("button:disabled label, button:checked:disabled label, button:disabled image",
                 "color: inherit; opacity: 1;")
            rule("image:disabled, button:disabled image:disabled", "-gtk-icon-filter: opacity(0.85);")
            rule("picture:disabled, colorswatch:disabled, spinner:checked:disabled", "opacity: 0.85;")
            rule("entry:disabled, entry:backdrop:disabled, searchentry:disabled, spinbutton:disabled, "
                 "spinbutton entry:disabled, textview:disabled, textview > text:disabled, .view:disabled",
                 solid("disabled_base", "disabled_base_text"), "border-color: @qtc_disabled_border; box-shadow: none;")
            rule("entry.flat:disabled, entry.flat:backdrop:disabled", "background-color: transparent; "
                 "background-image: none; border-color: transparent;")
            rule("entry:disabled > text, spinbutton:disabled > text, searchentry:disabled > text, "
                 "textview:disabled > text, entry:disabled > image, searchentry:disabled > image",
                 "color: @qtc_disabled_base_text; opacity: 1;")
            # GTK4 Default has more specific spinbutton rules than the
            # generic disabled-entry/button rules above. Horizontal arrows
            # in particular get an additional 70% foreground transparency.
            spin_roots = ("spinbutton:not(.vertical)", "spinbutton.vertical")
            disabled_spin = tuple(root + state for root in spin_roots
                                  for state in (":disabled", ":backdrop:disabled"))
            rule(", ".join(disabled_spin), solid("disabled_spin", "disabled_spin_text"),
                 "border-color: @qtc_disabled_border; box-shadow: none; opacity: 1;")
            rule(", ".join(root + " > text" for root in disabled_spin if ":not(.vertical)" in root),
                 "background-color: transparent; background-image: none; color: @qtc_disabled_spin_text; opacity: 1;")
            rule("spinbutton.vertical > text:disabled, spinbutton.vertical > text:backdrop:disabled, "
                 "spinbutton.vertical:disabled > text, spinbutton.vertical:backdrop:disabled > text",
                 solid("disabled_spin", "disabled_spin_text"),
                 "border-color: @qtc_disabled_border; box-shadow: none; opacity: 1;")
            # Also match an individual insensitive increment/decrement arrow
            # when the still-enabled spinbutton reaches its range limit.
            spin_arrows = tuple(root + " > " + button for root, buttons in (
                (spin_roots[0], ("button.image-button.up:not(.flat)", "button.image-button.down:not(.flat)")),
                (spin_roots[1], ("button.up", "button.down"))) for button in buttons)
            disabled_arrows = tuple(arrow + state for arrow in spin_arrows
                                    for state in (":disabled", ":backdrop:disabled"))
            rule(", ".join(disabled_arrows), solid("disabled_spin", "disabled_spin_button_text"),
                 "border-color: @qtc_disabled_border; box-shadow: none; text-shadow: none; "
                 "-gtk-icon-shadow: none; opacity: 1; -gtk-icon-filter: none;")
            rule(", ".join(arrow + " image" + state for arrow in disabled_arrows
                           for state in ("", ":disabled")),
                 "color: inherit; opacity: 1; -gtk-icon-filter: none; -gtk-icon-shadow: none;")
            rule("checkbutton:disabled, checkbutton:disabled label", "color: @qtc_disabled_text;")
            rule("check:disabled, radio:disabled, checkbutton:disabled > check, checkbutton:disabled > radio",
                 solid("disabled_button", "disabled_button_text"), "border-color: @qtc_disabled_border; opacity: 1;")
            rule("check:checked:disabled, radio:checked:disabled, check:indeterminate:disabled, "
                 "radio:indeterminate:disabled, checkbutton:disabled > check:checked, "
                 "checkbutton:disabled > radio:checked, checkbutton:disabled > check:indeterminate, "
                 "checkbutton:disabled > radio:indeterminate",
                 solid("disabled_selected", "disabled_selected_text"), "border-color: @qtc_disabled_border;")
            rule("switch:disabled, switch:backdrop:disabled, scale:disabled > trough, "
                 "scrollbar:disabled > range > trough, progressbar:disabled > trough",
                 solid("disabled_base", "disabled_base_text"), "border-color: @qtc_disabled_border; opacity: 1;")
            rule("switch:checked:disabled, switch:backdrop:checked:disabled, "
                 "scale:disabled > trough > highlight, progressbar:disabled > trough > progress, "
                 "levelbar:disabled block.filled", solid("disabled_selected", "disabled_selected_text"),
                 "border-color: @qtc_disabled_border;")
            rule("switch:disabled > slider, scale:disabled > trough > slider, "
                 "scale.horizontal:disabled > trough > slider, scale.vertical:disabled > trough > slider, "
                 "scrollbar:disabled > range > trough > slider",
                 solid("disabled_button", "disabled_button_text"), "border-color: @qtc_disabled_border; opacity: 1;")
            rule("popover.menu button.model:disabled, popover.menu button.model:disabled label",
                 "background-color: transparent; background-image: none; color: @qtc_disabled_text;")
        return "\n\n".join(lines) + "\n"


def style_path(explicit):
    if explicit is not None:
        return explicit
    if os.environ.get("QTCURVE_CONFIG_FILE"):
        return Path(os.environ["QTCURVE_CONFIG_FILE"]).expanduser()
    config = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    directory = Path(os.environ.get("QTCURVE_CONFIG_DIR") or config / "qtcurve")
    for path in (directory / "stylerc", config / "qtcurvestylerc", Path("/etc/qtcurvestylerc")):
        if path.is_file():
            return path
    return None


def tde_path():
    """Find an optional desktop palette without requiring a TDE installation.

    A stale QTCURVE_TDE_GLOBALS override must not make GTK theme generation
    depend on a TDE installation. Use it when it names a real file; otherwise
    continue with TDE/KDE auto-detection and finally the built-in palette.
    """
    override = os.environ.get("QTCURVE_TDE_GLOBALS")
    if override:
        override_path = Path(override).expanduser()
        if override_path.is_file():
            return override_path

    candidates = []
    tde_home = os.environ.get("TDEHOME")
    if tde_home:
        candidates.append(Path(tde_home).expanduser() / "share/config/kdeglobals")
    candidates.append(Path.home() / ".trinity/share/config/kdeglobals")
    xdg_config = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config").expanduser()
    candidates.append(xdg_config / "kdeglobals")
    return next((path for path in candidates if path.is_file()), None)


def atomic_write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, prefix=".qtcurve-", delete=False) as out:
        temp = Path(out.name)
        try:
            out.write(text)
            out.flush()
            os.fchmod(out.fileno(), 0o644)
            out.close()
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)


# GTK settings are toolkit settings, not desktop settings. This subcommand is
# used by the standalone Qt6 configurator; keep it in the installed generator
# so no additional Python modules or desktop services are required.
GTK_KEYS = {"theme": "gtk-theme-name", "font": "gtk-font-name"}


def gtk_config_files(config_root, gtk2_file):
    return {2: gtk2_file, 3: config_root / "gtk-3.0/settings.ini",
            4: config_root / "gtk-4.0/settings.ini"}


def gtk_string_decode(value, version):
    if version == 2:
        match = re.fullmatch(r'"((?:[^"\\]|\\.)*)"\s*;?\s*(?:#.*)?', value)
        if not match:
            raise ValueError(f"Unsupported GTK2 setting syntax: {value!r}")
        value = match[1]
        escapes = {'\\': '\\', '"': '"', 'n': '\n', 't': '\t', 'r': '\r'}
    else:
        escapes = {'\\': '\\', 's': ' ', 'n': '\n', 't': '\t', 'r': '\r'}
    def unescape(match):
        if match[1] not in escapes:
            raise ValueError(f"Unsupported escape in GTK setting: {match[0]!r}")
        return escapes[match[1]]
    return re.sub(r'\\(.)', unescape, value)


def gtk_string_encode(value, version):
    if not isinstance(value, str) or any(ord(c) < 32 or ord(c) == 127 for c in value):
        raise ValueError("GTK theme and font names must be single-line text")
    value = value.replace('\\', '\\\\')
    if version == 2:
        return '"' + value.replace('"', '\\"') + '"'
    # GKeyFile ignores leading spaces; encode those explicitly.
    return '\\s' * (len(value) - len(value.lstrip(' '))) + value.lstrip(' ')


def gtk_document(data, version):
    """Find direct GTK settings without interpreting includes or desktop APIs.

    Return line indices and decoded values. Preserve all unrelated bytes when
    editing; reject ambiguous syntax instead of rewriting unknown directives.
    """
    text = data.decode('utf-8-sig')
    lines = text.splitlines(keepends=True)
    indices = {name: [] for name in GTK_KEYS}
    values = {name: '' for name in GTK_KEYS}
    in_settings = version == 2
    group_end = None
    has_settings = version == 2
    # GTK2 allows block comments. Do not mistake commented-out assignments for
    # live settings. Match only whole, simple assignment lines.
    block_comment = False
    for i, line in enumerate(lines):
        stripped = line.strip()
        if version == 2:
            if block_comment:
                if '*/' in stripped:
                    block_comment = False
                    if stripped.split('*/', 1)[1].strip():
                        raise ValueError('GTK2: unsupported text after multiline comment')
                continue
            if stripped.startswith('/*'):
                block_comment = '*/' not in stripped
                continue
        else:
            group = re.fullmatch(r'\[([^]]+)\]', stripped)
            if group:
                if in_settings:
                    group_end = i
                in_settings = group[1] == 'Settings'
                if in_settings:
                    if has_settings:
                        raise ValueError('Duplicate GTK [Settings] group')
                    has_settings = True
                    group_end = len(lines)
                continue
        if not in_settings:
            continue
        for name, key in GTK_KEYS.items():
            match = re.match(r'^\s*' + re.escape(key) + r'\s*=\s*(.*?)\s*$', line)
            if match:
                values[name] = gtk_string_decode(match[1], version)
                indices[name].append(i)
    if block_comment:
        raise ValueError('Unterminated GTK2 block comment')
    return lines, indices, values, has_settings, group_end


def gtk_update_document(data, version, changes):
    lines, indices, _, has_settings, group_end = gtk_document(data, version)
    if not changes:
        return data
    nl = '\r\n' if b'\r\n' in data else '\n'
    edits = {}
    additions = []
    for name, value in changes.items():
        key = GTK_KEYS[name]
        assignment = f'{key}={gtk_string_encode(value, version)}{nl}' if value else ''
        # For GTK2, append the explicit choice after existing include lines.
        # An unset choice removes only direct assignments (includes still apply).
        for i in indices[name]:
            edits[i] = ''
        if assignment:
            if version == 2 or not indices[name]:
                additions.append(assignment)
            else:
                edits[indices[name][-1]] = assignment
    if additions:
        if version == 2:
            insert_at = len(lines)
        elif has_settings:
            insert_at = group_end
        else:
            insert_at = len(lines)
            additions.insert(0, f'[Settings]{nl}')
        if insert_at and lines[insert_at - 1] and not lines[insert_at - 1].endswith(('\n', '\r')):
            lines[insert_at - 1] += nl
        # New assignments must be before the next INI group, not in it.
        lines[insert_at:insert_at] = additions
        edits = {i + (len(additions) if i >= insert_at else 0): value for i, value in edits.items()}
    result = ''.join(edits.get(i, line) for i, line in enumerate(lines)).encode('utf-8')
    return (b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b'') + result


def gtk_theme_names(version, theme_root):
    data = os.environ.get('XDG_DATA_HOME', '')
    data = Path(data) if os.path.isabs(data) else Path.home() / '.local/share'
    dirs = os.environ.get('XDG_DATA_DIRS') or '/usr/local/share:/usr/share'
    roots = [Path.home() / '.themes']
    if version != 2:
        roots += [data / 'themes', theme_root.parent]
        roots += [Path(p) / 'themes' for p in dirs.split(':') if os.path.isabs(p)]
    # GTK2 uses ~/.themes and its compiled data prefix (not XDG_DATA_HOME).
    roots += [Path('/usr/share/themes')]
    prefix = os.environ.get('GTK_DATA_PREFIX')
    if prefix and os.path.isabs(prefix):
        roots.append(Path(prefix) / 'share/themes')
    # GTK2 has its own theme search path. Do not offer directories containing
    # only icon themes, key themes, or styles for another GTK major version.
    # Debian 13 / Excalibur: GTK3.24 and GTK4.18 support versioned theme
    # directories with fallback to older minor versions.
    relatives = (['gtk-2.0/gtkrc'] if version == 2 else
                 [f'gtk-{version}.{minor}/gtk.css' for minor in range(0, 25 if version == 3 else 19)])
    names = set()
    if version == 3:
        names.update(('Adwaita', 'HighContrast'))
    elif version == 4:
        names.update(('Adwaita', 'Default'))
    for root in roots:
        if root.is_dir():
            for item in root.iterdir():
                if any((item / relative).is_file() for relative in relatives):
                    names.add(item.name)
    if version in (3, 4):
        # The configurator can generate this theme on Apply if not yet present.
        names.add(theme_root.name)
    return sorted(names, key=lambda x: (x.casefold(), x))


def gtk_read_settings(paths, theme_root):
    result = {}
    for version, path in paths.items():
        record = {'file': str(path), 'themes': gtk_theme_names(version, theme_root)}
        try:
            data = path.read_bytes() if path.exists() else b''
            _, _, values, _, _ = gtk_document(data, version)
            record.update(values)
            if path.is_symlink():
                record['error'] = 'Settings file is a symbolic link; edit its target using your existing configuration mechanism.'
        except (OSError, ValueError) as error:
            record['error'] = str(error)
        result[str(version)] = record
    return result


def gtk_apply_settings(paths, request):
    prepared = []
    for major, changes in request.items():
        version = int(major)
        path = paths[version]
        if not isinstance(changes, dict) or set(changes) - set(GTK_KEYS):
            raise ValueError('Invalid GTK settings request')
        if path.is_symlink():
            raise ValueError(f'Refusing to replace symbolic link: {path}')
        data = path.read_bytes() if path.exists() else b''
        _, _, values, _, _ = gtk_document(data, version)
        updates = {}
        for name, change in changes.items():
            if not isinstance(change, dict) or set(change) != {'old', 'new'}:
                raise ValueError('Invalid GTK settings change')
            if values[name] != change['old']:
                raise ValueError(f'{path}: {GTK_KEYS[name]} changed outside the configurator; reopen it before applying')
            if change['new'] != values[name]:
                gtk_string_encode(change['new'], version)
                updates[name] = change['new']
        updated = gtk_update_document(data, version, updates)
        if updated != data:
            mode = (path.stat().st_mode & 0o777) if path.exists() else 0o644
            prepared.append((path, data, updated, mode))
    # Validate all requests before writing any file; write each file atomically.
    staged = []
    try:
        for path, old, updated, mode in prepared:
            path.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=path.parent, prefix='.qtcurve-settings-', delete=False) as out:
                temp = Path(out.name)
                staged.append((path, old, temp))
                out.write(updated)
                out.flush()
                os.fchmod(out.fileno(), mode)
        for path, old, temp in staged:
            if path.is_symlink() or (path.read_bytes() if path.exists() else b'') != old:
                raise ValueError(f'{path} changed while preparing updates; retry')
        written = []
        for path, old, temp in staged:
            try:
                os.replace(temp, path)
                written.append(str(path))
            except OSError as error:
                raise OSError(f'{error}; already updated: {", ".join(written) or "none"}') from error
    finally:
        for _, _, temp in staged:
            temp.unlink(missing_ok=True)


def gtk_settings_main(argv):
    parser = argparse.ArgumentParser(description='Read or update native GTK settings (no desktop integration)')
    parser.add_argument('action', choices=('read', 'apply'))
    parser.add_argument('--config-root', type=Path, required=True)
    parser.add_argument('--gtk2-file', type=Path, required=True)
    parser.add_argument('--theme-root', type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        paths = gtk_config_files(args.config_root, args.gtk2_file)
        if args.action == 'apply':
            request = json.load(sys.stdin)
            if not isinstance(request, dict) or set(request) - {'2', '3', '4'}:
                raise ValueError('Invalid GTK settings request')
            gtk_apply_settings(paths, request)
        print(json.dumps(gtk_read_settings(paths, args.theme_root), ensure_ascii=True))
    except (OSError, ValueError, TypeError, KeyError) as error:
        parser.exit(1, f'Error: {error}\n')


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "gtk-settings":
        gtk_settings_main(sys.argv[2:])
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tde-globals", "--palette", dest="tde_globals", type=Path,
                        default=tde_path(),
                        help="Optional TDE or KDE Plasma kdeglobals palette (auto-detected when available)")
    parser.add_argument("--style", type=Path, help="QtCurve stylerc; otherwise use the standard search paths")
    parser.add_argument("--gtk-version", type=int, choices=(3, 4), default=3, help="Target GTK major version (default: 3)")
    destination = parser.add_mutually_exclusive_group(required=True)
    destination.add_argument("--output", type=Path, help="Destination gtk.css for one GTK version")
    destination.add_argument("--theme-root", type=Path, help="Generate both gtk-3.0/gtk.css and gtk-4.0/gtk.css below this directory")
    args = parser.parse_args()
    try:
        override = os.environ.get("QTCURVE_TDE_GLOBALS")
        if override and not Path(override).expanduser().is_file():
            print("Warning: QTCURVE_TDE_GLOBALS points to a missing file; "
                  "ignoring it and searching available desktop palettes.", file=sys.stderr)
        style = style_path(args.style)
        palette = args.tde_globals.expanduser() if args.tde_globals is not None else None
        if palette is not None and not palette.is_file():
            raise FileNotFoundError(f"Desktop palette file does not exist: {palette}")
        if args.theme_root is not None:
            root = args.theme_root.expanduser()
            outputs = {version: root / f"gtk-{version}.0/gtk.css" for version in (3, 4)}
        else:
            outputs = {args.gtk_version: args.output.expanduser()}
        inputs = set()
        if palette is not None:
            inputs.add(palette.resolve())
        if style is not None:
            inputs.add(style.resolve())
        resolved = set()
        for output in outputs.values():
            target = output.resolve()
            if target in inputs or target in resolved:
                raise ValueError("Output must not overwrite an input file or another output")
            if output.exists() and not output.is_file():
                raise ValueError(f"Not a regular output file: {output}")
            for parent in output.parents:
                if parent.exists() and not parent.is_dir():
                    raise ValueError(f"Not an output directory: {parent}")
            resolved.add(target)
        # Read both inputs once and render every requested version before writing.
        options = read_entries(style) if style else {}
        theme = Theme(read_palette(palette), options)
        rendered = {version: theme.render(version) for version in outputs}
        for version, output in outputs.items():
            atomic_write(output, rendered[version])
        palette_label = str(palette) if palette is not None else "built-in defaults (no TDE/KDE palette found)"
        print(f"Palette: {palette_label}\nQtCurve: {style if style else 'upstream defaults (supported subset)'}")
        for version, output in outputs.items():
            print(f"GTK{version} CSS: {output}")
        for warning in sorted(theme.warnings):
            print(f"Warning: {warning}", file=sys.stderr)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Error: {error}\n")


if __name__ == "__main__":
    main()
