# SPDX-License-Identifier: LGPL-2.1-or-later
"""Standard-library tests: python3 gtk3/test_generate_theme.py."""
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).with_name('generate-theme.py')
spec = importlib.util.spec_from_file_location('qtcgtk3', SCRIPT)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

PALETTE = {
    'background': '45,51,60', 'foreground': '245,245,245',
    'windowBackground': '30,35,40', 'windowForeground': '240,240,240',
    'alternateBackground': '50,55,60', 'buttonBackground': '60,65,75',
    'buttonForeground': '220,230,240', 'selectBackground': '90,110,140',
    'selectForeground': '255,255,255', 'font': 'DejaVu Sans,14,-1,5,50,0,0,0,0,0',
}

class ThemeTests(unittest.TestCase):
    def test_palette_roles(self):
        css = mod.Theme(PALETTE, {}).render()
        for name, value in mod.ROLES.items():
            self.assertIn(f'@define-color qtc_{name} {mod.hexcolor(mod.rgb(PALETTE[value]))};', css)
        self.assertIn('gtk-contained-dark.css', css)
        self.assertNotIn('font-family:', css)
        self.assertNotIn('font-size: 14pt;', css)
        self.assertIn('listbox row:selected:nth-child(odd)', css)

    def test_light_palette(self):
        css = mod.Theme(dict(PALETTE, background='255,255,255'), {}).render()
        self.assertIn('gtk-contained.css', css)
        self.assertNotIn('gtk-contained-dark.css', css)

    def test_gtk3_readable_entries_and_disabled_controls(self):
        palettes = (dict(PALETTE, background='53,60,74', foreground='255,255,255',
                         buttonBackground='65,69,81', buttonForeground='255,255,255',
                         windowBackground='53,58,69', windowForeground='255,255,255'),
                    dict(PALETTE, background='240,240,240', foreground='20,20,20',
                         buttonBackground='230,230,230', buttonForeground='20,20,20',
                         windowBackground='255,255,255', windowForeground='0,0,0'))
        for palette in palettes:
            theme = mod.Theme(palette, {'appearance': 'dullglass', 'lvAppearance': 'darkinverted'})
            before = theme.p.copy()
            css = theme.render(3)
            rules = css.split('\n\n')
            def declarations(selector):
                matches = [r.split(' {\n', 1)[1] for r in rules if ' {\n' in r
                           and selector in r.split(' {\n', 1)[0].split(', ')]
                self.assertTrue(matches, selector)
                return matches[-1]
            for node in ('entry:not(.flat):not(:disabled)',
                         'textview.view text:backdrop:not(:selected):not(:disabled)',
                         'spinbutton:not(.vertical):not(:disabled)'):
                self.assertIn('background-color: @qtc_window; background-image: none; color: @qtc_text;',
                              declarations(node))
            self.assertIn('background-color: @qtc_selected;', declarations('textview text selection:backdrop:focus'))
            self.assertIn('background-color: @qtc_base;', declarations('treeview.view'))
            for state in (':disabled', ':backdrop:disabled', ':checked:disabled', ':backdrop:checked:disabled'):
                for node in ('button:not(.flat)', 'combobox > box > button.combo'):
                    body = declarations(node + state)
                    self.assertIn('background-color: @qtc_gtk3_disabled_button; background-image: none;', body)
                    self.assertIn('opacity: 1;', body)
                self.assertIn('color: @qtc_gtk3_disabled_button_text;',
                              declarations('combobox > box > button.combo' + state + ' cellview'))
            for state in (':disabled', ':backdrop:disabled'):
                for node in ('spinbutton:not(.vertical)', 'spinbutton.vertical > entry', 'entry:not(.flat)'):
                    self.assertIn('background-color: @qtc_gtk3_disabled_field;', declarations(node + state))
                for node in ('spinbutton:not(.vertical) > button', 'spinbutton.vertical > button:first-child'):
                    self.assertIn('color: @qtc_gtk3_disabled_field_text;', declarations(node + state))
                    self.assertIn('-gtk-icon-effect: none;', declarations(node + state))
                self.assertIn('background-color: transparent;',
                              declarations('spinbutton:not(.vertical) > entry' + state))
            for state in ('', ':hover', ':active', ':backdrop', ':disabled', ':backdrop:disabled'):
                self.assertIn('background-color: @qtc_window; background-image: none;',
                              declarations('treeview.view header button' + state))
            for role, expected in (
                ('gtk3_disabled_button', mod.mix(before['button'], before['button_text'], .10)),
                ('gtk3_disabled_field', mod.mix(before['window'], before['text'], .10))):
                self.assertIn(f'@define-color qtc_{role} {mod.hexcolor(expected)};', css)
            self.assertEqual(before, theme.p)
            self.assertNotIn('qtc_gtk3_disabled_', theme.render(4))
            self.assertEqual(css, theme.render(3))

    def test_gtk3_disabled_switch_and_expander_toolbar(self):
        palettes = (PALETTE, dict(PALETTE, background='240,240,240', foreground='20,20,20',
                                  buttonBackground='230,230,230', buttonForeground='20,20,20'))
        for palette in palettes:
            theme = mod.Theme(palette, {'appearance': 'dullglass'})
            before = theme.p.copy()
            css = theme.render(3)
            def declarations(selector):
                matches = [r.split(' {\n', 1)[1] for r in css.split('\n\n') if ' {\n' in r
                           and selector in r.split(' {\n', 1)[0].split(', ')]
                self.assertTrue(matches, selector)
                return matches[-1]
            for state in (':disabled', ':backdrop:disabled', ':checked:disabled', ':backdrop:checked:disabled'):
                root = declarations('switch' + state)
                role = 'gtk3_disabled_switch_on' if ':checked' in state else 'gtk3_disabled_field'
                self.assertIn(f'background-color: @qtc_{role}; background-image: none;', root)
                thumb = declarations('switch' + state + ' > slider')
                self.assertIn('background-color: @qtc_gtk3_disabled_switch_thumb; background-image: none;', thumb)
                self.assertIn('opacity: 1;', thumb)
            for name, value in (('gtk3_disabled_switch_on', mod.mix(before['selected'], before['window'], .35)),
                                ('gtk3_disabled_switch_thumb', mod.mix(before['button'], before['button_text'], .40))):
                self.assertIn(f'@define-color qtc_{name} {mod.hexcolor(value)};', css)
            tool = 'expander toolbar.inline-toolbar'
            for state in ('', ':backdrop'):
                self.assertIn('background-color: @qtc_window; background-image: none;', declarations(tool + state))
                self.assertIn(theme.surface('appearance', 'button'), declarations(tool + ' toolbutton > button' + state))
            for state in (':disabled', ':backdrop:checked:disabled'):
                self.assertIn('background-color: @qtc_gtk3_disabled_button;', declarations(tool + ' toolbutton > button' + state))
            idle_flat = tool + ' toolbutton > button.flat:not(:hover):not(:checked):not(:active)'
            self.assertIn(theme.surface('appearance', 'button'), declarations(idle_flat + ':not(:disabled)'))
            self.assertIn('background-color: @qtc_gtk3_disabled_button;', declarations(idle_flat + ':backdrop:disabled'))
            self.assertEqual(before, theme.p)
            gtk4 = theme.render(4)
            self.assertNotIn('gtk3_disabled_switch_', gtk4)
            self.assertNotIn(tool, gtk4)
            self.assertEqual(css, theme.render(3))

    def test_dull_glass_gradient(self):
        theme = mod.Theme(PALETTE, {'appearance': 'dullglass'})
        self.assertEqual(mod.GRADIENTS['dullglass'], [(0, 1.05), (.499, .984), (.5, .928), (1, 1)])
        expected = theme.surface('appearance', 'button')
        self.assertIn('linear-gradient(to bottom,', expected)
        for position, factor in mod.GRADIENTS['dullglass']:
            self.assertIn(f'{mod.hexcolor(theme.shade(theme.p["button"], factor))} {position*100:g}%', expected)
        for version in (3, 4):
            self.assertIn(expected, theme.render(version))
        self.assertFalse(theme.warnings)

    def test_gtk4_palette_and_resource(self):
        for background, resource in [('45,51,60', 'gtk-dark.css'), ('255,255,255', 'gtk.css')]:
            css = mod.Theme(dict(PALETTE, background=background), {}).render(4)
            self.assertIn(f'resource:///org/gtk/libgtk/theme/Default/{resource}', css)
            self.assertNotIn('Adwaita/gtk-contained', css)
            for name in mod.ROLES:
                self.assertIn(f'@define-color qtc_{name}', css)
            self.assertNotIn('font-family:', css)
            self.assertNotIn('font-size: 14pt;', css)
            self.assertIn('columnview listview > row:selected:nth-child(odd)', css)
            self.assertIn('popover.menu button.model:hover', css)

    def test_gtk4_menu_accent_only_on_hover(self):
        palette = dict(PALETTE, background='53,60,74', foreground='255,255,255',
                       linkColor='127,158,238')
        theme = mod.Theme(palette, {})
        css = theme.render(4)
        accent = '#9fb6f2'
        self.assertIn('menubar > item:selected, menubar > item.active {\n  color: @qtc_text; box-shadow: none;', css)
        self.assertIn('menubar > item:selected > label, menubar > item.active > label {\n  color: @qtc_text;', css)
        self.assertIn('menubar > item:hover:not(:disabled) {\n  color: ' + accent, css)
        self.assertIn('menubar > item:hover:not(:disabled) > label {\n  color: ' + accent, css)
        self.assertEqual(css.count(accent), 3)  # hover text, underline, child label
        self.assertIn('menubar > item:focus-visible:not(:hover):not(:disabled) {\n  outline: 1px solid @qtc_text;', css)
        self.assertIn('menubar > item.active:disabled > label {\n  color: @qtc_disabled_text;', css)
        self.assertNotIn('menubar > item', theme.render(3))
        light = mod.Theme(dict(palette, background='255,255,255', foreground='0,0,0'), {}).render(4)
        self.assertIn('menubar > item:hover:not(:disabled) {\n  color: #5f76b2;', light)

    def test_gtk4_menu_popup_uses_application_background(self):
        for background, foreground in [('53,60,74', '255,255,255'),
                                       ('230,235,240', '20,25,30')]:
            palette = dict(PALETTE, background=background, foreground=foreground)
            for appearance in ('flat', 'harsh', 'darkinverted'):
                theme = mod.Theme(palette, {'menuBgndAppearance': appearance,
                                            'lighterPopupMenuBgnd': '-40'})
                css = theme.render(4)
                self.assertIn('@define-color qtc_window ' + mod.hexcolor(mod.rgb(background)), css)
                self.assertNotEqual(theme.p['menu'], theme.p['window'])
                # The imported GTK4 Default theme uses both .menu and
                # .background on its contents selector. A single-class
                # override is insufficient even when emitted later.
                self.assertIn('popover.menu > contents, popover.menu > arrow, '
                              'popover.menu.background > contents, popover.menu.background > arrow {\n'
                              '  background-color: @qtc_window; background-image: none; color: @qtc_text;', css)
                self.assertIn('popover > contents {\n  ' + theme.surface('menuBgndAppearance', 'menu'), css)
                self.assertIn('popover.menu {\n  background-color: transparent; background-image: none;', css)
                self.assertNotIn('popover.menu > contents', theme.render(3))

    def test_gtk4_table_headers_follow_window_palette(self):
        theme = mod.Theme(PALETTE, {'lvAppearance': 'darkinverted', 'appearance': 'harsh'})
        gtk3 = theme.render(3)
        css = theme.render(4)
        self.assertIn('columnview.view > header', css)
        self.assertIn('treeview.view > header > button:hover', css)
        self.assertIn('columnview.view > header > button:backdrop:checked', css)
        rules = css.split('\n\n')
        normal = next(r for r in rules if r.startswith('columnview > header > button,'))
        self.assertIn('background-color: @qtc_window; background-image: none; color: @qtc_text;', normal)
        self.assertIn('border-right: 1px solid @qtc_border;', normal)
        self.assertNotIn('linear-gradient', normal)
        self.assertIn('columnview.view > header > button:backdrop:disabled', css)
        self.assertNotIn('columnview.view > header', gtk3)
        self.assertIn('treeview header button', gtk3)
        self.assertEqual(gtk3, theme.render(3))

    def test_gtk4_sidebar_uses_window_background(self):
        theme = mod.Theme(PALETTE, {})
        css = theme.render(4)
        rules = css.split('\n\n')
        panel = next(r for r in rules if r.startswith('stacksidebar.sidebar, .sidebar:not(separator),'))
        self.assertIn('background-color: @qtc_window; background-image: none; color: @qtc_text;', panel)
        self.assertIn('border-right: 2px solid @qtc_sidebar_border; border-left: none;', css)
        self.assertIn('border-left: 2px solid @qtc_sidebar_border; border-right: none;', css)
        inner = next(r for r in rules if r.startswith('stacksidebar.sidebar > list, .sidebar:not(separator) list,'))
        self.assertIn('background-color: @qtc_window; background-image: none;', inner)
        rows = next(r for r in rules if r.startswith('stacksidebar.sidebar > list > row:not(:selected):not(:hover),'))
        self.assertIn('listview.navigation-sidebar > row:not(:selected):not(:hover)', rows)
        self.assertIn('background-color: @qtc_window; background-image: none;', rows)
        active = next(r for r in rules if r.startswith('stacksidebar.sidebar > list > row:hover:not(:disabled),'))
        self.assertIn('color: @qtc_selected_text;', active)
        self.assertIn('stacksidebar.sidebar > list > row:selected:disabled', css)
        self.assertNotIn('stacksidebar.sidebar', theme.render(3))
        self.assertNotIn('qtc_sidebar_border', theme.render(3))

    def test_gtk4_disabled_palette_and_controls(self):
        for palette in (PALETTE, dict(PALETTE, background='245,245,245', foreground='20,20,20',
                        buttonBackground='230,230,230', buttonForeground='20,20,20',
                        windowBackground='255,255,255', windowForeground='0,0,0')):
            theme = mod.Theme(palette, {})
            gtk3 = theme.render(3)
            before = theme.p.copy()
            css = theme.render(4)
            for fg, bg in (('text', 'window'), ('button_text', 'button'), ('base_text', 'base')):
                surface = before[bg] if bg == 'window' else mod.mix(before[bg], before['window'], .35)
                color = mod.mix(before[fg], surface, .28)
                self.assertIn(f'@define-color qtc_disabled_{fg} {mod.hexcolor(color)};', css)
                self.assertLess(sum(abs(x-y) for x,y in zip(color, before[fg])),
                                sum(abs(x-y) for x,y in zip(before['disabled_'+fg], before[fg])))
            self.assertIn('button:backdrop:checked:disabled', css)
            self.assertIn('background-color: @qtc_disabled_button; background-image: none; color: @qtc_disabled_button_text;', css)
            self.assertIn('button:disabled image:disabled {\n  -gtk-icon-filter: opacity(0.85);', css)
            self.assertIn('entry:disabled > text, spinbutton:disabled > text', css)
            self.assertIn('checkbutton:disabled > check:checked', css)
            self.assertIn('scale.horizontal:disabled > trough > slider', css)
            self.assertIn('switch:checked:disabled', css)
            self.assertIn('popover.menu button.model:disabled label', css)
            self.assertNotIn('@define-color qtc_disabled_button ', gtk3)
            self.assertEqual(before, theme.p)
            self.assertEqual(gtk3, theme.render(3))
            self.assertEqual(css, theme.render(4))

    def test_gtk4_disabled_spinbutton(self):
        palettes = (dict(PALETTE, background='53,60,74', foreground='255,255,255',
                         windowBackground='53,58,69', windowForeground='255,255,255',
                         buttonBackground='65,69,81', buttonForeground='255,255,255'),
                    dict(PALETTE, background='245,245,245', foreground='20,20,20',
                         windowBackground='255,255,255', windowForeground='0,0,0',
                         buttonBackground='230,230,230', buttonForeground='20,20,20'))
        for palette in palettes:
            theme = mod.Theme(palette, {'appearance': 'harsh'})
            gtk3 = theme.render(3)
            css = theme.render(4)
            spin = mod.mix(theme.p['window'], theme.p['text'], .10)
            self.assertIn(f'@define-color qtc_disabled_spin {mod.hexcolor(spin)};', css)
            self.assertIn(f'@define-color qtc_disabled_spin_text {mod.hexcolor(mod.mix(theme.p["base_text"], spin, .28))};', css)
            # Match the imported Default theme's actual selector specificity,
            # not only the generic spinbutton:disabled selector.
            rules = css.split('\n\n')
            def declarations(selector):
                matches = [r.split(' {\n', 1)[1] for r in rules if ' {\n' in r
                           and selector in r.split(' {\n', 1)[0].split(', ')]
                self.assertTrue(matches, selector)
                return matches[-1]
            for state in (':disabled', ':backdrop:disabled'):
                for root in ('spinbutton:not(.vertical)', 'spinbutton.vertical'):
                    body = declarations(root + state)
                    self.assertIn('background-color: @qtc_disabled_spin;', body)
                    self.assertIn('opacity: 1;', body)
                    text = declarations(root + state + ' > text')
                    self.assertIn('color: @qtc_disabled_spin_text;', text)
                    self.assertIn('background-color: transparent;' if ':not' in root else
                                  'background-color: @qtc_disabled_spin;', text)
                    for direction in ('up', 'down'):
                        arrow = root + ' > button.' + (('image-button.' + direction + ':not(.flat)')
                                                       if ':not' in root else direction) + state
                        body = declarations(arrow)
                        self.assertIn('color: @qtc_disabled_spin_button_text;', body)
                        self.assertIn('background-color: @qtc_disabled_spin;', body)
                        self.assertIn('background-image: none;', body)
                        self.assertIn('-gtk-icon-filter: none;', body)
                        for image in (' image', ' image:disabled'):
                            self.assertIn('-gtk-icon-filter: none;', declarations(arrow + image))
            self.assertNotIn('qtc_disabled_spin', gtk3)
            self.assertEqual(gtk3, theme.render(3))
            self.assertEqual(css, theme.render(4))

    def test_gtk4_shared_style(self):
        theme = mod.Theme(PALETTE, {'round': 'none', 'appearance': 'customgradient3',
                                   'sliderWidth': '25', 'thin': '0',
                                   'customgradient3': '3d,0,1.2,0.5,1,1,0.8'})
        old = theme.render()
        new = theme.render(4)
        for expected in ('border-radius: 0px', 'min-width: 23px', 'padding: 5px 10px',
                         theme.surface('appearance', 'button')):
            self.assertIn(expected, old)
            self.assertIn(expected, new)
        self.assertNotIn('popover.menu button.model', old)
        self.assertEqual(old, theme.render(3))
        self.assertFalse(theme.warnings)
        with self.assertRaises(ValueError):
            theme.render(2)

    def test_gtk4_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            palette = root / 'kdeglobals'
            palette.write_text('[General]\n' + '\n'.join(k+'='+v for k,v in PALETTE.items()))
            style = root / 'stylerc'; style.write_text('appearance=harsh\n')
            before = palette.read_bytes(), style.read_bytes()
            output = root / 'gtk.css'
            cmd = [sys.executable, str(SCRIPT), '--tde-globals', str(palette), '--style', str(style), '--output', str(output)]
            result = subprocess.run(cmd + ['--gtk-version', '4'], check=True, capture_output=True, text=True)
            self.assertIn('GTK4 CSS:', result.stdout)
            self.assertIn('Default/gtk-dark.css', output.read_text())
            self.assertEqual(before, (palette.read_bytes(), style.read_bytes()))
            original = output.read_bytes()
            self.assertNotEqual(subprocess.run(cmd + ['--gtk-version', '2'], capture_output=True).returncode, 0)
            self.assertEqual(output.read_bytes(), original)
            self.assertEqual(sorted(p.name for p in root.iterdir()), ['gtk.css', 'kdeglobals', 'stylerc'])

    def test_combined_theme_cli_matches_single_outputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            palette = root / 'kdeglobals'
            palette.write_text('[General]\n' + '\n'.join(k+'='+v for k,v in PALETTE.items()))
            style = root / 'stylerc'
            style.write_text('[General]\nround=none\nappearance=harsh\nsliderWidth=25\n')
            before = palette.read_bytes(), style.read_bytes()
            theme_root = root / 'profile with spaces' / 'data/themes/QtCurve-Unified'
            cmd = [sys.executable, str(SCRIPT), '--tde-globals', str(palette), '--style', str(style)]
            result = subprocess.run(cmd + ['--theme-root', str(theme_root)], check=True, capture_output=True, text=True)
            for version in (3, 4):
                self.assertIn(f'GTK{version} CSS:', result.stdout)
                output = theme_root / f'gtk-{version}.0/gtk.css'
                single = root / f'single-{version}.css'
                subprocess.run(cmd + ['--gtk-version', str(version), '--output', str(single)], check=True, capture_output=True)
                self.assertEqual(output.read_bytes(), single.read_bytes())
                self.assertIn('border-radius: 0px', output.read_text())
            self.assertEqual(before, (palette.read_bytes(), style.read_bytes()))
            first = (theme_root / 'gtk-3.0/gtk.css').read_bytes(), (theme_root / 'gtk-4.0/gtk.css').read_bytes()
            style.write_text('round=max\nappearance=flat\n')
            subprocess.run(cmd + ['--theme-root', str(theme_root)], check=True, capture_output=True)
            for index, version in enumerate((3, 4)):
                output = theme_root / f'gtk-{version}.0/gtk.css'
                self.assertNotEqual(first[index], output.read_bytes())
                self.assertIn('border-radius: 10px', output.read_text())
            self.assertEqual(before[0], palette.read_bytes())
            self.assertEqual(style.read_text(), 'round=max\nappearance=flat\n')
            self.assertEqual(sorted(str(p.relative_to(theme_root)) for p in theme_root.rglob('*') if p.is_file()), ['gtk-3.0/gtk.css', 'gtk-4.0/gtk.css'])

    def test_combined_theme_rejects_bad_inputs_before_writing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            palette = root / 'kdeglobals'
            palette.write_text('[General]\n' + '\n'.join(k+'='+v for k,v in PALETTE.items()))
            style = root / 'stylerc'
            style.write_text('round=none\n')
            theme_root = root / 'theme'
            cmd = [sys.executable, str(SCRIPT), '--tde-globals', str(palette), '--style', str(style), '--theme-root', str(theme_root)]
            subprocess.run(cmd, check=True, capture_output=True)
            paths = [theme_root / f'gtk-{v}.0/gtk.css' for v in (3, 4)]
            original = [p.read_bytes() for p in paths]
            palette_original = palette.read_bytes()
            palette.write_text('[General]\nbackground=invalid\n')
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertEqual(original, [p.read_bytes() for p in paths])
            palette.write_bytes(palette_original)
            paths[1].unlink()
            paths[1].symlink_to(style)
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertEqual(original[0], paths[0].read_bytes())
            self.assertEqual(style.read_text(), 'round=none\n')
            paths[1].unlink()
            paths[1].mkdir()
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertEqual(original[0], paths[0].read_bytes())
            self.assertNotEqual(subprocess.run(cmd + ['--output', str(root / 'other.css')], capture_output=True).returncode, 0)

    def test_appearance_and_geometry(self):
        theme = mod.Theme(PALETTE, {'round': 'none', 'appearance': 'flat', 'sliderWidth': '25', 'thin': '0'})
        css = theme.render()
        self.assertIn('border-radius: 0px', css)
        self.assertIn('min-width: 23px', css)
        self.assertIn('padding: 5px 10px', css)
        self.assertIn('background-image: none;', theme.surface('appearance', 'button'))

    def test_custom_gradient(self):
        theme = mod.Theme(PALETTE, {'appearance': 'customgradient3', 'customgradient3': '3d-alpha,0,1.2,1,0.5,1,0.5,1,0.8,1'})
        result = theme.surface('appearance', 'button')
        self.assertIn('linear-gradient', result)
        self.assertIn('rgba(60, 65, 75, 0.5) 50%', result)
        self.assertFalse(theme.warnings)

    def test_malformed_settings(self):
        theme = mod.Theme(PALETTE, {'sliderWidth': '999', 'appearance': 'customgradient9', 'customgradient9': '3d,0,NaN,1,1'})
        theme.render()
        self.assertEqual(theme.slider, 15)
        self.assertTrue(any('Invalid customgradient9' in w for w in theme.warnings))
        self.assertTrue(any('Unsupported appearance' in w for w in theme.warnings))
        for value in ('999,0,0', '-1,2,3', '0,0', '#12345'):
            with self.assertRaises(ValueError):
                mod.rgb(value)

    def test_missing_palette_uses_builtin_defaults(self):
        theme = mod.Theme({}, {})
        css = theme.render()
        self.assertIn('@define-color qtc_window', css)
        self.assertTrue(any('No complete desktop palette was found' in warning
                            for warning in theme.warnings))

    def test_config_resolution(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'stylerc').write_text('round=none\n')
            with patch.dict(os.environ, {'QTCURVE_CONFIG_DIR': tmp}, clear=True):
                self.assertEqual(mod.style_path(None), root / 'stylerc')
                self.assertEqual(mod.style_path(root / 'other'), root / 'other')
                os.environ['QTCURVE_CONFIG_FILE'] = str(root / 'override')
                self.assertEqual(mod.style_path(None), root / 'override')

    def test_cli_writes_only_output_and_rejects_bad_palette(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            palette = root / 'kdeglobals'
            palette.write_text('[General]\n' + '\n'.join(k+'='+v for k,v in PALETTE.items()))
            style = root / 'stylerc'; style.write_text('appearance=harsh\n')
            before = palette.read_bytes(), style.read_bytes()
            output = root / 'gtk.css'
            cmd = [sys.executable, str(SCRIPT), '--tde-globals', str(palette), '--style', str(style), '--output', str(output)]
            subprocess.run(cmd, check=True, capture_output=True)
            original = output.read_bytes()
            self.assertEqual(before, (palette.read_bytes(), style.read_bytes()))
            self.assertEqual(sorted(p.name for p in root.iterdir()), ['gtk.css', 'kdeglobals', 'stylerc'])
            palette.write_text('[General]\nbackground=invalid\n')
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertEqual(output.read_bytes(), original)
            self.assertNotEqual(subprocess.run(cmd[:-1]+[str(style)], capture_output=True).returncode, 0)
            self.assertEqual(style.read_bytes(), before[1])


class GtkSettingsTests(unittest.TestCase):
    def test_native_fonts_not_forced_by_theme(self):
        palette = dict(PALETTE)
        del palette['font']
        for version in (3, 4):
            css = mod.Theme(palette, {'appearance': 'dullglass'}).render(version)
            self.assertIn('native GTK font settings', css)
            self.assertNotIn('font-family:', css)
            self.assertNotIn('font-style:', css)
            self.assertNotIn('font-size: 14pt;', css)
            self.assertIn('linear-gradient', css)

    def test_gtk2_preserves_unrelated_settings_and_includes(self):
        before = (b'# GTK2 settings\ninclude "/some/other/gtkrc"\n'
                  b'gtk-icon-theme-name="Oxygen"\n'
                  b'/*\ngtk-font-name="Commented 10"\n*/\n'
                  b'gtk-theme-name="Old"\n'
                  b'gtk-font-name="Sans 10"\n'
                  b'include "/some/last/gtkrc"\n')
        after = mod.gtk_update_document(before, 2, {'theme': 'QtCurve', 'font': 'DejaVu Sans 14'})
        self.assertIn(b'gtk-icon-theme-name="Oxygen"\n', after)
        self.assertIn(b'/*\ngtk-font-name="Commented 10"\n*/', after)
        self.assertTrue(after.endswith(b'gtk-theme-name="QtCurve"\ngtk-font-name="DejaVu Sans 14"\n'))
        self.assertEqual(mod.gtk_document(after, 2)[2], {'theme': 'QtCurve', 'font': 'DejaVu Sans 14'})
        reset = mod.gtk_update_document(after, 2, {'font': ''})
        self.assertEqual(mod.gtk_document(reset, 2)[2], {'theme': 'QtCurve', 'font': ''})
        self.assertIn(b'include "/some/last/gtkrc"', reset)

    def test_ini_preserves_other_groups_crlf_and_bom(self):
        before = (b'\xef\xbb\xbf# comment\r\n[Settings]\r\n'
                  b'gtk-icon-theme-name=Oxygen\r\n'
                  b'gtk-theme-name=Old\r\n[Other]\r\ngtk-font-name=Unrelated 99\r\n')
        for version in (3, 4):
            after = mod.gtk_update_document(before, version, {'theme': 'New', 'font': 'Noto Sans 13'})
            self.assertEqual(after, before.replace(b'gtk-theme-name=Old\r\n', b'gtk-theme-name=New\r\ngtk-font-name=Noto Sans 13\r\n'))
            self.assertEqual(mod.gtk_document(after, version)[2], {'theme': 'New', 'font': 'Noto Sans 13'})
            reset = mod.gtk_update_document(after, version, {'font': ''})
            self.assertIn(b'[Other]\r\ngtk-font-name=Unrelated 99\r\n', reset)
            self.assertEqual(mod.gtk_document(reset, version)[2]['font'], '')

    def test_new_ini_group_and_escaping(self):
        for version in (2, 3, 4):
            value = 'A "quoted" \\ Font 12'
            data = mod.gtk_update_document(b'', version, {'font': value})
            self.assertEqual(mod.gtk_document(data, version)[2]['font'], value)
            self.assertEqual(mod.gtk_update_document(data, version, {}), data)
            with self.assertRaises(ValueError):
                mod.gtk_update_document(data, version, {'font': 'Bad\nfont'})
        data = mod.gtk_update_document(b'[Other]\nkey=value', 3, {'font': '  Sans 14'})
        self.assertEqual(mod.gtk_document(data, 3)[2]['font'], '  Sans 14')
        self.assertTrue(data.startswith(b'[Other]\nkey=value\n[Settings]\n'))

    def test_native_theme_discovery_filters_toolkit(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root / 'data'
            theme_root = data / 'themes/QtCurve-Unified'
            for path in (root / '.themes/Only2/gtk-2.0/gtkrc',
                         data / 'themes/Only3/gtk-3.24/gtk.css',
                         data / 'themes/Only4/gtk-4.18/gtk.css',
                         data / 'themes/KeyOnly/gtk-3.0/gtk-keys.css',
                         data / 'themes/Future/gtk-4.99/gtk.css'):
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('')
            with patch.dict(os.environ, {'HOME': tmp, 'XDG_DATA_HOME': str(data),
                                         'XDG_DATA_DIRS': str(root / 'system')}, clear=True):
                two = mod.gtk_theme_names(2, theme_root)
                three = mod.gtk_theme_names(3, theme_root)
                four = mod.gtk_theme_names(4, theme_root)
            self.assertIn('Only2', two)
            self.assertIn('Only3', three)
            self.assertIn('Only4', four)
            self.assertNotIn('Only2', three + four)
            self.assertNotIn('Only3', two + four)
            self.assertNotIn('Only4', two + three)
            self.assertNotIn('KeyOnly', three)
            self.assertNotIn('Future', four)
            self.assertIn('QtCurve-Unified', three)
            self.assertIn('QtCurve-Unified', four)

    def test_apply_independent_values_and_no_unrelated_writes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            paths = mod.gtk_config_files(root / 'profile', root / 'profile/gtkrc-2.0')
            desktop = root / '.trinity/share/config/kdeglobals'
            desktop.parent.mkdir(parents=True)
            desktop.write_text('untouched')
            paths[3].parent.mkdir(parents=True)
            paths[3].write_text('[Settings]\ngtk-icon-theme-name=Oxygen\n')
            paths[3].chmod(0o600)
            request = {'2': {'theme': {'old': '', 'new': 'Raleigh'}, 'font': {'old': '', 'new': 'Sans 11'}},
                       '3': {'theme': {'old': '', 'new': 'QtCurve-Unified'}, 'font': {'old': '', 'new': 'DejaVu Sans 14'}},
                       '4': {'theme': {'old': '', 'new': 'Adwaita'}, 'font': {'old': '', 'new': 'Noto Sans 16'}}}
            mod.gtk_apply_settings(paths, request)
            for v, name, font in ((2, 'Raleigh', 'Sans 11'), (3, 'QtCurve-Unified', 'DejaVu Sans 14'), (4, 'Adwaita', 'Noto Sans 16')):
                self.assertEqual(mod.gtk_document(paths[v].read_bytes(), v)[2], {'theme': name, 'font': font})
            self.assertIn('gtk-icon-theme-name=Oxygen', paths[3].read_text())
            self.assertEqual(paths[3].stat().st_mode & 0o777, 0o600)
            self.assertEqual(desktop.read_text(), 'untouched')
            mtimes = [path.stat().st_mtime_ns for path in paths.values()]
            mod.gtk_apply_settings(paths, {})
            self.assertEqual(mtimes, [path.stat().st_mtime_ns for path in paths.values()])

    def test_all_validation_before_writing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            paths = mod.gtk_config_files(root, root / '.gtkrc-2.0')
            paths[4].parent.mkdir()
            paths[4].write_text('[Settings]\ngtk-font-name=Externally changed 13\n')
            request = {'2': {'font': {'old': '', 'new': 'Sans 14'}},
                       '4': {'font': {'old': '', 'new': 'Sans 16'}}}
            with self.assertRaises(ValueError):
                mod.gtk_apply_settings(paths, request)
            self.assertFalse(paths[2].exists())
            self.assertEqual(paths[4].read_text(), '[Settings]\ngtk-font-name=Externally changed 13\n')
            paths[2].symlink_to(paths[4])
            with self.assertRaises(ValueError):
                mod.gtk_apply_settings(paths, {'2': request['2']})
            self.assertTrue(paths[2].is_symlink())

    def test_settings_cli_read_apply_profile(self):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            args = ['--config-root', str(root / 'profile'), '--gtk2-file', str(root / 'profile/gtkrc-2.0'),
                    '--theme-root', str(root / 'profile/data/themes/QtCurve-Unified')]
            env = dict(os.environ, HOME=tmp, XDG_DATA_HOME=str(root / 'data'))
            cmd = [sys.executable, str(SCRIPT), 'gtk-settings']
            result = json.loads(subprocess.run(cmd + ['read'] + args, check=True, capture_output=True, env=env).stdout)
            self.assertEqual(set(result), {'2', '3', '4'})
            self.assertFalse((root / 'profile').exists())
            request = {'3': {'theme': {'old': '', 'new': 'Adwaita'}, 'font': {'old': '', 'new': 'Sans 12'}}}
            result = json.loads(subprocess.run(cmd + ['apply'] + args, input=json.dumps(request).encode(), check=True, capture_output=True, env=env).stdout)
            self.assertEqual(result['3']['theme'], 'Adwaita')
            self.assertEqual(result['3']['font'], 'Sans 12')
            self.assertFalse((root / '.gtkrc-2.0').exists())
            self.assertFalse((root / '.config').exists())
            self.assertFalse((root / 'profile/gtk-4.0').exists())


if __name__ == '__main__':
    unittest.main(verbosity=2)
