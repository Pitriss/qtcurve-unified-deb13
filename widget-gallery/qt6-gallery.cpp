#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QColorDialog>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QColor>
#include <QCommandLinkButton>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDial>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFont>
#include <QFontDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QKeySequence>
#include <QDebug>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMainWindow>
#include <QPair>
#include <QPalette>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <initializer_list>
#include <QStyle>
#include <QStyleFactory>

namespace {

QGroupBox *section(const QString &title, QWidget *contents)
{
    auto *group = new QGroupBox(title);
    auto *layout = new QVBoxLayout(group);
    layout->addWidget(contents);
    return group;
}

QWidget *row(std::initializer_list<QWidget *> widgets)
{
    auto *container = new QWidget;
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    for (QWidget *widget : widgets)
        layout->addWidget(widget);
    layout->addStretch(1);
    return container;
}

QWidget *form(const QList<QPair<QString, QWidget *>> &fields)
{
    auto *container = new QWidget;
    auto *layout = new QFormLayout(container);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (const auto &field : fields)
        layout->addRow(field.first, field.second);
    return container;
}

class GalleryWindow final : public QMainWindow
{
public:
    explicit GalleryWindow(const QString &initialPage)
    {
        setWindowTitle(QStringLiteral("QtCurve Widget Gallery - Qt6"));
        resize(1280, 900);
        setMinimumSize(1000, 700);
        buildMenus();
        buildToolbar();

        auto *central = new QWidget;
        auto *layout = new QHBoxLayout(central);
        layout->setContentsMargins(10, 10, 10, 10);
        layout->setSpacing(12);

        navigation_ = new QListWidget;
        navigation_->setObjectName(QStringLiteral("galleryNavigation"));
        navigation_->setFixedWidth(205);
        navigation_->setSpacing(2);
        stack_ = new QStackedWidget;
        stack_->setObjectName(QStringLiteral("galleryPages"));
        layout->addWidget(navigation_);
        layout->addWidget(stack_, 1);
        setCentralWidget(central);

        addPage(QStringLiteral("buttons"), QStringLiteral("Buttons & Selection"), buttonsPage());
        addPage(QStringLiteral("inputs"), QStringLiteral("Input Controls"), inputsPage());
        addPage(QStringLiteral("ranges"), QStringLiteral("Ranges & Progress"), rangesPage());
        addPage(QStringLiteral("containers"), QStringLiteral("Containers & Tabs"), containersPage());
        addPage(QStringLiteral("lists"), QStringLiteral("Lists & Tables"), listsPage());
        addPage(QStringLiteral("menus"), QStringLiteral("Menus & Toolbars"), menusPage());
        addPage(QStringLiteral("states"), QStringLiteral("Widget States"), statesPage());
        addPage(QStringLiteral("dialogs"), QStringLiteral("Dialogs"), dialogsPage());

        connect(navigation_, &QListWidget::currentRowChanged,
                stack_, &QStackedWidget::setCurrentIndex);
        const int requested = pageIndex(initialPage);
        navigation_->setCurrentRow(requested >= 0 ? requested : 0);
        statusBar()->showMessage(QStringLiteral("QtCurve Widget Gallery | Fixed reference size: 1280 x 900"));
    }

    bool capture(const QString &path)
    {
        const bool ok = grab().save(path, "PNG");
        statusBar()->showMessage(ok ? QStringLiteral("Screenshot saved: %1").arg(path)
                                    : QStringLiteral("Screenshot failed: %1").arg(path));
        if (!ok)
            qWarning("Could not save gallery screenshot: %s", qPrintable(path));
        return ok;
    }

private:
    void buildMenus()
    {
        auto *file = menuBar()->addMenu(QStringLiteral("&File"));
        auto *quit = file->addAction(QStringLiteral("Quit"));
        quit->setShortcut(QKeySequence::Quit);
        connect(quit, &QAction::triggered, this, &QWidget::close);

        auto *view = menuBar()->addMenu(QStringLiteral("&View"));
        auto *first = view->addAction(QStringLiteral("Buttons & Selection"));
        connect(first, &QAction::triggered, this, [this] { navigation_->setCurrentRow(0); });
        auto *last = view->addAction(QStringLiteral("Widget States"));
        connect(last, &QAction::triggered, this, [this] { navigation_->setCurrentRow(6); });

        auto *help = menuBar()->addMenu(QStringLiteral("&Help"));
        auto *about = help->addAction(QStringLiteral("About Widget Gallery"));
        connect(about, &QAction::triggered, this, [this] {
            QMessageBox::about(this, QStringLiteral("QtCurve Widget Gallery"),
                               QStringLiteral("QtCurve Unified visual reference application\nQt6 Widgets frontend"));
        });
    }

