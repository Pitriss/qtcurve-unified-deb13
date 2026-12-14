// Standalone build-tree launcher for the upstream QtCurve configurator.
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFontDatabase>
#include <QFontDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QRegularExpression>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLibrary>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QStringList>
#include <QPair>
#include <QTimer>
#include <QScreen>
#include <QSaveFile>
#include <QStyle>
#include <QStyleFactory>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cstdio>
#ifdef QTC_QT6_FULL_STANDALONE
#include "qtcurveconfig.h"
#include <common/config_file.h>
#include <kconfig.h>
#endif
#include <memory>

static QString gtkGeneratorPath()
{
    const QString buildTree = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("generate-theme.py"));
    if (QFileInfo(buildTree).isReadable())
        return buildTree;
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                  QStringLiteral("qtcurve/generate-theme.py"));
}

class ConfigDialog final : public QDialog {
    Q_OBJECT
public:
    ConfigDialog(QWidget *editor, const QString &path, const QString &themeRoot,
                 bool live, QWidget *parent = nullptr)
        : QDialog(parent), editor_(editor), path_(path), themeRoot_(themeRoot), live_(live)
    {
        setWindowTitle(live_ ? tr("QtCurve Unified") : tr("QtCurve Unified - test profile"));
        auto *layout = new QVBoxLayout(this);
        // Keep configuration-path information on the TDE page, not above the editor.
        if (auto *tdePage = editor_->findChild<QWidget *>(QStringLiteral("qtcurveUnifiedTdePage"))) {
            if (auto *tdeLayout = qobject_cast<QVBoxLayout *>(tdePage->layout())) {
                auto *label = new QLabel(live_
                    ? tr("Shared user configuration: %1").arg(path_)
                    : tr("Test profile: %1").arg(path_), tdePage);
                label->setTextFormat(Qt::PlainText);
                label->setWordWrap(true);
                label->setTextInteractionFlags(Qt::TextSelectableByMouse);
                tdeLayout->insertWidget(0, label);
            }
        }
        // The upstream credit banner belongs in About, not above the editor.
        QString credits;
        if (auto *title = editor_->findChild<QLabel *>(QStringLiteral("titleLabel"))) {
            credits = title->text();
            title->hide();
        }
        layout->addWidget(editor_, 1);
        setupNoCsd();
        setupGtkSettings();
        gtkStatus_ = new QLabel(tr("GTK3/GTK4: Apply to generate both themes."), this);
        gtkStatus_->setWordWrap(true);
        gtkStatus_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(gtkStatus_);
        buttons_ = new QDialogButtonBox(QDialogButtonBox::RestoreDefaults |
                                             QDialogButtonBox::Apply |
                                             QDialogButtonBox::Close, this);
        auto *aboutButton = buttons_->addButton(tr("About"), QDialogButtonBox::ActionRole);
        aboutButton->setObjectName(QStringLiteral("qtcurveUnifiedAbout"));
        connect(aboutButton, &QPushButton::clicked, this, [this, credits] {
            QMessageBox::about(this, tr("About QtCurve Unified"),
                tr("QtCurve Unified\n\n%1").arg(credits));
        });
        layout->addWidget(buttons_);
        connect(editor_, SIGNAL(changed(bool)), this, SLOT(markChanged(bool)));
        connect(buttons_->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked,
                this, [this] {
                    QMetaObject::invokeMethod(editor_, "defaults");
                    dirty_ = true;
                    if (noCsd_ && noCsd_->isEnabled())
                        noCsd_->setChecked(true); // package default
                });
        connect(buttons_->button(QDialogButtonBox::Apply), &QPushButton::clicked,
                this, &ConfigDialog::apply);
        connect(buttons_, &QDialogButtonBox::rejected, this, &ConfigDialog::reject);
        connect(&generator_, &QProcess::finished, this,
                [this](int code, QProcess::ExitStatus exitStatus) {
                    const QString output = QString::fromUtf8(generator_.readAllStandardOutput()).trimmed();
                    const QString diagnostics = QString::fromUtf8(generator_.readAllStandardError()).trimmed();
                    if (timedOut_)
                        generationDone(false, tr("GTK generator timed out."));
                    else if (exitStatus != QProcess::NormalExit || code != 0)
                        generationDone(false, diagnostics.isEmpty() ? generator_.errorString() : diagnostics);
                    else
                        generationDone(true, diagnostics, output);
                });
        connect(&generator_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                generationDone(false, generator_.errorString());
        });
        timeout_.setSingleShot(true);
        connect(&timeout_, &QTimer::timeout, this, [this] {
            timedOut_ = true;
            generator_.kill();
        });
        const QSize available = QGuiApplication::primaryScreen()->availableGeometry().size();
        resize(QSize(1100, 800).boundedTo(available - QSize(40, 60)));
    }

