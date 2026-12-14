# QtCurve Widget Gallery

A visual regression and styling reference application for QtCurve Unified.
It contains three native frontends with matching page names and comparable
controls:

- Qt 6 Widgets (`qtc-widget-gallery-qt6`)
- GTK 3 (`gtk3-gallery.py`)
- GTK 4 (`gtk4-gallery.py`, GTK 4.10 or newer)

The gallery is a developer/test tool. It does not write desktop settings,
install themes, change the active desktop theme, or modify user configuration.
GTK CSS supplied with `--css` is loaded into that gallery process only.

## Build

From the QtCurve source root, configure the existing build directory with:

```sh
cmake -S . -B build -DQTC_BUILD_WIDGET_GALLERY=ON
cmake --build build --target qtc-widget-gallery-qt6 --parallel 2
```

The gallery requires Qt 6 Widgets, GTK 3 development files, GTK 4 development
files, Python 3 and PyGObject with the GTK 3 and GTK 4 introspection bindings.
The GTK frontends are interpreted scripts; they are not compiled into the Qt
plugin or linked to KDE Frameworks.

## Run

```sh
QT_PLUGIN_PATH=build/widget-gallery/plugins build/widget-gallery/qtc-widget-gallery-qt6 --style QtCurve
python3 widget-gallery/gtk3-gallery.py
python3 widget-gallery/gtk4-gallery.py
```

Load a generated stylesheet without installing it:

```sh
python3 widget-gallery/gtk3-gallery.py --css build/gtk3/gtk.css
python3 widget-gallery/gtk4-gallery.py --css build/gtk4/gtk.css
```

## Pages

All frontends expose the same page slugs:

- `buttons`: push, default, flat and checkable buttons; checkboxes, radio
  controls, switches and link buttons.
- `inputs`: text, password and search entries; combo/drop-down controls;
  spin buttons and multi-line editors.
- `ranges`: horizontal scales, progress bars, level bars and scrollbars.
- `containers`: notebooks/tabs, expanders, frames and split panes.
- `lists`: list, tree or table-like controls using the native toolkit widgets.
- `menus`: menu bar, toolbar and context/popover menus.
- `states`: disabled, checked, selected, focused and hoverable controls.
- `dialogs`: message, file, color and font chooser controls.

Each app accepts `--page <slug>`, `--screenshot <path>` and `--dark`. The GTK
apps also accept `--css <path>`. Screenshot capture uses the current display
and the specified output directory must already exist. The dark option asks
GTK for its dark variant and applies a deterministic dark palette to Qt6.

Capture all pages in all three frontends into the existing build directory:

```sh
bash widget-gallery/capture-screenshots.sh
```

Or provide an existing output directory:

```sh
bash widget-gallery/capture-screenshots.sh build
```

The capture helper does not create directories. By default it writes 24 light
reference PNGs, one per frontend and page. Set `QTC_GALLERY_CAPTURE_DARK=1`
to also capture 24 dark references. Use identical CSS inputs across iterations
and compare corresponding `qt6-*`, `gtk3-*` and `gtk4-*` images.
