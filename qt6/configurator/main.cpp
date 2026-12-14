#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFont>
#include <QFontDatabase>
#include <QFontDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QPair>
#include <QStringList>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextStream>
#include <QStringConverter>
#include <QVBoxLayout>
#include <QWidget>

namespace {

using ConfigMap = QMap<QString, QString>;

QString defaultConfigPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
        .filePath(QStringLiteral("qtcurve/stylerc"));
}

bool readConfigFile(const QString &path, ConfigMap *values, QString *error)
{
    values->clear();
    QFile file(path);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')) ||
            trimmed.startsWith(QLatin1Char(';')) ||
            (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))))
            continue;
        const qsizetype separator = line.indexOf(QLatin1Char('='));
        if (separator <= 0)
            continue;
        const QString key = line.left(separator).trimmed();
        if (!key.isEmpty())
            values->insert(key, line.mid(separator + 1));
    }
    return true;
}

bool writeConfigFile(const QString &path, const ConfigMap &values, QString *error)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("Cannot create configuration directory: %1").arg(info.absolutePath());
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "[Settings]\n";
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        out << it.key() << '=' << it.value() << '\n';
    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit()) {
        if (error)
            *error = file.errorString().isEmpty() ? QStringLiteral("Could not commit configuration") : file.errorString();
        return false;
    }
    return true;
}

QString generatorPath()
{
    const QString installed = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                       QStringLiteral("qtcurve/generate-theme.py"));
    if (!installed.isEmpty())
        return installed;
#ifdef QTC_GTK_GENERATOR_SOURCE_PATH
    const QString source = QString::fromUtf8(QTC_GTK_GENERATOR_SOURCE_PATH);
    if (QFileInfo(source).isFile())
        return source;
#endif
    return {};
}