public slots:
    void reject() override
    {
        if (generating_)
            return;
        if ((dirty_ || noCsdChanged() || !gtkPendingSettings().isEmpty()) && QMessageBox::question(this, tr("Unsaved changes"),
                tr("Discard changes not yet applied?"),
                QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel)
                != QMessageBox::Discard)
            return;
        QDialog::reject();
    }

private slots:
    void markChanged(bool changed) { dirty_ = changed; }
    void apply()
    {
        if (generating_)
            return;
        backupPath_.clear();
        deferGtkSave_ = gtkNeedsGeneration();
        // Theme/font selection must work without the TDE palette generator
        // when there are no QtCurve style changes or new themes to generate.
        if (!gtkPendingSettings().isEmpty() && !dirty_ && !noCsdChanged() && !deferGtkSave_) {
            if (saveGtkSettings())
                gtkStatus_->setText(tr("GTK settings saved. Restart GTK applications."));
            return;
        }
        if (live_ && !backupLiveFiles())
            return;
        bool saved = false;
        if (!QMetaObject::invokeMethod(editor_, "saveStandalone", Qt::DirectConnection,
                                      Q_RETURN_ARG(bool, saved)) || !saved) {
            QMessageBox::critical(this, tr("QtCurve"), tr("Failed to save %1").arg(path_)
                + (backupPath_.isEmpty() ? QString() : tr("\nBackup: %1").arg(backupPath_)));
            return;
        }
        dirty_ = false;
        if (noCsdChanged() && !saveNoCsd()) {
            QMessageBox::warning(this, tr("GTK window decorations"),
                tr("The QtCurve settings were saved, but the GTK decoration setting could not be changed. "
                   "Check the Advanced Settings tooltip and try again."));
        }
        if (!deferGtkSave_ && !saveGtkSettings())
            return;
        generateGtkThemes();
    }

