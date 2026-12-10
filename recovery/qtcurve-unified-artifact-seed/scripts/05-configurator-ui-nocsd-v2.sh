#!/usr/bin/env bash
# QtCurve Unified: replace the failed NoCSD patch with a checked local merge.
# Only qt6/config/standalone.cpp and qt6/config/qtcurveconfig.cpp are changed.
set -euo pipefail
exec python3 - "$@" <<'PYTHON'
import argparse
import difflib
import re
import subprocess
import sys
import tempfile
from pathlib import Path

# Known source reconstructed from the supplied archive and successful patches.
BASE = r'''// Standalone build-tree launcher for the upstream QtCurve configurator.
#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLibrary>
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
#include <QStyle>
#include <QStyleFactory>
#include <QVBoxLayout>
#include <cstdio>
#include <memory>

class ConfigDialog final : public QDialog {
    Q_OBJECT
public:
    ConfigDialog(QWidget *editor, const QString &path, const QString &themeRoot,
                 bool live, QWidget *parent = nullptr)
        : QDialog(parent), editor_(editor), path_(path), themeRoot_(themeRoot), live_(live)
    {
        setWindowTitle(live_ ? tr("QtCurve Unified") : tr("QtCurve Unified - test profile"));
        auto *layout = new QVBoxLayout(this);
        auto *label = new QLabel(live_
            ? tr("Shared user configuration: %1\nTDE supports only a subset of the modern style options.").arg(path_)
            : tr("Test profile: %1").arg(path_), this);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(label);
        layout->addWidget(editor_, 1);
        gtkStatus_ = new QLabel(tr("GTK3/GTK4: Apply to generate both themes."), this);
        gtkStatus_->setWordWrap(true);
        gtkStatus_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(gtkStatus_);
        buttons_ = new QDialogButtonBox(QDialogButtonBox::RestoreDefaults |
                                             QDialogButtonBox::Apply |
                                             QDialogButtonBox::Close, this);
        layout->addWidget(buttons_);
        connect(editor_, SIGNAL(changed(bool)), this, SLOT(markChanged(bool)));
        connect(buttons_->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked,
                this, [this] { QMetaObject::invokeMethod(editor_, "defaults"); dirty_ = true; });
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
        if (dirty_ && QMessageBox::question(this, tr("Unsaved changes"),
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
        generateGtkThemes();
    }

private:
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
        const QString script = QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral("generate-theme.py"));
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
            gtkStatus_->setText(diagnostics.isEmpty()
                ? tr("GTK3/GTK4: themes updated in %1").arg(themeRoot_) + backup
                : tr("GTK3/GTK4: themes updated with warnings (hover for details).") + backup);
        } else {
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
    QDialogButtonBox *buttons_ = nullptr;
    QProcess generator_;
    QTimer timeout_;
    bool generating_ = false;
    bool timedOut_ = false;
    bool dirty_ = false;
};

int main(int argc, char **argv)
{
    const bool live = argc == 2 && QByteArray(argv[1]) == "--live";
    if (!live && (argc != 3 || QByteArray(argv[1]) != "--profile")) {
        std::fprintf(stderr, "Usage: %s --profile DIRECTORY | --live\n", argv[0]);
        return 2;
    }
    QString confDir, dataDir;
    if (live) {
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
    app.setApplicationName(QStringLiteral("qtcurve-configurator"));
    app.setProperty("qtcUnifiedStandalone", true);
    const QDir appDir(QCoreApplication::applicationDirPath());
    QCoreApplication::addLibraryPath(appDir.filePath(QStringLiteral("plugins")));
    std::unique_ptr<QStyle> preview(QStyleFactory::create(QStringLiteral("QtCurve")));
    if (!preview) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"), QObject::tr("Cannot load the Qt6 preview style."));
        return 1;
    }
    preview.reset();

    QLibrary module(appDir.filePath(QStringLiteral("kstyle_qtcurve6_config.so")));
    module.setLoadHints(QLibrary::PreventUnloadHint);
    using Factory = QWidget *(*)(QWidget *);
    auto factory = reinterpret_cast<Factory>(module.resolve("allocate_kstyle_config"));
    if (!factory) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"), module.errorString());
        return 1;
    }
    std::unique_ptr<QWidget> editor(factory(nullptr));
    bool ready = false;
    if (!editor || !QMetaObject::invokeMethod(editor.get(), "standaloneReady", Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, ready)) || !ready) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"),
            QObject::tr("Cannot initialize the configurator. Check the session D-Bus and close other QtCurve editors."));
        return 1;
    }
    const QString themeRoot = QDir(dataDir).filePath(QStringLiteral("themes/QtCurve-Unified"));
    ConfigDialog dialog(editor.release(), config, themeRoot, live);
    dialog.exec();
    return 0;
}

#include "standalone.moc"
'''

