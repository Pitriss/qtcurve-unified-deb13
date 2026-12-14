#!/usr/bin/env python3
"""GTK 4 frontend for the QtCurve Unified widget gallery (GTK >= 4.10)."""
import argparse
import sys

import gi
gi.require_version("Gdk", "4.0")
gi.require_version("Gtk", "4.0")
gi.require_version("Graphene", "1.0")
from gi.repository import Gdk, Gio, GLib, Graphene, Gsk, Gtk

PAGES = (
    ("buttons", "Buttons & Selection"),
    ("inputs", "Input Controls"),
    ("ranges", "Ranges & Progress"),
    ("containers", "Containers & Tabs"),
    ("lists", "Lists & Tables"),
    ("menus", "Menus & Toolbars"),
    ("states", "Widget States"),
    ("dialogs", "Dialogs"),
)


def parse_args():
    parser = argparse.ArgumentParser(description="QtCurve Unified GTK4 widget gallery")
    parser.add_argument("--page", choices=[name for name, _ in PAGES], default="buttons")
    parser.add_argument("--css", help="Load this GTK4 stylesheet into this process only")
    parser.add_argument("--screenshot", help="Capture the window to a PNG and exit")
    parser.add_argument("--dark", action="store_true", help="Prefer the GTK dark theme variant")
    return parser.parse_args()


def box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10):
    return Gtk.Box(orientation=orientation, spacing=spacing)


def frame(title, child):
    result = Gtk.Frame(label=title)
    result.set_child(child)
    return result


def page(title):
    result = box(Gtk.Orientation.VERTICAL, 14)
    result.set_margin_top(14)
    result.set_margin_bottom(14)
    result.set_margin_start(14)
    result.set_margin_end(14)
    heading = Gtk.Label(label=title, xalign=0)
    heading.add_css_class("title-2")
    result.append(heading)
    return result


def grid():
    result = Gtk.Grid(column_spacing=12, row_spacing=10)
    result.set_margin_top(10)
    result.set_margin_bottom(10)
    result.set_margin_start(10)
    result.set_margin_end(10)
    return result


def add_dialog_button(container, label, callback):
    button = Gtk.Button(label=label)
    button.connect("clicked", callback)
    container.append(button)
    return button


def buttons_page():
    result = page("Buttons & Selection")
    buttons = box()
    buttons.append(Gtk.Button(label="Push button"))
    default = Gtk.Button(label="Default button")
    default.add_css_class("suggested-action")
    buttons.append(default)
    flat = Gtk.Button(label="Flat button")
    flat.add_css_class("flat")
    buttons.append(flat)
    toggle = Gtk.ToggleButton(label="Checkable")
    toggle.set_active(True)
    buttons.append(toggle)
    buttons.append(Gtk.LinkButton.new_with_label("https://example.invalid/", "Link button"))
    result.append(frame("Push buttons", buttons))

    selection = grid()
    check1 = Gtk.CheckButton(label="Unchecked checkbox")
    check2 = Gtk.CheckButton(label="Checked checkbox")
    check2.set_active(True)
    radio1 = Gtk.CheckButton(label="Radio option A")
    radio2 = Gtk.CheckButton(label="Radio option B")
    radio2.set_group(radio1)
    radio1.set_active(True)
    switch = Gtk.Switch()
    switch.set_active(True)
    selection.attach(check1, 0, 0, 1, 1)
    selection.attach(check2, 1, 0, 1, 1)
    selection.attach(radio1, 0, 1, 1, 1)
    selection.attach(radio2, 1, 1, 1, 1)
    selection.attach(Gtk.Label(label="Switch", xalign=0), 0, 2, 1, 1)
    selection.attach(switch, 1, 2, 1, 1)
    result.append(frame("Selection controls", selection))
    return result


def inputs_page():
    result = page("Input Controls")
    fields = grid()
    normal = Gtk.Entry()
    normal.set_text("Editable text")
    normal.set_placeholder_text("Placeholder text")
    password = Gtk.PasswordEntry()
    password.set_text("secret")
    search = Gtk.SearchEntry()
    search.set_placeholder_text("Search field")
    combo = Gtk.DropDown.new_from_strings(["First item", "Second item", "Third item"])
    editable = Gtk.Entry()
    editable.set_text("Editable combo replacement")
    spin = Gtk.SpinButton.new_with_range(0, 100, 1)
    spin.set_value(42)
    double_spin = Gtk.SpinButton.new_with_range(0, 10, 0.25)
    double_spin.set_digits(2)
    double_spin.set_value(3.75)
    for index, (label, widget) in enumerate((
        ("Text entry", normal), ("Password entry", password), ("Search entry", search),
        ("Drop-down", combo), ("Editable text / combo", editable),
        ("Spin button", spin), ("Double spin button", double_spin),
    )):
        fields.attach(Gtk.Label(label=label, xalign=0), 0, index, 1, 1)
        fields.attach(widget, 1, index, 1, 1)
    result.append(frame("Text, drop-down and numeric inputs", fields))

    text = Gtk.TextView()
    text.get_buffer().set_text("Multi-line text editor\nSecond line\nThird line")
    text.set_size_request(-1, 110)
    scroll = Gtk.ScrolledWindow()
    scroll.set_min_content_height(120)
    scroll.set_child(text)
    result.append(frame("Multi-line editor", scroll))
    result.append(frame("Calendar", Gtk.Calendar()))
    return result