private:
    struct GtkChoice {
        QComboBox *theme = nullptr;
        QLineEdit *font = nullptr;
        QString oldTheme;
        QString oldFont;
    };

    QStringList gtkSettingsArguments(const QString &action) const
    {
        const QString root = QDir::cleanPath(QFileInfo(path_).absoluteDir().absoluteFilePath(QStringLiteral("..")));
        const QString gtk2File = QDir(live_ ? QDir::homePath() : root)
            .filePath(live_ ? QStringLiteral(".gtkrc-2.0") : QStringLiteral("gtkrc-2.0"));
        return {QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("generate-theme.py")),
                QStringLiteral("gtk-settings"), action,
                QStringLiteral("--config-root"), root,
                QStringLiteral("--gtk2-file"), gtk2File,
                QStringLiteral("--theme-root"), themeRoot_};
    }

    bool runGtkSettings(const QString &action, const QJsonObject &request,
                        QJsonObject &result, QString &error) const
    {
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
        if (python.isEmpty()) {
            error = tr("Python 3 is missing.");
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
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            error = QString::fromUtf8(process.readAllStandardError()).trimmed();
            if (error.isEmpty()) error = process.errorString();
            return false;
        }
        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(process.readAllStandardOutput(), &parseError);
        if (!document.isObject()) {
            error = parseError.errorString();
            return false;
        }
        result = document.object();
        return true;
    }

    // GtkSettings expects a Pango font description, not QFont::toString().
    // Leave existing descriptions untouched until the user actually chooses
    // another font. The text field also accepts Pango descriptions directly.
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
        // Match a known family first (some names contain style words).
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
        // A trailing comma disambiguates a family ending in a Pango style word.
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

    void setupGtkSettings()
    {
        auto *page = editor_->findChild<QWidget *>(QStringLiteral("qtcurveUnifiedGtkPage"));
        if (!page) return;
        auto *layout = new QVBoxLayout(page);
        QJsonObject result;
        QString error;
        if (!runGtkSettings(QStringLiteral("read"), {}, result, error)) {
            auto *label = new QLabel(tr("Cannot read GTK settings: %1").arg(error), page);
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
            layout->addWidget(label);
            layout->addStretch(1);
            return;
        }
        for (int version = 2; version <= 4; ++version) {
            auto &choice = gtkChoices_[version - 2];
            const auto record = result.value(QString::number(version)).toObject();
            auto *box = new QGroupBox(tr("GTK%1").arg(version), page);
            auto *form = new QFormLayout(box);
            choice.theme = new QComboBox(box);
            choice.theme->setObjectName(QStringLiteral("gtk%1Theme").arg(version));
            choice.theme->addItem(tr("Default (not set)"), QString());
            choice.oldTheme = record.value(QStringLiteral("theme")).toString();
            for (const auto &value : record.value(QStringLiteral("themes")).toArray()) {
                const QString name = value.toString();
                choice.theme->addItem(name, name);
            }
            // Preserve a previously configured theme even if no longer found.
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
                auto *label = new QLabel(problem, page);
                label->setTextFormat(Qt::PlainText);
                label->setWordWrap(true);
                form->addRow(label);
                box->setEnabled(false);
            }
            layout->addWidget(box);
        }
        auto *note = new QLabel(live_
            ? tr("These settings apply to GTK only. Restart applications after Apply. "
                 "Existing XSettings managers, portals or environment overrides may take precedence.")
            : tr("Test profile: GTK settings are saved inside the profile, not to your normal user configuration."), page);
        note->setWordWrap(true);
        layout->addWidget(note);
        layout->addStretch(1);
    }

    QJsonObject gtkPendingSettings() const
    {
        QJsonObject request;
        for (int version = 2; version <= 4; ++version) {
            const auto &c = gtkChoices_[version - 2];
            if (!c.theme || !c.font || !c.theme->isEnabled()) continue;
            QJsonObject changes;
            const QString theme = c.theme->currentData().toString();
            const QString font = c.font->text();
            if (theme != c.oldTheme)
                changes.insert(QStringLiteral("theme"), QJsonObject{{QStringLiteral("old"), c.oldTheme}, {QStringLiteral("new"), theme}});
            if (font != c.oldFont)
                changes.insert(QStringLiteral("font"), QJsonObject{{QStringLiteral("old"), c.oldFont}, {QStringLiteral("new"), font}});
            if (!changes.isEmpty()) request.insert(QString::number(version), changes);
        }
        return request;
    }

    bool gtkNeedsGeneration() const
    {
        for (int version = 3; version <= 4; ++version) {
            const auto &c = gtkChoices_[version - 2];
            if (!c.theme || !c.theme->isEnabled()) continue;
            const QString theme = c.theme->currentData().toString();
            if ((theme != c.oldTheme || c.font->text() != c.oldFont) &&
                    theme == QFileInfo(themeRoot_).fileName()) {
                // Regenerate legacy QtCurve CSS that used to force TDE fonts,
                // as well as a theme that has not been generated yet.
                QFile css(QDir(themeRoot_).filePath(QStringLiteral("gtk-%1.0/gtk.css").arg(version)));
                if (!css.open(QIODevice::ReadOnly) || !css.readLine().contains("native GTK font settings"))
                    return true;
            }
        }
        return false;
    }

    bool saveGtkSettings()
    {
        const auto request = gtkPendingSettings();
        if (request.isEmpty()) return true;
        QJsonObject result;
        QString error;
        if (!runGtkSettings(QStringLiteral("apply"), request, result, error)) {
            QMessageBox::warning(this, tr("GTK settings"), error);
            return false;
        }
        for (int version = 2; version <= 4; ++version) {
            auto &c = gtkChoices_[version - 2];
            if (!c.theme || !c.theme->isEnabled()) continue;
            const auto record = result.value(QString::number(version)).toObject();
            // Only refresh the saved baseline for fields that were written.
            const auto changes = request.value(QString::number(version)).toObject();
            if (changes.contains(QStringLiteral("theme"))) c.oldTheme = record.value(QStringLiteral("theme")).toString();
            if (changes.contains(QStringLiteral("font"))) c.oldFont = record.value(QStringLiteral("font")).toString();
        }
        return true;
    }

    // The v3 libgtk-nocsd0 package enables NoCSD for standard Debian Xsession
    // and systemd user sessions. A same-name, comment-only user override masks
    // the vendor environment.d file and is also honored by the Xsession hook.
    // Never edit the package, /etc, LD_PRELOAD or desktop-specific login files.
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

    // Empty result means the package's activation can safely be managed.
    QString noCsdBlocker() const
    {
        if (!live_)
            return tr("Available in live mode only. Test profiles do not modify session settings.");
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

    void setupNoCsd()
    {
        // formLayout_19 is the existing Advanced Settings page (page_12),
        // independent of the dynamically inserted Window Manager page.
        auto *advanced = editor_->findChild<QFormLayout *>(QStringLiteral("formLayout_19"));
        if (!advanced)
            return;
        noCsdMask_ = QDir::cleanPath(QFileInfo(path_).absoluteDir().absoluteFilePath(
            QStringLiteral("../environment.d/50-gtk-nocsd.conf")));
        noCsd_ = new QCheckBox(tr("Use standard GTK window decorations (NoCSD)"), advanced->parentWidget());
        noCsd_->setObjectName(QStringLiteral("gtkStandardWindowDecorations"));
        advanced->addRow(noCsd_);
        const QString blocker = noCsdBlocker();
        noCsdSavedEnabled_ = blocker.isEmpty() && !noCsdOwnMask();
        noCsd_->setChecked(noCsdSavedEnabled_);
        noCsd_->setEnabled(blocker.isEmpty());
        noCsd_->setToolTip(blocker.isEmpty() ? noCsdHelp() : blocker);
    }

    bool noCsdChanged() const
    {
        return noCsd_ && noCsd_->isEnabled() && noCsd_->isChecked() != noCsdSavedEnabled_;
    }

    bool saveNoCsd()
    {
        // Re-check at Apply: do not overwrite a manually created override.
        const QString blocker = noCsdBlocker();
        if (!blocker.isEmpty()) {
            noCsd_->setToolTip(blocker);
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
        return true;
    }

    // Snapshot the existing files that Apply can replace or remove. Do not
    // touch desktop settings, unrelated GTK themes, presets or TDE globals.
    bool backupLiveFiles()
    {
        QList<QPair<QString, QString>> files;
        auto add = [&files](const QString &source, const QString &relative) {
            const QFileInfo info(source);
            if (info.exists() || info.isSymLink())
                files.append(qMakePair(source, relative));
        };
        const QDir configDir = QFileInfo(path_).absoluteDir();
        add(path_, QStringLiteral("qtcurve/stylerc"));
        const QString legacy = configDir.absoluteFilePath(QStringLiteral("../qtcurvestylerc"));
        if (!QFileInfo::exists(path_))
            add(legacy, QStringLiteral("qtcurvestylerc"));
        for (const QFileInfo &image : configDir.entryInfoList(
                QStringList{QStringLiteral("style-bgnd*")}, QDir::Files | QDir::Hidden)) {
            add(image.absoluteFilePath(), QStringLiteral("qtcurve/") + image.fileName());
        }
        for (const QString &major : {QStringLiteral("3"), QStringLiteral("4")}) {
            const QString relative = QStringLiteral("gtk-%1.0/gtk.css").arg(major);
            add(QDir(themeRoot_).filePath(relative), QStringLiteral("theme/") + relative);
        }
        if (files.isEmpty())
            return true;
        const QString env = qEnvironmentVariable("XDG_STATE_HOME");
        const QString state = QDir::isAbsolutePath(env) ? env : QDir::home().filePath(QStringLiteral(".local/state"));
        const QString root = QDir(state).filePath(QStringLiteral("qtcurve-unified/backups"));
        if (!QDir().mkpath(root)) {
            QMessageBox::critical(this, tr("QtCurve"), tr("Cannot create backup directory %1").arg(root));
            return false;
        }
        QTemporaryDir backup(QDir(root).filePath(QStringLiteral("apply-XXXXXX")));
        if (!backup.isValid()) {
            QMessageBox::critical(this, tr("QtCurve"), tr("Cannot create backup: %1").arg(backup.errorString()));
            return false;
        }
        for (const auto &file : files) {
            const QString destination = backup.filePath(file.second);
            if (!QFileInfo(file.first).isFile() ||
                    !QDir().mkpath(QFileInfo(destination).absolutePath()) ||
                    !QFile::copy(file.first, destination)) {
                QMessageBox::critical(this, tr("QtCurve"), tr("Cannot back up %1. Nothing was applied.").arg(file.first));
                return false;
            }
        }
        backupPath_ = backup.path();
        backup.setAutoRemove(false);
        return true;
    }

    void generateGtkThemes()
    {
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
        const QString script = gtkGeneratorPath();
        if (python.isEmpty() || !QFileInfo(script).isReadable()) {
            generationDone(false, tr("Python 3 or the bundled GTK theme generator is missing."));
            return;
        }
        generating_ = true;
        timedOut_ = false;
        editor_->setEnabled(false);
        buttons_->setEnabled(false);
        gtkStatus_->setText(tr("GTK3/GTK4: generating themes..."));
        gtkStatus_->setToolTip(QString());
        // Both versions use the just-saved stylerc. The generator reads the
        // TDE palette from the normal user location, without writing it.
        timeout_.start(10000);
        generator_.start(python, {script, QStringLiteral("--style"), path_,
                                  QStringLiteral("--theme-root"), themeRoot_});
    }

    void generationDone(bool ok, const QString &diagnostics, const QString &output = QString())
    {
        timeout_.stop();
        generating_ = false;
        editor_->setEnabled(true);
        buttons_->setEnabled(true);
        const QString backup = backupPath_.isEmpty() ? QString() : tr("\nPrevious files backed up to %1").arg(backupPath_);
        gtkStatus_->setToolTip(output + (diagnostics.isEmpty() ? QString() : QStringLiteral("\n") + diagnostics) + backup);
        if (ok) {
            if (deferGtkSave_ && !saveGtkSettings()) {
                deferGtkSave_ = false;
                gtkStatus_->setText(tr("GTK themes updated; GTK settings could not be saved. Apply to retry."));
                return;
            }
            deferGtkSave_ = false;
            gtkStatus_->setText(diagnostics.isEmpty()
                ? tr("GTK3/GTK4: themes updated in %1").arg(themeRoot_) + backup
                : tr("GTK3/GTK4: themes updated with warnings (hover for details).") + backup);
        } else {
            deferGtkSave_ = false;
            gtkStatus_->setText(tr("QtCurve saved; GTK generation failed. Apply to retry."));
            QMessageBox::warning(this, tr("GTK theme generation"),
                tr("The QtCurve configuration was saved, but GTK generation did not finish.\n%1")
                    .arg(diagnostics) + backup);
        }
    }

    QWidget *editor_;
    QString path_;
    QString themeRoot_;
    const bool live_;
    QString backupPath_;
    QLabel *gtkStatus_ = nullptr;
    GtkChoice gtkChoices_[3];
    bool deferGtkSave_ = false;
    QCheckBox *noCsd_ = nullptr;
    QString noCsdMask_;
    bool noCsdSavedEnabled_ = false;
    QDialogButtonBox *buttons_ = nullptr;
    QProcess generator_;
    QTimer timeout_;
    bool generating_ = false;
    bool timedOut_ = false;
    bool dirty_ = false;
};


#ifdef QTC_QT6_FULL_STANDALONE
static bool writeSelfTestSnapshot(const QString &path, const Options &options,
                                  const Options &defaults)
{
    KConfig config(path, KConfig::SimpleConfig);
    return qtcWriteConfig(&config, options, defaults, true) && config.sync();
}

static QByteArray readSelfTestFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

static void printSelfTestDiff(const QByteArray &expected, const QByteArray &actual)
{
    const QList<QByteArray> expectedLines = expected.split('\n');
    const QList<QByteArray> actualLines = actual.split('\n');
    for (const QByteArray &line : expectedLines) {
        if (!line.isEmpty() && !actualLines.contains(line))
            std::fprintf(stderr, "  expected only: %s\n", line.constData());
    }
    for (const QByteArray &line : actualLines) {
        if (!line.isEmpty() && !expectedLines.contains(line))
            std::fprintf(stderr, "  actual only:   %s\n", line.constData());
    }
}

static int runFullEditorSelfTest(QtCurveConfig *editor, const QString &configDir)
{
    auto *navigation = editor->findChild<QTreeWidget *>(QStringLiteral("stackList"));
    auto *pages = editor->findChild<QStackedWidget *>(QStringLiteral("stack"));
    if (!navigation || navigation->topLevelItemCount() < 32 || !pages || pages->count() < 32) {
        std::fprintf(stderr, "SELF-TEST FAIL: full upstream navigation/pages were not created.\n");
        return 1;
    }

    Options defaults;
    qtcDefaultSettings(&defaults);
    Options sample = defaults;
    sample.round = ROUND_FULL;
    sample.embolden = !defaults.embolden;
    sample.appearance = APPEARANCE_DULL_GLASS;
    sample.bgndAppearance = APPEARANCE_CUSTOM1;
    sample.bgndOpacity = 73;
    sample.menuBgndOpacity = 61;
    sample.dlgOpacity = 82;
    sample.sliderWidth = 19;
    // qtcCheckConfig() disables the second GTK combo arrow unless
    // GTK combo menus are enabled; keep this fixture combination valid.
    sample.gtkComboMenus = true;
    sample.doubleGtkComboArrow = true;
    sample.menuDelay = 173;
    sample.menuCloseDelay = 417;
    sample.tabBgnd = 3;
    sample.colorSelTab = 44;
    sample.highlightFactor = 8;
    sample.gbFactor = -9;
    sample.shadowSize = defaults.shadowSize;
    sample.windowDrag = 1;
    sample.square = SQUARE_ENTRY | SQUARE_SCROLLVIEW;
    sample.customSlidersColor = QColor(QStringLiteral("#345678"));
    sample.customMenubarsColor = QColor(QStringLiteral("#456789"));
    sample.customMenuNormTextColor = QColor(QStringLiteral("#223344"));
    sample.customMenuSelTextColor = QColor(QStringLiteral("#f0e0d0"));
    sample.customMenuStripeColor = QColor(QStringLiteral("#56789a"));
    sample.customCheckRadioColor = QColor(QStringLiteral("#6789ab"));
    sample.customComboBtnColor = QColor(QStringLiteral("#789abc"));
    sample.customSortedLvColor = QColor(QStringLiteral("#89abcd"));
    sample.customCrBgndColor = QColor(QStringLiteral("#9abcde"));
    sample.customProgressColor = QColor(QStringLiteral("#abcdee"));
    sample.customMenuTextColor = true;
    sample.shadeSliders = SHADE_CUSTOM;
    sample.shadeMenubars = SHADE_CUSTOM;
    sample.menuStripe = SHADE_CUSTOM;
    sample.shadeCheckRadio = SHADE_CUSTOM;
    sample.comboBtn = SHADE_CUSTOM;
    sample.sortedLv = SHADE_CUSTOM;
    sample.crColor = SHADE_CUSTOM;
    sample.progressColor = SHADE_CUSTOM;
    for (int i = 0; i < QTC_NUM_STD_SHADES; ++i)
        sample.customShades[i] = 0.82 + (0.02 * i);
    sample.customAlphas[0] = 0.35;
    sample.customAlphas[1] = 0.65;
    Gradient gradient;
    gradient.border = GB_3D;
    gradient.stops.insert(GradientStop(0.0, 1.0, 1.0));
    gradient.stops.insert(GradientStop(1.0, 0.78, 1.0));
    sample.customGradient[APPEARANCE_CUSTOM1] = gradient;
    sample.titlebarButtons |= TITLEBAR_BUTTON_COLOR | TITLEBAR_BUTTON_ICON_COLOR;
    // setWidgetOptions()/setOptions() intentionally materialize all titlebar
    // button colors, using black for entries absent from the source map. The
    // config writer only serializes a complete 3 x NUM_TITLEBAR_BUTTONS map,
    // so the round-trip fixture must model that normalized representation.
    for (int i = 0; i < NUM_TITLEBAR_BUTTONS * 3; ++i) {
        sample.titlebarButtonColors[i] = QColor(30 + (i % NUM_TITLEBAR_BUTTONS) * 12,
                                                40 + (i / NUM_TITLEBAR_BUTTONS) * 40,
                                                60 + (i * 3) % 120);
    }
    sample.titlebarButtonColors[TITLEBAR_CLOSE] = QColor(QStringLiteral("#c06060"));
    sample.noBgndGradientApps.insert(QStringLiteral("qtcurve-selftest"));
    sample.noMenuStripeApps.insert(QStringLiteral("qtcurve-selftest"));
    sample.menubarApps.insert(QStringLiteral("qtcurve-selftest"));
    sample.statusbarApps.insert(QStringLiteral("qtcurve-selftest"));

    const QString expectedPath = QDir(configDir).filePath(QStringLiteral("selftest-expected.stylerc"));
    const QString actualPath = QDir(configDir).filePath(QStringLiteral("selftest-actual.stylerc"));
    const QString readbackPath = QDir(configDir).filePath(QStringLiteral("selftest-readback.stylerc"));
    if (!writeSelfTestSnapshot(expectedPath, sample, defaults)) {
        std::fprintf(stderr, "SELF-TEST FAIL: could not write expected Options snapshot.\n");
        return 1;
    }

    editor->setWidgetOptions(sample);
    Options captured;
    qtcDefaultSettings(&captured);
    editor->setOptions(captured);
    if (!writeSelfTestSnapshot(actualPath, captured, defaults)) {
        std::fprintf(stderr, "SELF-TEST FAIL: could not write UI-captured Options snapshot.\n");
        return 1;
    }
    const QByteArray expected = readSelfTestFile(expectedPath);
    const QByteArray actual = readSelfTestFile(actualPath);
    if (expected.isEmpty() || actual != expected) {
        std::fprintf(stderr, "SELF-TEST FAIL: UI setWidgetOptions/setOptions round-trip lost settings.\n");
        printSelfTestDiff(expected, actual);
        std::fprintf(stderr, "Expected: %s\nActual: %s\n", qPrintable(expectedPath), qPrintable(actualPath));
        return 1;
    }

    Options loaded;
    qtcDefaultSettings(&loaded);
    if (!qtcReadConfig(expectedPath, &loaded, &defaults, false)) {
        std::fprintf(stderr, "SELF-TEST FAIL: qtcReadConfig could not reload the snapshot.\n");
        return 1;
    }
    editor->setWidgetOptions(loaded);
    Options readback;
    qtcDefaultSettings(&readback);
    editor->setOptions(readback);
    if (!writeSelfTestSnapshot(readbackPath, readback, defaults)) {
        std::fprintf(stderr, "SELF-TEST FAIL: could not write config read/UI round-trip snapshot.\n");
        return 1;
    }
    const QByteArray readbackBytes = readSelfTestFile(readbackPath);
    if (readbackBytes != expected) {
        std::fprintf(stderr, "SELF-TEST FAIL: config read/UI round-trip lost settings.\n");
        printSelfTestDiff(expected, readbackBytes);
        return 1;
    }

    editor->setWidgetOptions(sample);
    if (!editor->saveStandalone()) {
        std::fprintf(stderr, "SELF-TEST FAIL: standalone save returned false.\n");
        return 1;
    }
    const QString savedPath = QDir(configDir).filePath(QStringLiteral("stylerc"));
    const QByteArray saved = readSelfTestFile(savedPath);
    if (saved != expected) {
        std::fprintf(stderr, "SELF-TEST FAIL: standalone save did not preserve the UI settings.\n");
        printSelfTestDiff(expected, saved);
        std::fprintf(stderr, "Expected: %s\nSaved: %s\n", qPrintable(expectedPath), qPrintable(savedPath));
        return 1;
    }

    std::printf("UI pages: %d\n", navigation->topLevelItemCount());
    std::printf("Stack pages: %d\n", pages->count());
    std::printf("Options/UI/config/save round-trip: PASS\n");
    std::printf("QT6 FULL EDITOR SELF-TEST: PASS\n");
    return 0;
}
#endif

int main(int argc, char **argv)
{
    const bool selfTest = argc == 2 && QByteArray(argv[1]) == "--self-test";
    const bool live = argc == 1 || (argc == 2 && QByteArray(argv[1]) == "--live");
    if (!selfTest && !live && (argc != 3 || QByteArray(argv[1]) != "--profile")) {
        std::fprintf(stderr, "Usage: %s [--live | --profile DIRECTORY | --self-test]\n", argv[0]);
        return 2;
    }
    QString confDir, dataDir;
    std::unique_ptr<QTemporaryDir> selfTestRoot;
    if (selfTest) {
        selfTestRoot = std::make_unique<QTemporaryDir>();
        if (!selfTestRoot->isValid()) {
            std::fprintf(stderr, "Cannot create self-test directory\n");
            return 2;
        }
        confDir = QDir(selfTestRoot->path()).filePath(QStringLiteral("config/qtcurve"));
        dataDir = QDir(selfTestRoot->path()).filePath(QStringLiteral("data"));
    } else if (live) {
        // Match QtCurve's XDG lookup rules, including rejection of relative paths.
        auto xdgHome = [](const char *name, const QString &fallback) {
            const QString value = qEnvironmentVariable(name);
            return QDir::isAbsolutePath(value) ? value : QDir::home().filePath(fallback);
        };
        confDir = QDir(xdgHome("XDG_CONFIG_HOME", QStringLiteral(".config")))
            .filePath(QStringLiteral("qtcurve"));
        dataDir = xdgHome("XDG_DATA_HOME", QStringLiteral(".local/share"));
        // Do not silently save to the standard file while other applications
        // read a nonstandard file supplied through an override.
        if (!qgetenv("QTCURVE_CONFIG_FILE").isEmpty() || !qgetenv("QTCURVE_CONFIG_DIR").isEmpty()) {
            std::fprintf(stderr, "--live requires the standard QtCurve paths; unset QTCURVE_CONFIG_FILE and QTCURVE_CONFIG_DIR first.\n");
            return 2;
        }
    } else {
        const QString profile = QDir(QString::fromLocal8Bit(argv[2])).absolutePath();
        confDir = QDir(profile).filePath(QStringLiteral("qtcurve"));
        dataDir = QDir(profile).filePath(QStringLiteral("data"));
    }
    if (!QDir().mkpath(confDir) || (!live && !QDir().mkpath(dataDir))) {
        std::fprintf(stderr, "Cannot create configuration directory\n");
        return 2;
    }
    const QString config = QDir(confDir).filePath(QStringLiteral("stylerc"));
    qputenv("QTCURVE_CONFIG_DIR", QFile::encodeName(confDir));
    if (live) {
        // Allow the upstream reader to fall back to the legacy qtcurvestylerc.
        qunsetenv("QTCURVE_CONFIG_FILE");
    } else {
        qputenv("QTCURVE_CONFIG_FILE", QFile::encodeName(config));
        qputenv("XDG_DATA_HOME", QFile::encodeName(dataDir));
    }
    qunsetenv("QTCURVE_PREVIEW_CONFIG");
    // Preserve qt6ct's XDG_CONFIG_HOME, palette and font settings. Add the
    // build-tree XMLGUI data directory without removing system data paths.
    const QString binDir = QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
    const QByteArray dataDirs = qgetenv("XDG_DATA_DIRS");
    qputenv("XDG_DATA_DIRS", QFile::encodeName(QDir(binDir).filePath("preview-data")) + ':' +
            (dataDirs.isEmpty() ? QByteArray("/usr/local/share:/usr/share") : dataDirs));

    QApplication app(argc, argv);
#ifdef QTC_QT6_FULL_STANDALONE
    app.setApplicationName(QStringLiteral("qtcurve-configurator"));
#else
    app.setApplicationName(QStringLiteral("qtcurve-configurator-kf6"));
#endif
    app.setProperty("qtcUnifiedStandalone", true);
    const QDir appDir(QCoreApplication::applicationDirPath());
    QCoreApplication::addLibraryPath(appDir.filePath(QStringLiteral("plugins")));
    std::unique_ptr<QStyle> qtCurveStyle(QStyleFactory::create(QStringLiteral("QtCurve")));
    if (!qtCurveStyle) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"), QObject::tr("Cannot load the Qt6 style plugin."));
        return 1;
    }
    // QApplication owns the style; the full editor and its live preview now
    // use the same QtCurve implementation as the KF6 frontend.
    QApplication::setStyle(qtCurveStyle.release());

    std::unique_ptr<QWidget> editor;
#ifdef QTC_QT6_FULL_STANDALONE
    editor.reset(new QtCurveConfig(nullptr));
#else
    QString modulePath = appDir.filePath(QStringLiteral("kstyle_qtcurve6_config.so"));
    if (!QFileInfo::exists(modulePath)) {
        const QString pluginRoot = QLibraryInfo::path(QLibraryInfo::PluginsPath);
        const QStringList names = {QStringLiteral("kstyle_qtcurve6_config.so"),
                                   QStringLiteral("libkstyle_qtcurve6_config.so")};
        for (const QString &name : names) {
            const QString candidate = QDir(pluginRoot).filePath(name);
            if (QFileInfo::exists(candidate)) {
                modulePath = candidate;
                break;
            }
        }
    }
    QLibrary module(modulePath);
    module.setLoadHints(QLibrary::PreventUnloadHint);
    using Factory = QWidget *(*)(QWidget *);
    auto factory = reinterpret_cast<Factory>(module.resolve("allocate_kstyle_config"));
    if (!factory) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"), module.errorString());
        return 1;
    }
    editor.reset(factory(nullptr));
#endif
    bool ready = false;
    if (!editor || !QMetaObject::invokeMethod(editor.get(), "standaloneReady", Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, ready)) || !ready) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"),
            QObject::tr("Cannot initialize the configurator. Check the session D-Bus and close other QtCurve editors."));
        return 1;
    }
#ifdef QTC_QT6_FULL_STANDALONE
    if (selfTest)
        return runFullEditorSelfTest(static_cast<QtCurveConfig *>(editor.get()), confDir);
#else
    if (selfTest) {
        std::fprintf(stderr, "--self-test is available only in the full Qt6 configurator.\n");
        return 2;
    }
#endif
    const QString themeRoot = QDir(dataDir).filePath(QStringLiteral("themes/QtCurve-Unified"));
    ConfigDialog dialog(editor.release(), config, themeRoot, live);
    dialog.exec();
    return 0;
}

#include "standalone.moc"
