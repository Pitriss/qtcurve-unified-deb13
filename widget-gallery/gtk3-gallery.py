#!/usr/bin/env python3
"""GTK 3 frontend for the QtCurve Unified widget gallery."""
import argparse
import os
import sys

import gi
gi.require_version("Gdk", "3.0")
gi.require_version("Gtk", "3.0")
from gi.repository import Gdk, GLib, Gtk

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
    parser = argparse.ArgumentParser(description="QtCurve Unified GTK3 widget gallery")
    parser.add_argument("--page", choices=[name for name, _ in PAGES], default="buttons")
    parser.add_argument("--css", help="Load this GTK3 stylesheet into this process only")
    parser.add_argument("--screenshot", help="Capture the window to a PNG and exit")
    parser.add_argument("--dark", action="store_true", help="Prefer the GTK dark theme variant")
    return parser.parse_args()


def box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10):
    return Gtk.Box(orientation=orientation, spacing=spacing)


def frame(title, child):
    result = Gtk.Frame(label=title)
    result.set_shadow_type(Gtk.ShadowType.IN)
    result.set_margin_bottom(2)
    result.add(child)
    return result


def page(title):
    result = box(Gtk.Orientation.VERTICAL, 14)
    result.set_border_width(14)
    heading = Gtk.Label()
    heading.set_markup("<span size='x-large' weight='bold'>" + GLib.markup_escape_text(title) + "</span>")
    heading.set_halign(Gtk.Align.START)
    result.pack_start(heading, False, False, 2)
    return result


def grid():
    result = Gtk.Grid(column_spacing=12, row_spacing=10)
    result.set_border_width(10)
    return result


def add_dialog_button(container, label, callback):
    button = Gtk.Button(label=label)
    button.connect("clicked", callback)
    container.pack_start(button, False, False, 0)
    return button


def buttons_page(default_button_holder):
    result = page("Buttons & Selection")
    buttons = box()
    buttons.pack_start(Gtk.Button(label="Push button"), False, False, 0)
    default = Gtk.Button(label="Default button")
    default.set_can_default(True)
    default_button_holder.append(default)
    buttons.pack_start(default, False, False, 0)
    flat = Gtk.Button(label="Flat button")
    flat.set_relief(Gtk.ReliefStyle.NONE)
    buttons.pack_start(flat, False, False, 0)
    toggle = Gtk.ToggleButton(label="Checkable")
    toggle.set_active(True)
    buttons.pack_start(toggle, False, False, 0)
    link = Gtk.LinkButton.new_with_label("https://example.invalid/", "Link button")
    buttons.pack_start(link, False, False, 0)
    result.pack_start(frame("Push buttons", buttons), False, False, 0)

    selection = grid()
    check1 = Gtk.CheckButton(label="Unchecked checkbox")
    check2 = Gtk.CheckButton(label="Checked checkbox")
    check2.set_active(True)
    radio1 = Gtk.RadioButton.new_with_label_from_widget(None, "Radio option A")
    radio2 = Gtk.RadioButton.new_with_label_from_widget(radio1, "Radio option B")
    radio1.set_active(True)
    switch = Gtk.Switch()
    switch.set_active(True)
    selection.attach(check1, 0, 0, 1, 1)
    selection.attach(check2, 1, 0, 1, 1)
    selection.attach(radio1, 0, 1, 1, 1)
    selection.attach(radio2, 1, 1, 1, 1)
    selection.attach(Gtk.Label(label="Switch", xalign=0), 0, 2, 1, 1)
    selection.attach(switch, 1, 2, 1, 1)
    result.pack_start(frame("Selection controls", selection), False, False, 0)
    return result