class Configurator final : public QMainWindow
{
public:
    explicit Configurator(const QString &configPath, bool liveMode)
        : configPath_(QFileInfo(configPath).absoluteFilePath()), liveMode_(liveMode)
    {
        setWindowTitle(tr("QtCurve Unified Configurator"));
        resize(1120, 820);

        auto *tabs = new QTabWidget(this);
        setCentralWidget(tabs);
        tabs->addTab(createQtCurvePage(), tr("QtCurve"));
        tabs->addTab(createGtkPage(), tr("GTK themes"));

        loadConfig();
        statusBar()->showMessage(tr("KDE-independent Qt6 configurator"));
    }

private:
    QWidget *createQtCurvePage()
    {
        auto *page = new QWidget;
        auto *outer = new QVBoxLayout(page);

        auto *pathRow = new QHBoxLayout;
        configPathEdit_ = new QLineEdit(configPath_, page);
        auto *browse = new QPushButton(tr("Browse..."), page);
        auto *reload = new QPushButton(tr("Reload"), page);
        pathRow->addWidget(new QLabel(tr("Configuration:"), page));
        pathRow->addWidget(configPathEdit_, 1);
        pathRow->addWidget(browse);
        pathRow->addWidget(reload);
        outer->addLayout(pathRow);
        connect(browse, &QPushButton::clicked, this, [this] {
            const QString selected = QFileDialog::getSaveFileName(this, tr("QtCurve configuration"),
                                                                    configPathEdit_->text(), tr("QtCurve style (*.stylerc);;All files (*)"));
            if (!selected.isEmpty()) {
                configPathEdit_->setText(selected);
                configPath_ = QFileInfo(selected).absoluteFilePath();
                loadConfig();
            }
        });
        connect(reload, &QPushButton::clicked, this, [this] {
            configPath_ = QFileInfo(configPathEdit_->text()).absoluteFilePath();
            loadConfig();
        });

        auto *split = new QHBoxLayout;
        auto *left = new QWidget(page);
        auto *leftLayout = new QVBoxLayout(left);
        leftLayout->setContentsMargins(0, 0, 0, 0);

        auto *basic = new QGroupBox(tr("Common settings"), left);
        auto *form = new QFormLayout(basic);
        addComboSetting(form, "appearance", tr("Widget appearance"), {
            {tr("Engine default"), ""}, {tr("Flat"), "flat"}, {tr("Raised"), "raised"},
            {tr("Dull glass"), "dullglass"}, {tr("Shiny glass"), "shinyglass"},
            {tr("Aqua"), "agua"}, {tr("Soft gradient"), "soft"},
            {tr("Gradient"), "gradient"}, {tr("Harsh gradient"), "harsh"},
            {tr("Inverted"), "inverted"}, {tr("Dark inverted"), "darkinverted"},
            {tr("Split gradient"), "splitgradient"}, {tr("Bevelled"), "bevelled"}
        });
        addComboSetting(form, "round", tr("Rounded corners"), {
            {tr("Engine default"), ""}, {tr("None"), "none"}, {tr("Slight"), "slight"},
            {tr("Full"), "full"}, {tr("Extra"), "extra"}, {tr("Maximum"), "max"}
        });
        addComboSetting(form, "buttonEffect", tr("Button effect"), {
            {tr("Engine default"), ""}, {tr("None"), "none"}, {tr("Shadow"), "shadow"}, {tr("Etched"), "etch"}
        });
        addComboSetting(form, "coloredMouseOver", tr("Mouse-over effect"), {
            {tr("Engine default"), ""}, {tr("Plastik"), "plastik"}, {tr("Colored"), "colored"},
            {tr("Thick colored"), "thickcolored"}, {tr("None"), "none"}, {tr("Glow"), "glow"}
        });
        addComboSetting(form, "scrollbarType", tr("Scrollbar style"), {
            {tr("Engine default"), ""}, {tr("KDE"), "kde"}, {tr("Windows"), "windows"},
            {tr("Platinum"), "platinum"}, {tr("Next"), "next"}, {tr("None"), "none"}
        });
        addCheckSetting(form, "embolden", tr("Emphasize default buttons"));
        addCheckSetting(form, "highlightTab", tr("Highlight selected tab"));
        addCheckSetting(form, "drawStatusBarFrames", tr("Draw status bar frames"));
        addCheckSetting(form, "fillSlider", tr("Fill sliders"));
        addCheckSetting(form, "gtkButtonOrder", tr("GTK button order"));
        leftLayout->addWidget(basic);

        auto *preview = new QGroupBox(tr("Widget preview"), left);
        auto *previewLayout = new QVBoxLayout(preview);
        auto *buttonRow = new QHBoxLayout;
        buttonRow->addWidget(new QPushButton(tr("Push button"), preview));
        auto *defaultButton = new QPushButton(tr("Default button"), preview);
        defaultButton->setDefault(true);
        buttonRow->addWidget(defaultButton);
        auto *flatButton = new QPushButton(tr("Flat button"), preview);
        flatButton->setFlat(true);
        buttonRow->addWidget(flatButton);
        previewLayout->addLayout(buttonRow);
        auto *inputRow = new QHBoxLayout;
        inputRow->addWidget(new QLineEdit(tr("Text input"), preview));
        auto *combo = new QComboBox(preview);
        combo->addItems({tr("First item"), tr("Second item"), tr("Third item")});
        inputRow->addWidget(combo);
        previewLayout->addLayout(inputRow);
        auto *stateRow = new QHBoxLayout;
        stateRow->addWidget(new QCheckBox(tr("Checked"), preview));
        auto *radio = new QRadioButton(tr("Radio option"), preview);
        radio->setChecked(true);
        stateRow->addWidget(radio);
        stateRow->addWidget(new QSlider(Qt::Horizontal, preview));
        previewLayout->addLayout(stateRow);
        auto *progress = new QProgressBar(preview);
        progress->setValue(65);
        previewLayout->addWidget(progress);
        if (QStyle *style = QStyleFactory::create(QStringLiteral("QtCurve")))
            preview->setStyle(style);
        else
            previewLayout->addWidget(new QLabel(tr("QtCurve preview plugin is not installed or not available in this build."), preview));
        leftLayout->addWidget(preview, 1);
        leftLayout->addStretch(1);

        auto *right = new QWidget(page);
        auto *rightLayout = new QVBoxLayout(right);
        rightLayout->setContentsMargins(0, 0, 0, 0);
        rightLayout->addWidget(new QLabel(tr("Advanced stylerc settings"), right));
        filterEdit_ = new QLineEdit(right);
        filterEdit_->setPlaceholderText(tr("Filter keys or values..."));
        rightLayout->addWidget(filterEdit_);
        table_ = new QTableWidget(0, 2, right);
        table_->setHorizontalHeaderLabels({tr("Key"), tr("Value")});
        table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setSelectionMode(QAbstractItemView::SingleSelection);
        table_->setAlternatingRowColors(true);
        rightLayout->addWidget(table_, 1);
        auto *editButtons = new QHBoxLayout;
        auto *add = new QPushButton(tr("Add key"), right);
        auto *remove = new QPushButton(tr("Remove key"), right);
        editButtons->addWidget(add);
        editButtons->addWidget(remove);
        editButtons->addStretch(1);
        rightLayout->addLayout(editButtons);
        connect(filterEdit_, &QLineEdit::textChanged, this, [this](const QString &text) { filterRows(text); });
        connect(table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
            if (!item || item->row() < 0)
                return;
            const auto *keyItem = table_->item(item->row(), 0);
            const auto *valueItem = table_->item(item->row(), 1);
            if (!keyItem || !valueItem)
                return;
            const QString key = keyItem->text().trimmed();
            if (!key.isEmpty())
                values_.insert(key, valueItem->text());
            refreshQuickControls();
        });
        connect(add, &QPushButton::clicked, this, [this] {
            bool ok = false;
            const QString key = QInputDialog::getText(this, tr("Add setting"), tr("Key:"), QLineEdit::Normal, {}, &ok).trimmed();
            if (!ok || key.isEmpty())
                return;
            if (values_.contains(key)) {
                QMessageBox::warning(this, tr("QtCurve"), tr("This key already exists."));
                return;
            }
            values_.insert(key, QString());
            refreshTable();
            refreshQuickControls();
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            const int row = table_->currentRow();
            if (row < 0)
                return;
            const QString key = table_->item(row, 0)->text();
            values_.remove(key);
            refreshTable();
            refreshQuickControls();
        });
        split->addWidget(left, 1);
        split->addWidget(right, 1);
        outer->addLayout(split, 1);

