# QtCurve Unified Configurator (standalone Qt6)

This executable hosts the upstream QtCurve editor directly in a KDE Frameworks-
independent Qt6 application. It uses the same Designer pages, `Options` model,
`setOptions()` / `setWidgetOptions()` mapping, preview, gradient editor, shade
editor, preset handling, image assets, and `stylerc` writer as the KF6 frontend.

The standalone build replaces the KDE-only integration points with small Qt6
compatibility adapters. The Window Manager page remains unavailable because it
requires a desktop-specific KWin integration; all widget-style settings remain
available. The adapter stores settings in the normal QtCurve INI format, keeps
unknown groups and keys, and rewrites comments/formatting when saving. It uses
libarchive for compressed preset import/export.

The surrounding Qt6 launcher retains the isolated `--profile DIRECTORY` and
explicit `--live` modes, GTK2/GTK3/GTK4 settings and theme generation, NoCSD
management, and live-file backup behavior. TDE is optional and is never needed
to open or save the QtCurve editor.

## Build

```sh
cmake -S . -B build -DQTC_QT6_ENABLE_KDE=OFF -DQTC_QT6_ENABLE_STANDALONE_CONFIGURATOR=ON
cmake --build build --target qtcurve-configurator
```

On Debian, install the additional archive development dependency with:

```sh
sudo apt-get install libarchive-dev
```

The standalone configurator also requires Qt6 Widgets, Qt6 Svg, Qt6 DBus, and
the QtCurve Qt6 style plugin built by the same tree.

## Run

```sh
build/qt6/configurator/qtcurve-configurator --profile build/test-profile
build/qt6/configurator/qtcurve-configurator --live
```

The `--live` mode writes the user's real QtCurve configuration and should only
be used after testing the isolated profile.


## Automated verification

After building, run the complete non-interactive check suite with:

```sh
cmake --build build --target qtcurve-configurator-check
```

This checks persisted-option coverage against the upstream editor, confirms the
full Designer UI and page set are present, runs the GTK generator tests, and
executes an offscreen Qt6 UI/configuration round-trip plus standalone save test.