    void buildToolbar()
    {
        auto *toolbar = addToolBar(QStringLiteral("Gallery toolbar"));
        toolbar->setMovable(false);
        toolbar->addAction(QStringLiteral("New"), this, [this] {
            QMessageBox::information(this, QStringLiteral("Toolbar action"), QStringLiteral("New action activated."));
        });
        toolbar->addAction(QStringLiteral("Open"), this, [this] {
            QFileDialog::getOpenFileName(this, QStringLiteral("Open test file"));
        });
        toolbar->addSeparator();
        auto *menuButton = new QToolButton;
        menuButton->setText(QStringLiteral("Options"));
        menuButton->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(menuButton);
        menu->addAction(QStringLiteral("First option"));
        menu->addAction(QStringLiteral("Second option"));
        menuButton->setMenu(menu);
        toolbar->addWidget(menuButton);
    }

    int pageIndex(const QString &name) const
    {
        for (int i = 0; i < navigation_->count(); ++i) {
            if (navigation_->item(i)->data(Qt::UserRole).toString() == name)
                return i;
        }
        return -1;
    }

    void addPage(const QString &slug, const QString &title, QWidget *contents)
    {
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(12, 12, 18, 18);
        layout->setSpacing(14);
        auto *heading = new QLabel(title);
        QFont headingFont = heading->font();
        headingFont.setPointSize(16);
        headingFont.setBold(true);
        heading->setFont(headingFont);
        layout->addWidget(heading);
        layout->addWidget(contents);
        layout->addStretch(1);
        scroll->setWidget(page);
        auto *item = new QListWidgetItem(title, navigation_);
        item->setData(Qt::UserRole, slug);
        stack_->addWidget(scroll);
    }

    QWidget *buttonsPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        layout->addWidget(section(QStringLiteral("Push buttons"), row({
            new QPushButton(QStringLiteral("Push button")),
            [] { auto *w = new QPushButton(QStringLiteral("Default button")); w->setDefault(true); return w; }(),
            [] { auto *w = new QPushButton(QStringLiteral("Flat button")); w->setFlat(true); return w; }(),
            [] { auto *w = new QPushButton(QStringLiteral("Checkable")); w->setCheckable(true); return w; }()
        })));
        auto *tool = new QToolButton;
        tool->setText(QStringLiteral("Tool button"));
        tool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tool->setIcon(style()->standardIcon(QStyle::SP_FileDialogNewFolder));
        auto *command = new QCommandLinkButton(QStringLiteral("Command link"), QStringLiteral("Secondary descriptive text"));
        layout->addWidget(section(QStringLiteral("Tool and command buttons"), row({tool, command})));

        auto *selection = new QWidget;
        auto *selectionLayout = new QGridLayout(selection);
        auto *check1 = new QCheckBox(QStringLiteral("Unchecked checkbox"));
        auto *check2 = new QCheckBox(QStringLiteral("Checked checkbox"));
        check2->setChecked(true);
        auto *radio1 = new QRadioButton(QStringLiteral("Radio option A"));
        auto *radio2 = new QRadioButton(QStringLiteral("Radio option B"));
        radio1->setChecked(true);
        selectionLayout->addWidget(check1, 0, 0);
        selectionLayout->addWidget(check2, 0, 1);
        selectionLayout->addWidget(radio1, 1, 0);
        selectionLayout->addWidget(radio2, 1, 1);
        layout->addWidget(section(QStringLiteral("Selection controls"), selection));
        return page;
    }