def ranges_page():
    result = page("Ranges & Progress")
    scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0, 100, 1)
    scale.set_value(65)
    scale.set_draw_value(True)
    result.append(frame("Horizontal slider", scale))

    indicators = grid()
    progress = Gtk.ProgressBar()
    progress.set_fraction(0.68)
    busy = Gtk.ProgressBar()
    busy.set_fraction(0.42)
    level = Gtk.LevelBar.new_for_interval(0, 100)
    level.set_value(72)
    indicators.attach(Gtk.Label(label="Progress", xalign=0), 0, 0, 1, 1)
    indicators.attach(progress, 1, 0, 1, 1)
    indicators.attach(Gtk.Label(label="Busy-style sample", xalign=0), 0, 1, 1, 1)
    indicators.attach(busy, 1, 1, 1, 1)
    indicators.attach(Gtk.Label(label="Level bar", xalign=0), 0, 2, 1, 1)
    indicators.attach(level, 1, 2, 1, 1)
    result.append(frame("Progress indicators", indicators))

    adjustment = Gtk.Adjustment(value=30, lower=0, upper=100, step_increment=1, page_increment=10, page_size=10)
    scrollbar = Gtk.Scrollbar(orientation=Gtk.Orientation.HORIZONTAL, adjustment=adjustment)
    result.append(frame("Scrollbar", scrollbar))
    return result


def containers_page():
    result = page("Containers & Tabs")
    notebook = Gtk.Notebook()
    notebook.append_page(Gtk.Label(label="First tab content"), Gtk.Label(label="First tab"))
    notebook.append_page(Gtk.Label(label="Second tab content"), Gtk.Label(label="Second tab"))
    notebook.append_page(Gtk.Label(label="Disabled tab"), Gtk.Label(label="Disabled"))
    notebook.set_tab_reorderable(notebook.get_nth_page(0), True)
    result.append(frame("Notebook", notebook))

    expander = Gtk.Expander(label="Expand to show additional content")
    expander.set_child(Gtk.Label(label="Expanded content area", height_request=55))
    result.append(frame("Expander", expander))

    paned = Gtk.Paned.new(Gtk.Orientation.HORIZONTAL)
    left = Gtk.Frame(label="Pane one")
    left.set_child(Gtk.Label(label="Left pane", width_request=170, height_request=70))
    right = Gtk.Frame(label="Pane two")
    right.set_child(Gtk.Label(label="Right pane", width_request=170, height_request=70))
    paned.set_start_child(left)
    paned.set_end_child(right)
    result.append(frame("Paned container", paned))
    return result


def list_factory_setup(_factory, item):
    label = Gtk.Label(xalign=0)
    label.set_margin_top(6)
    label.set_margin_bottom(6)
    label.set_margin_start(8)
    label.set_margin_end(8)
    item.set_child(label)


def list_factory_bind(_factory, item):
    item.get_child().set_text(item.get_item().get_string())


def lists_page():
    result = page("Lists & Tables")
    strings = Gtk.StringList.new([
        "Appearance  |  Group", "Colors  |  Group", "Geometry  |  Group",
        "Button shape  |  Enabled", "Focus style  |  Default", "Selection  |  Active",
    ])
    selection = Gtk.SingleSelection.new(strings)
    selection.set_selected(1)
    factory = Gtk.SignalListItemFactory.new()
    factory.connect("setup", list_factory_setup)
    factory.connect("bind", list_factory_bind)
    list_view = Gtk.ListView.new(selection, factory)
    scroll = Gtk.ScrolledWindow()
    scroll.set_min_content_height(190)
    scroll.set_child(list_view)
    result.append(frame("List view / table-like rows", scroll))

    listbox = Gtk.ListBox()
    listbox.set_selection_mode(Gtk.SelectionMode.SINGLE)
    for label in ("Alpha", "Beta", "Gamma", "Delta"):
        listbox.append(Gtk.Label(label=label, xalign=0))
    listbox.select_row(listbox.get_row_at_index(1))
    result.append(frame("List box", listbox))
    return result