# Desired changes; required headers are merged separately to avoid include conflicts.
TARGET = r'''// Standalone build-tree launcher for the upstream QtCurve configurator.
#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLibrary>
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
#include <QStyle>
#include <QStyleFactory>
#include <QVBoxLayout>
#include <cstdio>
#include <memory>

class ConfigDialog final : public QDialog {
    Q_OBJECT
public:
    ConfigDialog(QWidget *editor, const QString &path, const QString &themeRoot,
                 bool live, QWidget *parent = nullptr)
        : QDialog(parent), editor_(editor), path_(path), themeRoot_(themeRoot), live_(live)
    {
        setWindowTitle(live_ ? tr("QtCurve Unified") : tr("QtCurve Unified - test profile"));
        auto *layout = new QVBoxLayout(this);
        auto *label = new QLabel(live_
            ? tr("Shared user configuration: %1").arg(path_)
            : tr("Test profile: %1").arg(path_), this);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(label);
        // The upstream credit banner belongs in About, not above the editor.
        QString credits;
        if (auto *title = editor_->findChild<QLabel *>(QStringLiteral("titleLabel"))) {
            credits = title->text();
            title->hide();
        }
        layout->addWidget(editor_, 1);
        setupNoCsd();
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
        if ((dirty_ || noCsdChanged()) && QMessageBox::question(this, tr("Unsaved changes"),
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
        generateGtkThemes();
    }

private:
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
        const QString script = QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral("generate-theme.py"));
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
            gtkStatus_->setText(diagnostics.isEmpty()
                ? tr("GTK3/GTK4: themes updated in %1").arg(themeRoot_) + backup
                : tr("GTK3/GTK4: themes updated with warnings (hover for details).") + backup);
        } else {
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

int main(int argc, char **argv)
{
    const bool live = argc == 2 && QByteArray(argv[1]) == "--live";
    if (!live && (argc != 3 || QByteArray(argv[1]) != "--profile")) {
        std::fprintf(stderr, "Usage: %s --profile DIRECTORY | --live\n", argv[0]);
        return 2;
    }
    QString confDir, dataDir;
    if (live) {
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
    app.setApplicationName(QStringLiteral("qtcurve-configurator"));
    app.setProperty("qtcUnifiedStandalone", true);
    const QDir appDir(QCoreApplication::applicationDirPath());
    QCoreApplication::addLibraryPath(appDir.filePath(QStringLiteral("plugins")));
    std::unique_ptr<QStyle> preview(QStyleFactory::create(QStringLiteral("QtCurve")));
    if (!preview) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"), QObject::tr("Cannot load the Qt6 preview style."));
        return 1;
    }
    preview.reset();

    QLibrary module(appDir.filePath(QStringLiteral("kstyle_qtcurve6_config.so")));
    module.setLoadHints(QLibrary::PreventUnloadHint);
    using Factory = QWidget *(*)(QWidget *);
    auto factory = reinterpret_cast<Factory>(module.resolve("allocate_kstyle_config"));
    if (!factory) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"), module.errorString());
        return 1;
    }
    std::unique_ptr<QWidget> editor(factory(nullptr));
    bool ready = false;
    if (!editor || !QMetaObject::invokeMethod(editor.get(), "standaloneReady", Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, ready)) || !ready) {
        QMessageBox::critical(nullptr, QObject::tr("QtCurve"),
            QObject::tr("Cannot initialize the configurator. Check the session D-Bus and close other QtCurve editors."));
        return 1;
    }
    const QString themeRoot = QDir(dataDir).filePath(QStringLiteral("themes/QtCurve-Unified"));
    ConfigDialog dialog(editor.release(), config, themeRoot, live);
    dialog.exec();
    return 0;
}

#include "standalone.moc"
'''

TDE_PAGE = r'''
    if (qApp->property("qtcUnifiedStandalone").toBool()) {
        auto *tdePage = new QWidget(stack);
        tdePage->setObjectName(QStringLiteral("qtcurveUnifiedTdePage"));
        auto *tdeLayout = new QVBoxLayout(tdePage);
        auto *note = new QLabel(i18n("TDE supports only a subset of the modern style options."), tdePage);
        note->setWordWrap(true);
        note->setTextInteractionFlags(Qt::TextSelectableByMouse);
        tdeLayout->addWidget(note);
        tdeLayout->addStretch(1);
        // Use the actual stack index and the upstream CStackItem type: the
        // selection handler expects CStackItem, not a generic tree item.
        const int pageIndex = stack->addWidget(tdePage);
        new CStackItem(stackList, i18n("TDE"), pageIndex);
    }
'''

STANDALONE = Path('qt6/config/standalone.cpp')
MODULE = Path('qt6/config/qtcurveconfig.cpp')
ANCHOR = '    new CStackItem(stackList, i18n("Custom Shades"), i++);\n'
HEADERS = ('QCheckBox', 'QFormLayout', 'QSaveFile')


def run_git(*args, **kwargs):
    return subprocess.run(['git', *args], **kwargs)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_source(path):
    require(path.is_file() and not path.is_symlink(), f'Missing or non-regular source: {path}')
    data = path.read_bytes()
    require(b'\x00' not in data, f'Unexpected binary file: {path}')
    require(b'\r' not in data.replace(b'\r\n', b''), f'Unsupported line endings: {path}')
    eol = '\r\n' if b'\r\n' in data else '\n'
    require(eol == '\n' or b'\n' not in data.replace(b'\r\n', b''), f'Mixed line endings: {path}')
    text = data.decode('utf-8').replace('\r\n', '\n')
    require(text.endswith('\n'), f'Source lacks a final newline: {path}')
    return text, eol