def inputs_page():
    result = page("Input Controls")
    fields = grid()
    normal = Gtk.Entry()
    normal.set_text("Editable text")
    normal.set_placeholder_text("Placeholder text")
    password = Gtk.Entry()
    password.set_text("secret")
    password.set_visibility(False)
    search = Gtk.SearchEntry()
    search.set_placeholder_text("Search field")
    combo = Gtk.ComboBoxText()
    for item in ("First item", "Second item", "Third item"):
        combo.append_text(item)
    combo.set_active(0)
    editable = Gtk.ComboBoxText.new_with_entry()
    editable.append_text("Editable one")
    editable.append_text("Editable two")
    editable.set_active(0)
    spin = Gtk.SpinButton.new_with_range(0, 100, 1)
    spin.set_value(42)
    double_spin = Gtk.SpinButton.new_with_range(0, 10, 0.25)
    double_spin.set_digits(2)
    double_spin.set_value(3.75)
    color_button = Gtk.ColorButton()
    font_button = Gtk.FontButton()
    for index, (label, widget) in enumerate((
        ("Text entry", normal), ("Password entry", password), ("Search entry", search),
        ("Combo box", combo), ("Editable combo", editable), ("Spin button", spin),
        ("Double spin button", double_spin),
        ("Color button", color_button),
        ("Font button", font_button),
    )):
        fields.attach(Gtk.Label(label=label, xalign=0), 0, index, 1, 1)
        fields.attach(widget, 1, index, 1, 1)
    result.pack_start(frame("Text, combo and numeric inputs", fields), False, False, 0)

    text = Gtk.TextView()
    text.get_buffer().set_text("Multi-line text editor\nSecond line\nThird line")
    text.set_size_request(-1, 110)
    scroll = Gtk.ScrolledWindow()
    scroll.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC)
    scroll.add(text)
    result.pack_start(frame("Multi-line editor", scroll), False, False, 0)
    calendar = Gtk.Calendar()
    result.pack_start(frame("Calendar", calendar), False, False, 0)
    return result


def ranges_page():
    result = page("Ranges & Progress")
    scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0, 100, 1)
    scale.set_value(65)
    scale.set_draw_value(True)
    result.pack_start(frame("Horizontal slider", scale), False, False, 0)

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
    result.pack_start(frame("Progress indicators", indicators), False, False, 0)

    adjustment = Gtk.Adjustment(value=30, lower=0, upper=100, step_increment=1, page_increment=10, page_size=10)
    scrollbar = Gtk.Scrollbar(orientation=Gtk.Orientation.HORIZONTAL, adjustment=adjustment)
    result.pack_start(frame("Scrollbar", scrollbar), False, False, 0)
    return result


def containers_page():
    result = page("Containers & Tabs")
    notebook = Gtk.Notebook()
    notebook.append_page(Gtk.Label(label="First tab content"), Gtk.Label(label="First tab"))
    notebook.append_page(Gtk.Label(label="Second tab content"), Gtk.Label(label="Second tab"))
    notebook.append_page(Gtk.Label(label="Disabled tab"), Gtk.Label(label="Disabled"))
    notebook.set_tab_reorderable(notebook.get_nth_page(0), True)
    result.pack_start(frame("Notebook", notebook), False, False, 0)

    expander = Gtk.Expander(label="Expand to show additional content")
    expander.add(Gtk.Label(label="Expanded content area", height_request=55))
    result.pack_start(frame("Expander", expander), False, False, 0)

    paned = Gtk.Paned.new(Gtk.Orientation.HORIZONTAL)
    left = Gtk.Frame(label="Pane one")
    left.add(Gtk.Label(label="Left pane", width_request=170, height_request=70))
    right = Gtk.Frame(label="Pane two")
    right.add(Gtk.Label(label="Right pane", width_request=170, height_request=70))
    paned.pack1(left, True, False)
    paned.pack2(right, True, False)
    result.pack_start(frame("Paned container", paned), False, False, 0)
    return result


def lists_page():
    result = page("Lists & Tables")
    store = Gtk.ListStore(str, str)
    for name, state in (("Appearance", "Group"), ("Colors", "Group"), ("Geometry", "Group"),
                        ("Button shape", "Enabled"), ("Focus style", "Default"), ("Selection", "Active")):
        store.append((name, state))
    tree = Gtk.TreeView(model=store)
    for index, title in enumerate(("Item", "State")):
        renderer = Gtk.CellRendererText()
        column = Gtk.TreeViewColumn(title, renderer, text=index)
        column.set_resizable(True)
        tree.append_column(column)
    tree.get_selection().select_path("1")
    tree.set_headers_visible(True)
    scroll = Gtk.ScrolledWindow()
    scroll.set_min_content_height(180)
    scroll.add(tree)
    result.pack_start(frame("Tree view", scroll), False, False, 0)

    listbox = Gtk.ListBox()
    listbox.set_selection_mode(Gtk.SelectionMode.SINGLE)
    for label in ("Alpha", "Beta", "Gamma", "Delta"):
        listbox.add(Gtk.Label(label=label, xalign=0))
    listbox.select_row(listbox.get_row_at_index(1))
    result.pack_start(frame("List box", listbox), False, False, 0)
    return result