def menus_page():
    result = page("Menus & Toolbars")
    toolbar = box()
    for label in ("New", "Open", "Save"):
        toolbar.append(Gtk.Button(label=label))
    separator = Gtk.Separator(orientation=Gtk.Orientation.VERTICAL)
    toolbar.append(separator)
    menu_button = Gtk.MenuButton(label="Options")
    popover = Gtk.Popover()
    popover_box = box(Gtk.Orientation.VERTICAL, 4)
    for label in ("First option", "Second option", "Third option"):
        popover_box.append(Gtk.Button(label=label))
    popover.set_child(popover_box)
    menu_button.set_popover(popover)
    toolbar.append(menu_button)
    result.append(frame("Toolbar replacement (GTK4)", toolbar))

    context = Gtk.MenuButton(label="Open context menu")
    context_popover = Gtk.Popover()
    context_box = box(Gtk.Orientation.VERTICAL, 4)
    for label in ("Cut", "Copy", "Paste"):
        context_box.append(Gtk.Button(label=label))
    context_popover.set_child(context_box)
    context.set_popover(context_popover)
    result.append(frame("Context menu", context))
    result.append(frame("Menu bar", Gtk.Label(label="The application menu bar is visible at the top of the window.")))
    return result


def states_page():
    result = page("Widget States")
    disabled = box()
    button = Gtk.Button(label="Disabled button")
    button.set_sensitive(False)
    entry = Gtk.Entry()
    entry.set_text("Disabled entry")
    entry.set_sensitive(False)
    combo = Gtk.DropDown.new_from_strings(["Disabled drop-down", "Second"])
    combo.set_sensitive(False)
    disabled.append(button)
    disabled.append(entry)
    disabled.append(combo)
    result.append(frame("Disabled controls", disabled))

    focus = Gtk.Entry()
    focus.set_text("Focus target")
    check = Gtk.CheckButton(label="Checked state")
    check.set_active(True)
    listbox = Gtk.ListBox()
    for label in ("Unselected", "Selected row", "Another row"):
        listbox.append(Gtk.Label(label=label, xalign=0))
    listbox.select_row(listbox.get_row_at_index(1))
    result.append(frame("Keyboard focus", focus))
    result.append(frame("Checked state", check))
    result.append(frame("Selected list row", listbox))
    result.append(Gtk.Label(label="Hover over controls and use Tab / Shift+Tab to inspect pointer and keyboard focus states."))
    return result


def show_simple_dialog(window, title, detail):
    dialog = Gtk.Dialog(title=title, transient_for=window, modal=True)
    dialog.add_button("Close", Gtk.ResponseType.CLOSE)
    dialog.get_content_area().append(Gtk.Label(label=detail))
    dialog.connect("response", lambda dialog, _response: dialog.close())
    dialog.present()


def dialogs_page(window):
    result = page("Dialogs")
    buttons = box()
    add_dialog_button(buttons, "Message dialog", lambda *_: show_simple_dialog(
        window, "Message dialog", "GTK4 dialog reference. Inspect its content and response button."))

    file_button = Gtk.Button(label="File chooser")
    file_button.connect("clicked", lambda *_: open_file_dialog(window))
    buttons.append(file_button)

    color_button = Gtk.ColorDialogButton.new(Gtk.ColorDialog.new())
    color_button.set_tooltip_text("GTK4 color dialog button")
    buttons.append(color_button)
    font_button = Gtk.FontDialogButton.new(Gtk.FontDialog.new())
    font_button.set_tooltip_text("GTK4 font dialog button")
    buttons.append(font_button)
    result.append(frame("Dialogs and chooser buttons", buttons))
    result.append(Gtk.Label(label="GTK4 uses asynchronous file dialogs and dedicated color/font dialog buttons."))
    return result


def open_file_dialog(window):
    dialog = Gtk.FileDialog.new()

    def completed(file_dialog, result):
        try:
            selected = file_dialog.open_finish(result)
            print("GTK4 selected file:", selected.get_path())
        except GLib.Error as error:
            if error.code == Gio.IOErrorEnum.CANCELLED:
                return
            print("GTK4 file dialog:", error, file=sys.stderr)

    dialog.open(window, None, completed)


def capture_window(window, path):
    width = window.get_width()
    height = window.get_height()
    paintable = Gtk.WidgetPaintable.new(window)
    snapshot = Gtk.Snapshot.new()
    paintable.snapshot(snapshot, width, height)
    node = snapshot.to_node()
    if node is None:
        raise RuntimeError("GTK4 widget snapshot produced no render node")
    native = window.get_native()
    if native is None:
        raise RuntimeError("GTK4 window has no native surface")
    renderer = native.get_renderer()
    if renderer is None:
        raise RuntimeError("GTK4 window has no GSK renderer")
    viewport = Graphene.Rect()
    viewport.init(0, 0, width, height)
    texture = renderer.render_texture(node, viewport)
    if texture is None or not texture.save_to_png(path):
        raise RuntimeError("GTK4 renderer could not save screenshot: " + path)
    print("GTK4 screenshot:", path)


