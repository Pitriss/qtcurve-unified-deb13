# SPDX-License-Identifier: LGPL-2.1-or-later
"""Tests for optional TDE/KDE palette discovery and fallback behavior."""
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).with_name("generate-theme.py")
spec = importlib.util.spec_from_file_location("qtcurve_generate_theme", SCRIPT)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class PaletteTests(unittest.TestCase):
    def test_builtin_palette_keeps_generation_available_without_desktop_config(self):
        theme = module.Theme({}, {})
        self.assertEqual(theme.p["window"], module.rgb(module.DEFAULT_PALETTE["background"]))
        self.assertEqual(theme.p["selected"], module.rgb(module.DEFAULT_PALETTE["selectBackground"]))
        self.assertTrue(any("built-in defaults" in warning for warning in theme.warnings))
        self.assertTrue(theme.render(3))
        self.assertTrue(theme.render(4))

    def test_reads_legacy_tde_general_palette(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "kdeglobals"
            values = {
                "background": "10,20,30", "foreground": "240,241,242",
                "windowBackground": "20,30,40", "windowForeground": "230,231,232",
                "alternateBackground": "30,40,50", "buttonBackground": "40,50,60",
                "buttonForeground": "220,221,222", "selectBackground": "50,100,150",
                "selectForeground": "255,255,255",
            }
            path.write_text("[General]\n" + "".join(f"{key}={value}\n" for key, value in values.items()))
            self.assertEqual(module.read_palette(path), values)
            theme = module.Theme(module.read_palette(path), {})
            self.assertEqual(theme.p["window"], (10, 20, 30))
            self.assertFalse(theme.warnings)

    def test_translates_kde_plasma_color_groups(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "kdeglobals"
            path.write_text(
                "[Colors:Window]\nBackgroundNormal=30,35,40\nForegroundNormal=240,240,240\n"
                "ForegroundLink=40,120,210\nForegroundVisited=130,80,170\n"
                "[Colors:View]\nBackgroundNormal=20,25,30\nBackgroundAlternate=45,50,55\nForegroundNormal=230,230,230\n"
                "[Colors:Button]\nBackgroundNormal=55,60,70\nForegroundNormal=220,225,230\n"
                "[Colors:Selection]\nBackgroundNormal=60,110,160\nForegroundNormal=255,255,255\n"
            )
            palette = module.read_palette(path)
            self.assertEqual(palette["background"], "30,35,40")
            self.assertEqual(palette["windowBackground"], "20,25,30")
            self.assertEqual(palette["alternateBackground"], "45,50,55")
            self.assertEqual(palette["buttonBackground"], "55,60,70")
            self.assertEqual(palette["selectBackground"], "60,110,160")
            self.assertEqual(palette["linkColor"], "40,120,210")
            theme = module.Theme(palette, {})
            self.assertEqual(theme.p["selected"], (60, 110, 160))
            self.assertFalse(theme.warnings)

    def test_autodetects_existing_kdeglobals_without_tdehome(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            config = home / ".config"
            config.mkdir()
            palette = config / "kdeglobals"
            palette.write_text("[General]\nName=Test\n")
            with patch.dict(os.environ, {"HOME": str(home), "XDG_CONFIG_HOME": str(config)}, clear=True):
                self.assertEqual(module.tde_path(), palette)

    def test_missing_environment_override_falls_back_to_kde_palette(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            config = home / ".config"
            config.mkdir()
            palette = config / "kdeglobals"
            palette.write_text("[General]\nName=KDE fallback\n")
            missing = home / ".trinity/share/config/kdeglobals"
            with patch.dict(os.environ, {
                "HOME": str(home),
                "XDG_CONFIG_HOME": str(config),
                "QTCURVE_TDE_GLOBALS": str(missing),
            }, clear=True):
                self.assertEqual(module.tde_path(), palette)

    def test_missing_environment_override_uses_builtin_palette(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            home = root / "home"
            config = home / ".config"
            config.mkdir(parents=True)
            missing = home / ".trinity/share/config/kdeglobals"
            output = root / "gtk.css"
            env = os.environ.copy()
            env.update({
                "HOME": str(home),
                "XDG_CONFIG_HOME": str(config),
                "TDEHOME": str(home / ".trinity"),
                "QTCURVE_TDE_GLOBALS": str(missing),
            })
            result = subprocess.run(
                [sys.executable, str(SCRIPT), "--output", str(output)],
                env=env, text=True, capture_output=True, check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(output.is_file())
            self.assertIn("built-in defaults", result.stdout)
            self.assertIn("QTCURVE_TDE_GLOBALS points to a missing file", result.stderr)

    def test_cli_succeeds_without_tde_or_kde_palette(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            home = root / "home"
            config = home / ".config"
            config.mkdir(parents=True)
            theme_root = root / "themes"
            env = os.environ.copy()
            env.update({"HOME": str(home), "XDG_CONFIG_HOME": str(config), "TDEHOME": str(home / ".trinity")})
            env.pop("QTCURVE_TDE_GLOBALS", None)
            result = subprocess.run(
                [sys.executable, str(SCRIPT), "--theme-root", str(theme_root)],
                env=env, text=True, capture_output=True, check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue((theme_root / "gtk-3.0/gtk.css").is_file())
            self.assertTrue((theme_root / "gtk-4.0/gtk.css").is_file())
            self.assertIn("built-in defaults", result.stdout)
            self.assertIn("built-in defaults", result.stderr)

    def test_explicit_missing_palette_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            output = root / "gtk.css"
            missing = root / "missing-kdeglobals"
            result = subprocess.run(
                [sys.executable, str(SCRIPT), "--palette", str(missing), "--output", str(output)],
                text=True, capture_output=True, check=False,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Desktop palette file does not exist", result.stderr)
            self.assertFalse(output.exists())

    def test_cli_uses_kde_palette_automatically(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            home = root / "home"
            config = home / ".config"
            config.mkdir(parents=True)
            palette = config / "kdeglobals"
            palette.write_text(
                "[Colors:Window]\nBackgroundNormal=30,35,40\nForegroundNormal=240,240,240\n"
                "[Colors:View]\nBackgroundNormal=20,25,30\nBackgroundAlternate=45,50,55\nForegroundNormal=230,230,230\n"
                "[Colors:Button]\nBackgroundNormal=55,60,70\nForegroundNormal=220,225,230\n"
                "[Colors:Selection]\nBackgroundNormal=60,110,160\nForegroundNormal=255,255,255\n"
            )
            output = root / "gtk.css"
            env = os.environ.copy()
            env.update({"HOME": str(home), "XDG_CONFIG_HOME": str(config)})
            env.pop("TDEHOME", None)
            env.pop("QTCURVE_TDE_GLOBALS", None)
            result = subprocess.run(
                [sys.executable, str(SCRIPT), "--output", str(output)],
                env=env, text=True, capture_output=True, check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(output.is_file())
            self.assertIn(str(palette), result.stdout)
            self.assertNotIn("built-in defaults", result.stderr)


if __name__ == "__main__":
    unittest.main()
