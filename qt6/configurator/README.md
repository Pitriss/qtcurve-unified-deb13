# QtCurve Unified Configurator (standalone Qt6)

This is a KDE Frameworks-independent Qt6 Widgets application. It does not use
KConfig, KCM, Plasma, KWin, or KDE System Settings APIs.

The first version provides:

- common QtCurve settings for appearance, rounding, button effects, mouse-over,
  scrollbars, and selected boolean options;
- an advanced key/value editor for all explicit entries in `stylerc`, including
  keys not yet represented by a dedicated control;
- atomic writes to the selected `stylerc` using `QSaveFile`;
- a GTK3/GTK4 CSS generation page using the existing `gtk3/generate-theme.py`;
- `--config FILE` and `--profile DIRECTORY` for isolated configuration profiles.

The editor preserves unknown `stylerc` keys, but rewrites the file as a simple
`[Settings]` section and does not preserve comments or original formatting.
The advanced table exposes raw upstream key names and values. This v1 is not
feature-parity with the original KF6 KCM yet; the remaining upstream settings
will be migrated into native Qt6 controls in subsequent revisions.

GTK generation requires a compatible `kdeglobals` palette file. It writes CSS
only to the explicitly selected output directory. It does not select a GTK
theme, change desktop settings, or edit GTK settings files.

## Build

From the QtCurve source root:

```sh
cmake -S . -B build -DQTC_QT6_ENABLE_STANDALONE_CONFIGURATOR=ON
cmake --build build --target qtcurve-configurator
```

## Run

```sh
build/qt6/configurator/qtcurve-configurator
build/qt6/configurator/qtcurve-configurator --profile build/test-profile
```