def menus_page():
    result = page("Menus & Toolbars")
    toolbar = Gtk.Toolbar()
    toolbar.set_style(Gtk.ToolbarStyle.BOTH_HORIZ)
    for label in ("New", "Open", "Save"):
        item = Gtk.ToolButton.new(None, label)
        toolbar.insert(item, -1)
    toolbar.insert(Gtk.SeparatorToolItem(), -1)
    menu_button = Gtk.MenuButton(label="Options")
    menu = Gtk.Menu()
    for label in ("First option", "Second option", "Third option"):
        menu.append(Gtk.MenuItem.new_with_label(label))
    menu.show_all()
    menu_button.set_popup(menu)
    toolbar_item = Gtk.ToolItem()
    toolbar_item.add(menu_button)
    toolbar.insert(toolbar_item, -1)
    result.pack_start(frame("Toolbar", toolbar), False, False, 0)

    context = Gtk.MenuButton(label="Open context menu")
    popup = Gtk.Menu()
    for label in ("Cut", "Copy", "Paste"):
        popup.append(Gtk.MenuItem.new_with_label(label))
    popup.show_all()
    context.set_popup(popup)
    result.pack_start(frame("Context menu", context), False, False, 0)
    result.pack_start(frame("Menu bar", Gtk.Label(label="The application menu bar is visible at the top of the window.")), False, False, 0)
    return result


def states_page():
    result = page("Widget States")
    disabled = box()
    button = Gtk.Button(label="Disabled button")
    button.set_sensitive(False)
    entry = Gtk.Entry()
    entry.set_text("Disabled entry")
    entry.set_sensitive(False)
    combo = Gtk.ComboBoxText()
    combo.append_text("Disabled combo")
    combo.set_active(0)
    combo.set_sensitive(False)
    for widget in (button, entry, combo):
        disabled.pack_start(widget, True, True, 0)
    result.pack_start(frame("Disabled controls", disabled), False, False, 0)

    focus = Gtk.Entry()
    focus.set_text("Focus target")
    focus.set_can_focus(True)
    check = Gtk.CheckButton(label="Checked state")
    check.set_active(True)
    listbox = Gtk.ListBox()
    for label in ("Unselected", "Selected row", "Another row"):
        listbox.add(Gtk.Label(label=label, xalign=0))
    listbox.select_row(listbox.get_row_at_index(1))
    result.pack_start(frame("Keyboard focus", focus), False, False, 0)
    result.pack_start(frame("Checked and selected", box()), False, False, 0)
    result.get_children()[-1].get_child().pack_start(check, False, False, 8)
    result.pack_start(frame("Selected list row", listbox), False, False, 0)
    result.pack_start(Gtk.Label(label="Hover over controls and use Tab / Shift+Tab to inspect pointer and keyboard focus states."), False, False, 0)
    return result


def dialogs_page(window):
    result = page("Dialogs")
    buttons = box()

    def message(_button):
        dialog = Gtk.MessageDialog(transient_for=window, flags=Gtk.DialogFlags.MODAL,
                                   message_type=Gtk.MessageType.INFO, buttons=Gtk.ButtonsType.OK,
                                   text="Reference message dialog")
        dialog.format_secondary_text("Inspect the message area, icon, default button and frame.")
        dialog.run()
        dialog.destroy()

    def file_chooser(_button):
        dialog = Gtk.FileChooserDialog(title="Choose a file", parent=window,
                                       action=Gtk.FileChooserAction.OPEN,
                                       buttons=("Cancel", Gtk.ResponseType.CANCEL,
                                                "Open", Gtk.ResponseType.ACCEPT))
        dialog.run()
        dialog.destroy()

    def color_chooser(_button):
        dialog = Gtk.ColorChooserDialog(title="Choose a color", parent=window)
        dialog.run()
        dialog.destroy()

    def font_chooser(_button):
        dialog = Gtk.FontChooserDialog(title="Choose a font", parent=window)
        dialog.run()
        dialog.destroy()

    for label, callback in (("Message dialog", message), ("File chooser", file_chooser),
                            ("Color chooser", color_chooser), ("Font chooser", font_chooser)):
        add_dialog_button(buttons, label, callback)
    result.pack_start(frame("Dialogs", buttons), False, False, 0)
    result.pack_start(Gtk.Label(label="Open each dialog to compare its frame, buttons, fields, selection and default-action rendering."), False, False, 0)
    return result