def merge_launcher(current):
    require('nocsd-session.py' not in current and '90-qtcurve-unified-nocsd' not in current,
            'The rejected TDE-specific NoCSD integration is present; refusing to stack activation methods.')
    require('backupLiveFiles()' in current and 'bool live' in current,
            'The live configurator revision is not present.')
    with tempfile.TemporaryDirectory(prefix='qtcurve-ui-merge-') as tmp:
        paths = [Path(tmp) / n for n in ('local.cpp', 'base.cpp', 'updated.cpp')]
        for path, text in zip(paths, (current, BASE, TARGET)):
            path.write_text(text, encoding='utf-8')
        merged = run_git('merge-file', '-p', *(str(p) for p in paths),
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        require(merged.returncode == 0,
                'standalone.cpp contains overlapping local changes (three-way merge conflict).')
        result = merged.stdout.decode('utf-8')
    # Add only missing includes, leaving existing order and local headers intact.
    for header in HEADERS:
        if not re.search(r'^\s*#\s*include\s*[<"]'+re.escape(header)+r'[>"]\s*$', result, re.M):
            match = re.search(r'^\s*#\s*include\s*[<"]QApplication[>"][ \t]*\n', result, re.M)
            require(match is not None, 'Cannot locate QApplication include in standalone.cpp.')
            result = result[:match.end()] + f'#include <{header}>\n' + result[match.end():]
    for marker in ('qtcurveUnifiedAbout', 'gtkStandardWindowDecorations', 'void setupNoCsd()',
                   'bool saveNoCsd()', 'noCsdChanged() && !saveNoCsd()', 'title->hide();'):
        require(result.count(marker) == 1, f'Missing or duplicate integration marker: {marker}')
    require('TDE supports only a subset of the modern style options.' not in result,
            'The TDE warning remains in the main dialog.')
    return result


def edit_module(current):
    if 'qtcurveUnifiedTdePage' in current:
        require(current.count('qtcurveUnifiedTdePage') == 1 and TDE_PAGE in current,
                'An existing TDE page differs from the intended integration.')
        return current
    require(current.count(ANCHOR) == 1, 'Cannot locate a unique Custom Shades navigation entry.')
    require('new CStackItem(stackList, i18n("TDE")' not in current,
            'An existing TDE navigation item would be duplicated.')
    require('void QtCurveConfig::setupStack()' in current, 'Unexpected configuration module.')
    return current.replace(ANCHOR, ANCHOR + TDE_PAGE, 1)


def diff_for(path, old, new, eol):
    if old == new:
        return ''
    a = old.replace('\n', eol).splitlines(keepends=True)
    b = new.replace('\n', eol).splitlines(keepends=True)
    name = path.as_posix()
    return f'diff --git a/{name} b/{name}\n' + ''.join(difflib.unified_diff(
        a, b, fromfile=f'a/{name}', tofile=f'b/{name}'))


def main():
    parser = argparse.ArgumentParser(description='Update NoCSD Advanced Settings, About and TDE page.')
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--check', action='store_true', help='Validate a local merge without modifying sources')
    group.add_argument('--apply', action='store_true', help='Apply the validated local merge')
    args = parser.parse_args()
    root = run_git('rev-parse', '--show-toplevel', capture_output=True, text=True)
    require(root.returncode == 0 and Path(root.stdout.strip()).resolve() == Path.cwd().resolve(),
            'Run from the root of qtcurve-unified.')
    # Read and validate both files before performing any changes.
    changes = []
    for path, edit in ((STANDALONE, merge_launcher), (MODULE, edit_module)):
        current, eol = read_source(path)
        desired = edit(current)
        changes.append(diff_for(path, current, desired, eol))
    patch = ''.join(changes).encode('utf-8')
    if not patch:
        print('ALREADY_APPLIED: NoCSD Advanced Settings, About, TDE page')
        return 0
    flags = ['-c', 'core.whitespace=cr-at-eol', 'apply', '--whitespace=error']
    checked = run_git(*flags, '--check', '-', input=patch)
    require(checked.returncode == 0, 'Generated local patch did not pass git apply --check.')
    run_git('apply', '--stat', '-', input=patch, check=True)
    if args.apply:
        run_git(*flags, '-', input=patch, check=True)
        print('APPLY=PASS (NoCSD, About, TDE page)')
    else:
        print('CHECK=PASS (no files modified)')
    return 0


try:
    sys.exit(main())
except (OSError, ValueError, UnicodeError, subprocess.CalledProcessError) as error:
    print(f'UPDATE=FAIL: {error}', file=sys.stderr)
    print('If the local source differs, send the current files using:', file=sys.stderr)
    print('tar -czf qtcurve-configurator-current.tar.gz qt6/config/standalone.cpp qt6/config/qtcurveconfig.cpp', file=sys.stderr)
    sys.exit(1)
PYTHON