    QWidget *inputsPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *normal = new QLineEdit(QStringLiteral("Editable text"));
        normal->setPlaceholderText(QStringLiteral("Placeholder text"));
        auto *password = new QLineEdit(QStringLiteral("secret"));
        password->setEchoMode(QLineEdit::Password);
        auto *search = new QLineEdit;
        search->setPlaceholderText(QStringLiteral("Search field"));
        search->addAction(style()->standardIcon(QStyle::SP_FileDialogContentsView), QLineEdit::LeadingPosition);
        auto *combo = new QComboBox;
        combo->addItems({QStringLiteral("First item"), QStringLiteral("Second item"), QStringLiteral("Third item")});
        auto *editable = new QComboBox;
        editable->setEditable(true);
        editable->addItems({QStringLiteral("Editable one"), QStringLiteral("Editable two")});
        auto *spin = new QSpinBox;
        spin->setRange(0, 100);
        spin->setValue(42);
        auto *doubleSpin = new QDoubleSpinBox;
        doubleSpin->setRange(0.0, 10.0);
        doubleSpin->setSingleStep(0.25);
        doubleSpin->setValue(3.75);
        auto *date = new QDateEdit(QDate::currentDate());
        date->setCalendarPopup(true);
        auto *calendar = new QCalendarWidget;
        calendar->setGridVisible(true);
        layout->addWidget(section(QStringLiteral("Text and search inputs"), form({
            {QStringLiteral("Text entry"), normal},
            {QStringLiteral("Password entry"), password},
            {QStringLiteral("Search entry"), search}
        })));
        layout->addWidget(section(QStringLiteral("Combo boxes and numeric inputs"), form({
            {QStringLiteral("Combo box"), combo},
            {QStringLiteral("Editable combo"), editable},
            {QStringLiteral("Spin box"), spin},
            {QStringLiteral("Double spin box"), doubleSpin},
            {QStringLiteral("Date edit"), date}
        })));
        layout->addWidget(section(QStringLiteral("Calendar"), calendar));
        auto *text = new QTextEdit;
        text->setPlainText(QStringLiteral("Multi-line text editor\nSecond line\nThird line"));
        text->setMinimumHeight(100);
        layout->addWidget(section(QStringLiteral("Multi-line editor"), text));
        return page;
    }

    QWidget *rangesPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *horizontal = new QSlider(Qt::Horizontal);
        horizontal->setRange(0, 100);
        horizontal->setValue(65);
        auto *vertical = new QSlider(Qt::Vertical);
        vertical->setRange(0, 100);
        vertical->setValue(35);
        vertical->setMinimumHeight(130);
        auto *progress = new QProgressBar;
        progress->setRange(0, 100);
        progress->setValue(68);
        auto *busy = new QProgressBar;
        busy->setRange(0, 0);
        auto *scroll = new QScrollBar(Qt::Horizontal);
        scroll->setRange(0, 100);
        scroll->setValue(30);
        auto *dial = new QDial;
        dial->setRange(0, 100);
        dial->setValue(72);
        auto *ranges = new QWidget;
        auto *rangeLayout = new QHBoxLayout(ranges);
        rangeLayout->addWidget(vertical);
        rangeLayout->addWidget(dial);
        rangeLayout->addStretch(1);
        layout->addWidget(section(QStringLiteral("Sliders"), horizontal));
        layout->addWidget(section(QStringLiteral("Progress indicators"), form({
            {QStringLiteral("Determinate"), progress},
            {QStringLiteral("Busy / indeterminate"), busy}
        })));
        layout->addWidget(section(QStringLiteral("Scrollbar"), scroll));
        layout->addWidget(section(QStringLiteral("Vertical slider and dial"), ranges));
        return page;
    }

    QWidget *containersPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *tabs = new QTabWidget;
        tabs->addTab(new QLabel(QStringLiteral("First tab content")), QStringLiteral("First tab"));
        tabs->addTab(new QLabel(QStringLiteral("Second tab content")), QStringLiteral("Second tab"));
        tabs->addTab(new QLabel(QStringLiteral("Disabled tab")), QStringLiteral("Disabled"));
        tabs->setTabEnabled(2, false);
        auto *toolbox = new QToolBox;
        toolbox->addItem(new QLabel(QStringLiteral("Toolbox page one")), QStringLiteral("Page one"));
        toolbox->addItem(new QLabel(QStringLiteral("Toolbox page two")), QStringLiteral("Page two"));
        auto *expander = new QGroupBox(QStringLiteral("Collapsible group"));
        auto *expanderLayout = new QVBoxLayout(expander);
        auto *toggle = new QCheckBox(QStringLiteral("Show optional content"));
        auto *optional = new QLabel(QStringLiteral("Expanded content area"));
        optional->setMinimumHeight(42);
        optional->setFrameShape(QFrame::StyledPanel);
        expanderLayout->addWidget(toggle);
        expanderLayout->addWidget(optional);
        connect(toggle, &QCheckBox::toggled, optional, &QWidget::setVisible);
        optional->setVisible(false);
        auto *splitter = new QSplitter;
        splitter->addWidget(new QListWidget);
        splitter->addWidget(new QTextEdit(QStringLiteral("Splitter pane")));
        layout->addWidget(section(QStringLiteral("Notebook / tabs"), tabs));
        layout->addWidget(section(QStringLiteral("Toolbox"), toolbox));
        layout->addWidget(section(QStringLiteral("Group and collapsible content"), expander));
        layout->addWidget(section(QStringLiteral("Splitter"), splitter));
        return page;
    }

    QWidget *listsPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *list = new QListWidget;
        list->addItems({QStringLiteral("Alpha"), QStringLiteral("Beta"), QStringLiteral("Gamma"), QStringLiteral("Delta")});
        list->setCurrentRow(1);
        auto *tree = new QTreeWidget;
        tree->setColumnCount(2);
        tree->setHeaderLabels({QStringLiteral("Item"), QStringLiteral("State")});
        for (const QString &name : {QStringLiteral("Appearance"), QStringLiteral("Colors"), QStringLiteral("Geometry")}) {
            auto *parent = new QTreeWidgetItem(tree, {name, QStringLiteral("Group")});
            new QTreeWidgetItem(parent, {name + QStringLiteral(" option A"), QStringLiteral("Enabled")});
            new QTreeWidgetItem(parent, {name + QStringLiteral(" option B"), QStringLiteral("Default")});
            parent->setExpanded(true);
        }
        auto *table = new QTableWidget(4, 3);
        table->setHorizontalHeaderLabels({QStringLiteral("Widget"), QStringLiteral("Toolkit"), QStringLiteral("State")});
        const QStringList values = {QStringLiteral("Button"), QStringLiteral("Qt6"), QStringLiteral("Enabled"),
                                    QStringLiteral("Entry"), QStringLiteral("GTK"), QStringLiteral("Focused"),
                                    QStringLiteral("Slider"), QStringLiteral("Qt6"), QStringLiteral("Active"),
                                    QStringLiteral("Tree"), QStringLiteral("GTK"), QStringLiteral("Selected")};
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 3; ++col)
                table->setItem(row, col, new QTableWidgetItem(values.at(row * 3 + col)));
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        layout->addWidget(section(QStringLiteral("List"), list));
        layout->addWidget(section(QStringLiteral("Tree"), tree));
        layout->addWidget(section(QStringLiteral("Table"), table));
        return page;
    }

    QWidget *menusPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *toolbar = new QToolBar;
        toolbar->addAction(QStringLiteral("Action one"));
        toolbar->addAction(QStringLiteral("Action two"));
        toolbar->addSeparator();
        auto *menuButton = new QToolButton;
        menuButton->setText(QStringLiteral("Split menu"));
        menuButton->setPopupMode(QToolButton::MenuButtonPopup);
        auto *menu = new QMenu(menuButton);
        menu->addAction(QStringLiteral("Menu item one"));
        menu->addAction(QStringLiteral("Menu item two"));
        menuButton->setMenu(menu);
        toolbar->addWidget(menuButton);
        auto *context = new QPushButton(QStringLiteral("Right-click for context menu"));
        context->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(context, &QWidget::customContextMenuRequested, context, [context](const QPoint &pos) {
            QMenu menu(context);
            menu.addAction(QStringLiteral("Cut"));
            menu.addAction(QStringLiteral("Copy"));
            menu.addAction(QStringLiteral("Paste"));
            menu.exec(context->mapToGlobal(pos));
        });
        layout->addWidget(section(QStringLiteral("Toolbar"), toolbar));
        layout->addWidget(section(QStringLiteral("Context menu"), context));
        layout->addWidget(section(QStringLiteral("Menu bar"), new QLabel(QStringLiteral("The application menu bar is visible at the top of the window."))));
        return page;
    }

    QWidget *statesPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *disabled = new QWidget;
        auto *disabledLayout = new QHBoxLayout(disabled);
        auto *button = new QPushButton(QStringLiteral("Disabled button"));
        button->setEnabled(false);
        auto *entry = new QLineEdit(QStringLiteral("Disabled entry"));
        entry->setEnabled(false);
        auto *combo = new QComboBox;
        combo->addItems({QStringLiteral("Disabled combo"), QStringLiteral("Second")});
        combo->setEnabled(false);
        disabledLayout->addWidget(button);
        disabledLayout->addWidget(entry);
        disabledLayout->addWidget(combo);
        auto *focus = new QLineEdit(QStringLiteral("Focus target"));
        focus->setFocusPolicy(Qt::StrongFocus);
        auto *checked = new QCheckBox(QStringLiteral("Checked state"));
        checked->setChecked(true);
        auto *selected = new QListWidget;
        selected->addItems({QStringLiteral("Unselected"), QStringLiteral("Selected row"), QStringLiteral("Another row")});
        selected->setCurrentRow(1);
        layout->addWidget(section(QStringLiteral("Disabled controls"), disabled));
        layout->addWidget(section(QStringLiteral("Keyboard focus"), focus));
        layout->addWidget(section(QStringLiteral("Checked and selected"), row({checked, selected})));
        auto *hint = new QLabel(QStringLiteral("Hover over buttons and controls to inspect hover states. Use Tab / Shift+Tab to inspect keyboard focus."));
        hint->setWordWrap(true);
        layout->addWidget(hint);
        return page;
    }

    QWidget *dialogsPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *message = new QPushButton(QStringLiteral("Message dialog"));
        connect(message, &QPushButton::clicked, this, [this] {
            QMessageBox::information(this, QStringLiteral("Message"), QStringLiteral("This is a reference message dialog."));
        });
        auto *file = new QPushButton(QStringLiteral("File chooser"));
        connect(file, &QPushButton::clicked, this, [this] {
            QFileDialog::getOpenFileName(this, QStringLiteral("Choose a file"));
        });
        auto *color = new QPushButton(QStringLiteral("Color chooser"));
        connect(color, &QPushButton::clicked, this, [this] {
            QColorDialog::getColor(Qt::blue, this, QStringLiteral("Choose a color"));
        });
        auto *font = new QPushButton(QStringLiteral("Font chooser"));
        connect(font, &QPushButton::clicked, this, [this] {
            bool accepted = false;
            QFontDialog::getFont(&accepted, QFont(), this, QStringLiteral("Choose a font"));
        });
        layout->addWidget(section(QStringLiteral("Dialogs"), row({message, file, color, font})));
        auto *hint = new QLabel(QStringLiteral("Open each dialog to compare its frame, buttons, fields, selection and default-action rendering."));
        hint->setWordWrap(true);
        layout->addWidget(hint);
        return page;
    }

    QListWidget *navigation_ = nullptr;
    QStackedWidget *stack_ = nullptr;
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("QtCurve Widget Gallery"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption pageOption(QStringList{QStringLiteral("p"), QStringLiteral("page")},
                                  QStringLiteral("Initial page slug."), QStringLiteral("page"));
    QCommandLineOption screenshotOption(QStringList{QStringLiteral("s"), QStringLiteral("screenshot")},
                                        QStringLiteral("Capture the window to a PNG and exit."), QStringLiteral("path"));
    QCommandLineOption styleOption(QStringList{QStringLiteral("style")},
                                   QStringLiteral("Qt widget style (default: QtCurve when available)."), QStringLiteral("name"));
    QCommandLineOption darkOption(QStringList{QStringLiteral("dark")}, QStringLiteral("Use a deterministic dark palette."));
    parser.addOption(pageOption);
    parser.addOption(screenshotOption);
    parser.addOption(styleOption);
    parser.addOption(darkOption);
    parser.process(app);

    QString requestedStyle = parser.value(styleOption);
    const bool explicitStyle = parser.isSet(styleOption);
    if (requestedStyle.isEmpty() || requestedStyle.compare(QStringLiteral("QtCurve"), Qt::CaseInsensitive) == 0) {
        const QString wanted = requestedStyle.isEmpty() ? QStringLiteral("QtCurve") : requestedStyle;
        QString resolved;
        for (const QString &key : QStyleFactory::keys()) {
            if (key.compare(wanted, Qt::CaseInsensitive) == 0) {
                resolved = key;
                break;
            }
        }
        requestedStyle = resolved;
        if (explicitStyle && requestedStyle.isEmpty()) {
            qCritical("Requested QtCurve style plugin is not available.");
            return 2;
        }
    }
    if (!requestedStyle.isEmpty() && !QApplication::setStyle(requestedStyle)) {
        qCritical("Requested Qt style '%s' is unavailable.", qPrintable(requestedStyle));
        return 2;
    }

    if (parser.isSet(darkOption)) {
        QPalette palette = app.palette();
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#2b303b")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#d8dee9")));
        palette.setColor(QPalette::Base, QColor(QStringLiteral("#242933")));
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#303744")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#d8dee9")));
        palette.setColor(QPalette::Button, QColor(QStringLiteral("#343d4b")));
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#d8dee9")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#5e81ac")));
        palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        app.setPalette(palette);
    }

    GalleryWindow window(parser.value(pageOption));
    window.show();
    if (parser.isSet(screenshotOption)) {
        const QString path = parser.value(screenshotOption);
        QTimer::singleShot(1400, &window, [&window, path, &app] {
            app.exit(window.capture(path) ? 0 : 1);
        });
    }
    return app.exec();
}