        auto *actions = new QHBoxLayout;
        actions->addStretch(1);
        auto *save = new QPushButton(tr("Apply and save"), page);
        save->setDefault(true);
        actions->addWidget(save);
        outer->addLayout(actions);
        connect(save, &QPushButton::clicked, this, [this] { saveConfig(); });
        return page;
    }

    QWidget *createGtkPage()
    {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *formBox = new QGroupBox(tr("GTK3 / GTK4 CSS generation"), page);
        auto *form = new QFormLayout(formBox);

        auto *paletteRow = new QWidget(formBox);
        auto *paletteLayout = new QHBoxLayout(paletteRow);
        paletteLayout->setContentsMargins(0, 0, 0, 0);
        palettePath_ = new QLineEdit(defaultPalettePath(), paletteRow);
        auto *paletteBrowse = new QPushButton(tr("Browse..."), paletteRow);
        paletteLayout->addWidget(palettePath_, 1);
        paletteLayout->addWidget(paletteBrowse);
        palettePath_->setPlaceholderText(tr("Auto-detect, or use built-in defaults if unavailable"));
        form->addRow(tr("Desktop palette file (optional):"), paletteRow);
        connect(paletteBrowse, &QPushButton::clicked, this, [this] {
            const QString path = QFileDialog::getOpenFileName(this, tr("Select kdeglobals"), palettePath_->text());
            if (!path.isEmpty())
                palettePath_->setText(path);
        });

        auto *styleRow = new QWidget(formBox);
        auto *styleLayout = new QHBoxLayout(styleRow);
        styleLayout->setContentsMargins(0, 0, 0, 0);
        stylePath_ = new QLineEdit(configPath_, styleRow);
        auto *styleBrowse = new QPushButton(tr("Browse..."), styleRow);
        styleLayout->addWidget(stylePath_, 1);
        styleLayout->addWidget(styleBrowse);
        form->addRow(tr("QtCurve stylerc:"), styleRow);
        connect(styleBrowse, &QPushButton::clicked, this, [this] {
            const QString path = QFileDialog::getOpenFileName(this, tr("Select QtCurve stylerc"), stylePath_->text());
            if (!path.isEmpty())
                stylePath_->setText(path);
        });

        auto *outputRow = new QWidget(formBox);
        auto *outputLayout = new QHBoxLayout(outputRow);
        outputLayout->setContentsMargins(0, 0, 0, 0);
        const QString configRoot = gtkConfigRoot();
        const QString defaultThemeRoot = isLiveConfiguration()
            ? QDir::home().filePath(QStringLiteral(".themes/QtCurve"))
            : QDir(configRoot).filePath(QStringLiteral("themes/QtCurve"));
        outputPath_ = new QLineEdit(defaultThemeRoot, outputRow);
        auto *outputBrowse = new QPushButton(tr("Browse..."), outputRow);
        outputLayout->addWidget(outputPath_, 1);
        outputLayout->addWidget(outputBrowse);
        form->addRow(tr("Output theme directory:"), outputRow);
        connect(outputBrowse, &QPushButton::clicked, this, [this] {
            const QString path = QFileDialog::getExistingDirectory(this, tr("Select output directory"), outputPath_->text());
            if (!path.isEmpty())
                outputPath_->setText(path);
        });

        layout->addWidget(formBox);
        setupGtkSettings(page);
        setupNoCsd(page);

        auto *generate = new QPushButton(tr("Apply GTK settings and generate GTK3/GTK4 themes"), page);
        layout->addWidget(generate);
        gtkLog_ = new QPlainTextEdit(page);
        gtkLog_->setReadOnly(true);
        gtkLog_->setPlaceholderText(tr("Generator output will appear here."));
        layout->addWidget(gtkLog_, 1);
        generator_ = new QProcess(this);
        connect(generator_, &QProcess::readyReadStandardOutput, this, [this] {
            gtkLog_->appendPlainText(QString::fromLocal8Bit(generator_->readAllStandardOutput()));
        });
        connect(generator_, &QProcess::readyReadStandardError, this, [this] {
            gtkLog_->appendPlainText(QString::fromLocal8Bit(generator_->readAllStandardError()));
        });
        connect(generator_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
                [this, generate](int code, QProcess::ExitStatus status) {
            generate->setEnabled(true);
            if (status == QProcess::NormalExit && code == 0) {
                gtkLog_->appendPlainText(tr("GTK3 and GTK4 CSS generation completed."));
                statusBar()->showMessage(tr("GTK themes generated"), 5000);
            } else {
                gtkLog_->appendPlainText(tr("GTK theme generation failed (exit code %1). ").arg(code));
            }
        });
        connect(generate, &QPushButton::clicked, this, [this, generate] {
            if (generator_->state() != QProcess::NotRunning)
                return;
            const QString script = generatorPath();
            if (script.isEmpty()) {
                QMessageBox::critical(this, tr("QtCurve"), tr("Cannot find gtk3/generate-theme.py."));
                return;
            }
            if (!saveNoCsd() || !saveGtkSettings())
                return;
            QStringList args{script};
            const QString paletteText = palettePath_->text().trimmed();
            if (!paletteText.isEmpty()) {
                const QString palette = QFileInfo(paletteText).absoluteFilePath();
                if (!QFileInfo(palette).isFile()) {
                    QMessageBox::warning(this, tr("QtCurve"),
                                         tr("The selected desktop palette file does not exist."));
                    return;
                }
                args << QStringLiteral("--palette") << palette;
            }
            const QString output = QDir(outputPath_->text()).absolutePath();
            args << QStringLiteral("--theme-root") << output;
            const QString style = QFileInfo(stylePath_->text()).absoluteFilePath();
            if (QFileInfo(style).isFile())
                args << QStringLiteral("--style") << style;
            gtkLog_->clear();
            gtkLog_->appendPlainText(tr("Running: %1 %2").arg(QString::fromUtf8(QTC_PYTHON3_PATH), args.join(QLatin1Char(' '))));
            generate->setEnabled(false);
            generator_->start(QString::fromUtf8(QTC_PYTHON3_PATH), args);
            if (!generator_->waitForStarted(3000)) {
                generate->setEnabled(true);
                gtkLog_->appendPlainText(tr("Could not start Python: %1").arg(generator_->errorString()));
            }
        });
        layout->addStretch(0);
        return page;
    }

    struct GtkChoice {
        QComboBox *theme = nullptr;
        QLineEdit *font = nullptr;
        QString oldTheme;
        QString oldFont;
    };

    bool isLiveConfiguration() const
    {
        const QString selected = configPathEdit_ ? configPathEdit_->text() : configPath_;
        return liveMode_ && QFileInfo(selected).absoluteFilePath() ==
            QFileInfo(defaultConfigPath()).absoluteFilePath();
    }

    QString gtkConfigRoot() const
    {
        const QString selected = configPathEdit_ ? configPathEdit_->text() : configPath_;
        const QDir configDir = QFileInfo(selected).absoluteDir();
        return QDir::cleanPath(isLiveConfiguration()
            ? configDir.absoluteFilePath(QStringLiteral("..")) : configDir.absolutePath());
    }

    QStringList gtkSettingsArguments(const QString &action) const
    {
        const QString root = gtkConfigRoot();
        const bool live = isLiveConfiguration();
        const QString gtk2File = QDir(live ? QDir::homePath() : root)
            .filePath(live ? QStringLiteral(".gtkrc-2.0") : QStringLiteral("gtkrc-2.0"));
        return {generatorPath(), QStringLiteral("gtk-settings"), action,
                QStringLiteral("--config-root"), root,
                QStringLiteral("--gtk2-file"), gtk2File,
                QStringLiteral("--theme-root"), QDir(outputPath_->text()).absolutePath()};
    }

    bool runGtkSettings(const QString &action, const QJsonObject &request,
                        QJsonObject &result, QString &error) const
    {
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
        if (python.isEmpty()) {
            error = tr("Python 3 is missing.");
            return false;
        }
        const QString script = generatorPath();
        if (script.isEmpty()) {
            error = tr("Cannot find gtk3/generate-theme.py.");
            return false;
        }
        QProcess process;
        process.start(python, gtkSettingsArguments(action));
        if (!process.waitForStarted(2000)) {
            error = process.errorString();
            return false;
        }
        if (action == QStringLiteral("apply"))
            process.write(QJsonDocument(request).toJson(QJsonDocument::Compact));
        process.closeWriteChannel();
        if (!process.waitForFinished(5000)) {
            process.kill();
            process.waitForFinished();
            error = tr("GTK settings operation timed out. Check the settings files before retrying.");
            return false;
        }
        const QByteArray output = process.readAllStandardOutput();
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            error = QString::fromUtf8(process.readAllStandardError()).trimmed();
            if (error.isEmpty()) error = process.errorString();
            return false;
        }
        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(output, &parseError);
        if (!document.isObject()) {
            error = parseError.errorString();
            return false;
        }
        result = document.object();
        return true;
    }

    static QFont fontForPicker(const QString &description)
    {
        QFont font = QApplication::font();
        QString family = description.trimmed();
        static const QRegularExpression sizePattern(QStringLiteral("\\s+(\\d+(?:\\.\\d+)?)(px)?$"));
        const auto size = sizePattern.match(family);
        if (size.hasMatch()) {
            const double n = size.captured(1).toDouble();
            if (n > 0 && n <= 512) {
                if (size.captured(2).isEmpty()) font.setPointSizeF(n);
                else font.setPixelSize(qRound(n));
            }
            family.truncate(size.capturedStart());
        }
        QString best;
        for (const QString &candidate : QFontDatabase::families()) {
            if (candidate.size() > best.size() &&
                    (family.compare(candidate, Qt::CaseInsensitive) == 0 ||
                     family.startsWith(candidate + QLatin1Char(' '), Qt::CaseInsensitive) ||
                     family.startsWith(candidate + QLatin1Char(','), Qt::CaseInsensitive)))
                best = candidate;
        }
        const QString modifiers = best.isEmpty() ? QString() : family.mid(best.size()).toLower();
        if (!best.isEmpty()) font.setFamily(best);
        else if (!family.isEmpty()) font.setFamily(family);
        font.setStyle(QFont::StyleNormal);
        font.setWeight(QFont::Normal);
        if (modifiers.contains(QStringLiteral("italic"))) font.setStyle(QFont::StyleItalic);
        else if (modifiers.contains(QStringLiteral("oblique"))) font.setStyle(QFont::StyleOblique);
        if (modifiers.contains(QStringLiteral("ultralight")) || modifiers.contains(QStringLiteral("ultra-light")) || modifiers.contains(QStringLiteral("extra-light")))
            font.setWeight(QFont::ExtraLight);
        else if (modifiers.contains(QStringLiteral("light"))) font.setWeight(QFont::Light);
        else if (modifiers.contains(QStringLiteral("semibold")) || modifiers.contains(QStringLiteral("semi-bold")) || modifiers.contains(QStringLiteral("demibold")))
            font.setWeight(QFont::DemiBold);
        else if (modifiers.contains(QStringLiteral("ultrabold")) || modifiers.contains(QStringLiteral("ultra-bold")) || modifiers.contains(QStringLiteral("extrabold")))
            font.setWeight(QFont::ExtraBold);
        else if (modifiers.contains(QStringLiteral("bold"))) font.setWeight(QFont::Bold);
        else if (modifiers.contains(QStringLiteral("heavy")) || modifiers.contains(QStringLiteral("black")))
            font.setWeight(QFont::Black);
        else if (modifiers.contains(QStringLiteral("medium"))) font.setWeight(QFont::Medium);
        else if (modifiers.contains(QStringLiteral("thin"))) font.setWeight(QFont::Thin);
        return font;
    }

    static QString gtkFontDescription(const QFont &font)
    {
        QStringList parts{font.family()};
        if (font.family().contains(QRegularExpression(QStringLiteral("\\b(?:Normal|Bold|Light|Medium|Heavy|Thin|Italic|Oblique|Black)$"),
                                                       QRegularExpression::CaseInsensitiveOption)))
            parts[0] += QLatin1Char(',');
        const auto weight = font.weight();
        if (weight <= QFont::Thin) parts << QStringLiteral("Thin");
        else if (weight <= QFont::ExtraLight) parts << QStringLiteral("Ultra-Light");
        else if (weight <= QFont::Light) parts << QStringLiteral("Light");
        else if (weight >= QFont::Black) parts << QStringLiteral("Heavy");
        else if (weight >= QFont::ExtraBold) parts << QStringLiteral("Ultra-Bold");
        else if (weight >= QFont::Bold) parts << QStringLiteral("Bold");
        else if (weight >= QFont::DemiBold) parts << QStringLiteral("Semi-Bold");
        else if (weight >= QFont::Medium) parts << QStringLiteral("Medium");
        if (font.style() == QFont::StyleItalic) parts << QStringLiteral("Italic");
        else if (font.style() == QFont::StyleOblique) parts << QStringLiteral("Oblique");
        parts << (font.pointSizeF() > 0 ? QString::number(font.pointSizeF(), 'g', 6)
                                        : QString::number(qMax(1, font.pixelSize())) + QStringLiteral("px"));
        return parts.join(QLatin1Char(' '));
    }

    void setupGtkSettings(QWidget *page)
    {
        QJsonObject result;
        QString error;
        auto *row = new QWidget(page);
        auto *choicesLayout = new QHBoxLayout(row);
        choicesLayout->setContentsMargins(0, 0, 0, 0);
        if (!runGtkSettings(QStringLiteral("read"), {}, result, error)) {
            auto *label = new QLabel(tr("Cannot read GTK settings: %1").arg(error), page);
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
            choicesLayout->addWidget(label);
        } else {
            for (int version = 2; version <= 4; ++version) {
                auto &choice = gtkChoices_[version - 2];
                const auto record = result.value(QString::number(version)).toObject();
                auto *box = new QGroupBox(tr("GTK%1").arg(version), row);
                auto *form = new QFormLayout(box);
                choice.theme = new QComboBox(box);
                choice.theme->setObjectName(QStringLiteral("gtk%1Theme").arg(version));
                choice.theme->addItem(tr("Default (not set)"), QString());
                choice.oldTheme = record.value(QStringLiteral("theme")).toString();
                for (const auto &value : record.value(QStringLiteral("themes")).toArray()) {
                    const QString name = value.toString();
                    choice.theme->addItem(name, name);
                }
                if (!choice.oldTheme.isEmpty() && choice.theme->findData(choice.oldTheme) < 0)
                    choice.theme->addItem(tr("%1 (configured, not found)").arg(choice.oldTheme), choice.oldTheme);
                choice.theme->setCurrentIndex(qMax(0, choice.theme->findData(choice.oldTheme)));
                form->addRow(tr("Theme:"), choice.theme);

                auto *fontRow = new QWidget(box);
                auto *fontLayout = new QHBoxLayout(fontRow);
                fontLayout->setContentsMargins(0, 0, 0, 0);
                choice.oldFont = record.value(QStringLiteral("font")).toString();
                choice.font = new QLineEdit(choice.oldFont, fontRow);
                choice.font->setObjectName(QStringLiteral("gtk%1Font").arg(version));
                choice.font->setPlaceholderText(tr("Default (not set)"));
                choice.font->setClearButtonEnabled(true);
                choice.font->setToolTip(tr("GTK font description, e.g. DejaVu Sans 14. Clear to use the toolkit default."));
                auto *pick = new QPushButton(tr("Choose font..."), fontRow);
                connect(pick, &QPushButton::clicked, this, [this, version] {
                    auto &c = gtkChoices_[version - 2];
                    bool accepted = false;
                    const QFont font = QFontDialog::getFont(&accepted, fontForPicker(c.font->text()), this,
                                                           tr("GTK%1 font").arg(version), QFontDialog::DontUseNativeDialog);
                    if (accepted) c.font->setText(gtkFontDescription(font));
                });
                fontLayout->addWidget(choice.font, 1);
                fontLayout->addWidget(pick);
                form->addRow(tr("Font:"), fontRow);
                box->setToolTip(record.value(QStringLiteral("file")).toString());
                const QString problem = record.value(QStringLiteral("error")).toString();
                if (!problem.isEmpty()) {
                    auto *label = new QLabel(problem, box);
                    label->setTextFormat(Qt::PlainText);
                    label->setWordWrap(true);
                    form->addRow(label);
                    box->setEnabled(false);
                }
                choicesLayout->addWidget(box, 1);
            }
        }
        page->layout()->addWidget(row);
        gtkSettingsStatus_ = new QLabel(isLiveConfiguration()
            ? tr("GTK theme and font settings apply to GTK2, GTK3 and GTK4. Restart GTK applications after applying.")
            : tr("Test profile: GTK settings are saved inside the profile, not to your normal user configuration."), page);
        gtkSettingsStatus_->setWordWrap(true);
        page->layout()->addWidget(gtkSettingsStatus_);
    }

    QJsonObject gtkPendingSettings() const
    {
        QJsonObject request;
        for (int version = 2; version <= 4; ++version) {
            const auto &choice = gtkChoices_[version - 2];
            if (!choice.theme || !choice.font || !choice.theme->isEnabled())
                continue;
            QJsonObject changes;
            const QString theme = choice.theme->currentData().toString();
            const QString font = choice.font->text();
            if (theme != choice.oldTheme)
                changes.insert(QStringLiteral("theme"), QJsonObject{{QStringLiteral("old"), choice.oldTheme}, {QStringLiteral("new"), theme}});
            if (font != choice.oldFont)
                changes.insert(QStringLiteral("font"), QJsonObject{{QStringLiteral("old"), choice.oldFont}, {QStringLiteral("new"), font}});
            if (!changes.isEmpty())
                request.insert(QString::number(version), changes);
        }
        return request;
    }

    bool saveGtkSettings()
    {
        const auto request = gtkPendingSettings();
        if (request.isEmpty())
            return true;
        QJsonObject result;
        QString error;
        if (!runGtkSettings(QStringLiteral("apply"), request, result, error)) {
            QMessageBox::warning(this, tr("GTK settings"), error);
            return false;
        }
        for (int version = 2; version <= 4; ++version) {
            auto &choice = gtkChoices_[version - 2];
            if (!choice.theme || !choice.theme->isEnabled())
                continue;
            const auto record = result.value(QString::number(version)).toObject();
            const auto changes = request.value(QString::number(version)).toObject();
            if (changes.contains(QStringLiteral("theme")))
                choice.oldTheme = record.value(QStringLiteral("theme")).toString();
            if (changes.contains(QStringLiteral("font")))
                choice.oldFont = record.value(QStringLiteral("font")).toString();
        }
        if (gtkSettingsStatus_)
            gtkSettingsStatus_->setText(isLiveConfiguration()
                ? tr("GTK theme and font settings saved. Restart GTK applications.")
                : tr("GTK theme and font settings saved inside the test profile."));
        return true;
    }

    static QByteArray noCsdMaskContents()
    {
        return QByteArrayLiteral("# QtCurve Unified: GTK-NoCSD disabled (managed v1)\n");
    }

    static bool pathPresent(const QString &path)
    {
        const QFileInfo info(path);
        return info.exists() || info.isSymLink();
    }

    bool noCsdOwnMask() const
    {
        const QFileInfo info(noCsdMask_);
        if (info.isSymLink() || !info.isFile())
            return false;
        QFile file(noCsdMask_);
        return file.open(QIODevice::ReadOnly) && file.readAll() == noCsdMaskContents();
    }

    QString noCsdBlocker() const
    {
        if (!isLiveConfiguration())
            return tr("Available only when editing the standard user configuration. Test profiles and custom files do not modify session settings.");
        const QString vendor = QStringLiteral("/usr/lib/environment.d/50-gtk-nocsd.conf");
        const QString xsession = QStringLiteral("/etc/X11/Xsession.d/80qtcurve_gtk_nocsd");
        QFile config(vendor);
        if (!config.open(QIODevice::ReadOnly) ||
                !config.readAll().contains("LD_PRELOAD=libgtk-nocsd.so.0") ||
                !QFileInfo(xsession).isReadable())
            return tr("Install the QtCurve Unified GTK-NoCSD package (v3 or compatible) first.");
        if (pathPresent(QStringLiteral("/etc/environment.d/50-gtk-nocsd.conf")))
            return tr("GTK-NoCSD activation is overridden by the administrator in /etc/environment.d.");
        if (pathPresent(noCsdMask_) && !noCsdOwnMask())
            return tr("An existing user environment.d override is not managed by QtCurve Unified: %1").arg(noCsdMask_);
        return QString();
    }

    QString noCsdHelp() const
    {
        return tr("Use window-manager decorations for GTK3/GTK4 and compatible libadwaita applications. "
                  "Changes take effect after starting a new graphical login session. "
                  "This setting controls the packaged NoCSD activation, not individual applications.");
    }

    void setupNoCsd(QWidget *page)
    {
        auto *box = new QGroupBox(tr("GTK window decorations"), page);
        auto *layout = new QVBoxLayout(box);
        noCsdMask_ = QDir::cleanPath(QFileInfo(defaultConfigPath()).absoluteDir().absoluteFilePath(
            QStringLiteral("../environment.d/50-gtk-nocsd.conf")));
        noCsd_ = new QCheckBox(tr("Use standard GTK window decorations (NoCSD)"), box);
        noCsd_->setObjectName(QStringLiteral("gtkStandardWindowDecorations"));
        layout->addWidget(noCsd_);
        const QString blocker = noCsdBlocker();
        noCsdSavedEnabled_ = blocker.isEmpty() && !noCsdOwnMask();
        noCsd_->setChecked(noCsdSavedEnabled_);
        noCsd_->setEnabled(blocker.isEmpty());
        noCsd_->setToolTip(blocker.isEmpty() ? noCsdHelp() : blocker);
        page->layout()->addWidget(box);
    }

    bool saveNoCsd()
    {
        if (!noCsd_ || !noCsd_->isEnabled() || noCsd_->isChecked() == noCsdSavedEnabled_)
            return true;
        const QString blocker = noCsdBlocker();
        if (!blocker.isEmpty()) {
            noCsd_->setToolTip(blocker);
            QMessageBox::warning(this, tr("GTK window decorations"), blocker);
            return false;
        }
        const bool enabled = noCsd_->isChecked();
        if (enabled) {
            if (pathPresent(noCsdMask_) && (!noCsdOwnMask() || !QFile::remove(noCsdMask_))) {
                noCsd_->setToolTip(tr("Cannot remove the managed override: %1").arg(noCsdMask_));
                return false;
            }
        } else if (!noCsdOwnMask()) {
            if (!QDir().mkpath(QFileInfo(noCsdMask_).absolutePath())) {
                noCsd_->setToolTip(tr("Cannot create the environment.d directory."));
                return false;
            }
            QSaveFile file(noCsdMask_);
            const QByteArray contents = noCsdMaskContents();
            if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
                noCsd_->setToolTip(tr("Cannot write the managed override: %1").arg(file.errorString()));
                return false;
            }
        }
        noCsdSavedEnabled_ = enabled;
        noCsd_->setToolTip(noCsdHelp());
        if (gtkSettingsStatus_)
            gtkSettingsStatus_->setText(tr("GTK window decoration setting saved. Restart the graphical session."));
        return true;
    }

    QString defaultPalettePath() const
    {
        const QString explicitPalette = qEnvironmentVariable("QTCURVE_TDE_GLOBALS");
        const QString tdeHome = qEnvironmentVariable("TDEHOME");
        const QString configHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
        QStringList candidates;
        if (!explicitPalette.isEmpty())
            candidates << explicitPalette;
        if (!tdeHome.isEmpty())
            candidates << QDir(tdeHome).filePath(QStringLiteral("share/config/kdeglobals"));
        candidates << QDir::home().filePath(QStringLiteral(".trinity/share/config/kdeglobals"));
        if (!configHome.isEmpty())
            candidates << QDir(configHome).filePath(QStringLiteral("kdeglobals"));
        for (const QString &path : candidates) {
            if (QFileInfo(path).isFile())
                return path;
        }
        return {};
    }

    void addComboSetting(QFormLayout *form, const QString &key, const QString &label,
                         const QList<QPair<QString, QString>> &items)
    {
        auto *combo = new QComboBox(form->parentWidget());
        for (const auto &item : items)
            combo->addItem(item.first, item.second);
        comboSettings_.insert(key, combo);
        form->addRow(label, combo);
        connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, key, combo](int) {
            const QString value = combo->currentData().toString();
            if (value.isEmpty())
                values_.remove(key);
            else
                values_.insert(key, value);
            refreshTable();
        });
    }

    void addCheckSetting(QFormLayout *form, const QString &key, const QString &label)
    {
        auto *check = new QCheckBox(form->parentWidget());
        check->setTristate(true);
        check->setText(label);
        checkSettings_.insert(key, check);
        form->addRow(check);
        connect(check, &QCheckBox::stateChanged, this, [this, key](int rawState) {
            const auto state = static_cast<Qt::CheckState>(rawState);
            if (state == Qt::PartiallyChecked)
                values_.remove(key);
            else
                values_.insert(key, state == Qt::Checked ? QStringLiteral("true") : QStringLiteral("false"));
            refreshTable();
        });
    }

    void refreshQuickControls()
    {
        for (auto it = comboSettings_.begin(); it != comboSettings_.end(); ++it) {
            QComboBox *combo = it.value();
            const QString value = values_.value(it.key());
            QSignalBlocker blocker(combo);
            int index = combo->findData(value);
            if (index < 0) {
                combo->addItem(tr("Custom: %1").arg(value), value);
                index = combo->count() - 1;
            }
            combo->setCurrentIndex(index);
        }
        for (auto it = checkSettings_.begin(); it != checkSettings_.end(); ++it) {
            QCheckBox *check = it.value();
            QSignalBlocker blocker(check);
            if (!values_.contains(it.key()))
                check->setCheckState(Qt::PartiallyChecked);
            else
                check->setCheckState(values_.value(it.key()) == QLatin1String("true") ? Qt::Checked : Qt::Unchecked);
        }
    }

    void refreshTable()
    {
        const QSignalBlocker blocker(table_);
        table_->setRowCount(values_.size());
        int row = 0;
        for (auto it = values_.cbegin(); it != values_.cend(); ++it, ++row) {
            auto *key = new QTableWidgetItem(it.key());
            auto *value = new QTableWidgetItem(it.value());
            key->setFlags(key->flags() & ~Qt::ItemIsEditable);
            table_->setItem(row, 0, key);
            table_->setItem(row, 1, value);
        }
        filterRows(filterEdit_ ? filterEdit_->text() : QString());
    }

    void filterRows(const QString &filter)
    {
        const QString needle = filter.trimmed();
        for (int row = 0; row < table_->rowCount(); ++row) {
            const bool visible = needle.isEmpty() ||
                table_->item(row, 0)->text().contains(needle, Qt::CaseInsensitive) ||
                table_->item(row, 1)->text().contains(needle, Qt::CaseInsensitive);
            table_->setRowHidden(row, !visible);
        }
    }

    void loadConfig()
    {
        QString error;
        if (!readConfigFile(configPath_, &values_, &error)) {
            QMessageBox::critical(this, tr("QtCurve"), tr("Could not read configuration:\n%1").arg(error));
            return;
        }
        refreshTable();
        refreshQuickControls();
        if (configPathEdit_)
            configPathEdit_->setText(configPath_);
        if (stylePath_)
            stylePath_->setText(configPath_);
        statusBar()->showMessage(tr("Loaded %1 settings from %2").arg(values_.size()).arg(configPath_), 5000);
    }

    void saveConfig()
    {
        configPath_ = QFileInfo(configPathEdit_->text()).absoluteFilePath();
        QString error;
        if (!writeConfigFile(configPath_, values_, &error)) {
            QMessageBox::critical(this, tr("QtCurve"), tr("Could not save configuration:\n%1").arg(error));
            return;
        }
        configPathEdit_->setText(configPath_);
        if (stylePath_)
            stylePath_->setText(configPath_);
        statusBar()->showMessage(tr("Saved %1 settings to %2").arg(values_.size()).arg(configPath_), 7000);
    }

    QString configPath_;
    const bool liveMode_;
    ConfigMap values_;
    QLineEdit *configPathEdit_ = nullptr;
    QLineEdit *filterEdit_ = nullptr;
    QTableWidget *table_ = nullptr;
    QLineEdit *palettePath_ = nullptr;
    QLineEdit *stylePath_ = nullptr;
    QLineEdit *outputPath_ = nullptr;
    QPlainTextEdit *gtkLog_ = nullptr;
    QLabel *gtkSettingsStatus_ = nullptr;
    QProcess *generator_ = nullptr;
    GtkChoice gtkChoices_[3];
    QCheckBox *noCsd_ = nullptr;
    QString noCsdMask_;
    bool noCsdSavedEnabled_ = false;
    QMap<QString, QComboBox *> comboSettings_;
    QMap<QString, QCheckBox *> checkSettings_;
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("qtcurve-configurator"));
    QCoreApplication::setOrganizationName(QStringLiteral("QtCurve"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QObject::tr("KDE-independent QtCurve configuration and GTK theme generator"));
    parser.addHelpOption();
    QCommandLineOption configOption({QStringLiteral("c"), QStringLiteral("config")},
                                    QObject::tr("Edit this stylerc file"), QObject::tr("file"));
    QCommandLineOption profileOption(QStringLiteral("profile"),
                                     QObject::tr("Use a separate profile directory"), QObject::tr("directory"));
    parser.addOption(configOption);
    parser.addOption(profileOption);
    parser.process(app);

    QString config = defaultConfigPath();
    if (parser.isSet(profileOption))
        config = QDir(parser.value(profileOption)).filePath(QStringLiteral("stylerc"));
    if (parser.isSet(configOption))
        config = parser.value(configOption);

    qputenv("QTCURVE_CONFIG_FILE", QFile::encodeName(config));
    QCoreApplication::addLibraryPath(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("plugins")));
    const QString defaultConfig = QFileInfo(defaultConfigPath()).absoluteFilePath();
    const bool liveMode = !parser.isSet(profileOption) &&
        (!parser.isSet(configOption) || QFileInfo(config).absoluteFilePath() == defaultConfig);
    Configurator window(config, liveMode);
    window.show();
    return app.exec();
}