def main():
    args = parse_args()
    app = Gtk.Application(application_id="org.qtcurve.WidgetGallery.Gtk4")
    capture_status = [0]

    def activate(application):
        css_errors = []
        settings = Gtk.Settings.get_default()
        if settings is not None:
            settings.set_property("gtk-application-prefer-dark-theme", bool(args.dark))
        window = Gtk.ApplicationWindow(application=application)
        window.set_title("QtCurve Widget Gallery - GTK4")
        window.set_default_size(1280, 900)

        if args.css:
            provider = Gtk.CssProvider()
            def on_css_error(_provider, _section, error):
                css_errors.append(str(error))
                print("GTK4 CSS parse error:", error, file=sys.stderr)
            provider.connect("parsing-error", on_css_error)
            try:
                provider.load_from_path(args.css)
                Gtk.StyleContext.add_provider_for_display(Gdk.Display.get_default(), provider,
                                                          Gtk.STYLE_PROVIDER_PRIORITY_USER)
            except GLib.Error as error:
                css_errors.append(str(error))
                print("Could not load GTK4 CSS:", error, file=sys.stderr)

        root = box(Gtk.Orientation.VERTICAL, 0)
        menu_model = Gio.Menu()
        file_menu = Gio.Menu()
        file_menu.append("Quit", "app.quit")
        menu_model.append_submenu("File", file_menu)
        help_menu = Gio.Menu()
        help_menu.append("About Widget Gallery", "app.about")
        menu_model.append_submenu("Help", help_menu)
        menubar = Gtk.PopoverMenuBar.new_from_model(menu_model)
        root.append(menubar)

        quit_action = Gio.SimpleAction.new("quit", None)
        quit_action.connect("activate", lambda *_: window.close())
        application.add_action(quit_action)
        about_action = Gio.SimpleAction.new("about", None)
        about_action.connect("activate", lambda *_: show_simple_dialog(
            window, "QtCurve Widget Gallery", "GTK4 frontend for QtCurve Unified visual testing."))
        application.add_action(about_action)

        toolbar = box()
        for label in ("New", "Open", "Save"):
            toolbar.append(Gtk.Button(label=label))
        root.append(toolbar)

        body = box(Gtk.Orientation.HORIZONTAL, 10)
        sidebar = Gtk.StackSidebar()
        stack = Gtk.Stack()
        stack.set_transition_type(Gtk.StackTransitionType.NONE)
        stack.set_hexpand(True)
        stack.set_vexpand(True)
        sidebar.set_stack(stack)
        sidebar.set_size_request(205, -1)
        builders = {
            "buttons": buttons_page, "inputs": inputs_page, "ranges": ranges_page,
            "containers": containers_page, "lists": lists_page, "menus": menus_page,
            "states": states_page, "dialogs": lambda: dialogs_page(window),
        }
        for slug, title in PAGES:
            scrolled = Gtk.ScrolledWindow()
            scrolled.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC)
            scrolled.set_child(builders[slug]())
            stack.add_titled(scrolled, slug, title)
        stack.set_visible_child_name(args.page)
        body.append(sidebar)
        body.append(stack)
        body.set_margin_top(10)
        body.set_margin_bottom(10)
        body.set_margin_start(10)
        body.set_margin_end(10)
        root.append(body)

        status = Gtk.Label(label="GTK4 | QtCurve Unified visual reference | 1280 x 900", xalign=0)
        status.set_margin_start(10)
        status.set_margin_end(10)
        status.set_margin_top(6)
        status.set_margin_bottom(6)
        root.append(Gtk.Separator(orientation=Gtk.Orientation.HORIZONTAL))
        root.append(status)
        window.set_child(root)
        window.present()

        if args.screenshot:
            def capture():
                try:
                    if css_errors:
                        raise RuntimeError("GTK4 stylesheet contains parsing errors; screenshot refused")
                    capture_window(window, args.screenshot)
                except Exception as error:
                    capture_status[0] = 1
                    print("GTK4 screenshot failed:", error, file=sys.stderr)
                application.quit()
                return GLib.SOURCE_REMOVE
            GLib.timeout_add(1600, capture)

    app.connect("activate", activate)
    result = app.run([])
    return result or capture_status[0]


if __name__ == "__main__":
    sys.exit(main())