def main():
    args = parse_args()
    app = Gtk.Application(application_id="org.qtcurve.WidgetGallery.Gtk3")
    capture_status = [0]

    def activate(application):
        css_errors = []
        settings = Gtk.Settings.get_default()
        if settings is not None:
            settings.set_property("gtk-application-prefer-dark-theme", bool(args.dark))
        window = Gtk.ApplicationWindow(application=application)
        window.set_title("QtCurve Widget Gallery - GTK3")
        window.set_default_size(1280, 900)

        if args.css:
            provider = Gtk.CssProvider()
            def on_css_error(_provider, _section, error):
                css_errors.append(str(error))
                print("GTK3 CSS parse error:", error, file=sys.stderr)
            provider.connect("parsing-error", on_css_error)
            try:
                provider.load_from_path(args.css)
                Gtk.StyleContext.add_provider_for_screen(Gdk.Screen.get_default(), provider,
                                                         Gtk.STYLE_PROVIDER_PRIORITY_USER)
            except GLib.Error as error:
                css_errors.append(str(error))
                print("Could not load GTK3 CSS:", error, file=sys.stderr)

        root = box(Gtk.Orientation.VERTICAL, 0)
        menubar = Gtk.MenuBar()
        file_item = Gtk.MenuItem.new_with_label("File")
        file_menu = Gtk.Menu()
        quit_item = Gtk.MenuItem.new_with_label("Quit")
        quit_item.connect("activate", lambda *_: window.close())
        file_menu.append(quit_item)
        file_item.set_submenu(file_menu)
        menubar.append(file_item)
        help_item = Gtk.MenuItem.new_with_label("Help")
        help_menu = Gtk.Menu()
        about_item = Gtk.MenuItem.new_with_label("About Widget Gallery")
        about_item.connect("activate", lambda *_: message_about(window))
        help_menu.append(about_item)
        help_item.set_submenu(help_menu)
        menubar.append(help_item)
        root.pack_start(menubar, False, False, 0)

        toolbar = Gtk.Toolbar()
        toolbar.set_style(Gtk.ToolbarStyle.BOTH_HORIZ)
        for label in ("New", "Open", "Save"):
            toolbar.insert(Gtk.ToolButton.new(None, label), -1)
        root.pack_start(toolbar, False, False, 0)

        body = box(Gtk.Orientation.HORIZONTAL, 10)
        sidebar = Gtk.StackSidebar()
        stack = Gtk.Stack()
        stack.set_transition_type(Gtk.StackTransitionType.NONE)
        stack.set_hexpand(True)
        stack.set_vexpand(True)
        sidebar.set_stack(stack)
        sidebar.set_size_request(205, -1)
        default_button_holder = []
        builders = {
            "buttons": lambda: buttons_page(default_button_holder), "inputs": inputs_page, "ranges": ranges_page,
            "containers": containers_page, "lists": lists_page, "menus": menus_page,
            "states": states_page, "dialogs": lambda: dialogs_page(window),
        }
        for slug, title in PAGES:
            scrolled = Gtk.ScrolledWindow()
            scrolled.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC)
            scrolled.add(builders[slug]())
            stack.add_titled(scrolled, slug, title)
        stack.set_visible_child_name(args.page)
        body.pack_start(sidebar, False, False, 0)
        body.pack_start(stack, True, True, 0)
        body.set_border_width(10)
        root.pack_start(body, True, True, 0)
        status = Gtk.Statusbar()
        status.push(status.get_context_id("gallery"), "GTK3 | QtCurve Unified visual reference | 1280 x 900")
        root.pack_start(status, False, False, 0)
        window.add(root)
        window.show_all()
        if default_button_holder and args.page == "buttons":
            default_button_holder[0].grab_default()

        if args.screenshot:
            def capture():
                try:
                    if css_errors:
                        raise RuntimeError("GTK3 stylesheet contains parsing errors; screenshot refused")
                    gdk_window = window.get_window()
                    if gdk_window is None:
                        raise RuntimeError("GTK3 window has no native GDK window")
                    allocation = window.get_allocation()
                    pixbuf = Gdk.pixbuf_get_from_window(gdk_window, 0, 0,
                                                        allocation.width, allocation.height)
                    if pixbuf is None:
                        raise RuntimeError("GTK3 screenshot capture returned no image")
                    if not pixbuf.savev(args.screenshot, "png", [], []):
                        raise RuntimeError("GTK3 screenshot could not be written")
                    print("GTK3 screenshot:", args.screenshot)
                except Exception as error:
                    capture_status[0] = 1
                    print("GTK3 screenshot failed:", error, file=sys.stderr)
                application.quit()
                return GLib.SOURCE_REMOVE
            GLib.timeout_add(1400, capture)

    app.connect("activate", activate)
    result = app.run([])
    return result or capture_status[0]


def message_about(window):
    dialog = Gtk.MessageDialog(transient_for=window, flags=Gtk.DialogFlags.MODAL,
                               message_type=Gtk.MessageType.INFO, buttons=Gtk.ButtonsType.CLOSE,
                               text="QtCurve Widget Gallery")
    dialog.format_secondary_text("GTK3 frontend for QtCurve Unified visual testing.")
    dialog.run()
    dialog.destroy()


if __name__ == "__main__":
    sys.exit(main())
