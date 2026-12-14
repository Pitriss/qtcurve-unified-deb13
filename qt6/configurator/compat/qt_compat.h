#ifndef QTCURVE_QT6_COMPAT_H
#define QTCURVE_QT6_COMPAT_H

#include <QAbstractButton>
#include <QApplication>
#include <QColor>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QFont>
#include <QIcon>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QMimeType>
#include <QObject>
#include <QPushButton>
#include <QSaveFile>
#include <QTextStream>
#include <QMap>
#include <QStandardPaths>
#include <QStringList>
#include <QToolBar>
#include <QUrl>
#include <QVariant>
#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QValidator>

#include <archive.h>
#include <archive_entry.h>

#include <memory>
#include <type_traits>

#ifndef KWIDGETSADDONS_VERSION
#define KWIDGETSADDONS_VERSION QT_VERSION_CHECK(6, 0, 0)
#endif

// Small source-compatible Qt replacements for the KDE Widgets/Config APIs used
// by the upstream QtCurve editor. This layer is compiled only by the standalone
// Qt6 configurator; the KF6 frontend continues to use the real KDE libraries.

inline QString i18n(const char *text)
{
    return QString::fromUtf8(text);
}

template<typename T, typename... Rest>
inline QString i18n(const char *format, const T &first, const Rest &...rest)
{
    QString result = QString::fromUtf8(format).arg(first);
    ((result = result.arg(rest)), ...);
    return result;
}

inline QString i18nc(const char *, const char *text)
{
    return i18n(text);
}

template<typename T, typename... Rest>
inline QString i18nc(const char *, const char *format, const T &first, const Rest &...rest)
{
    return i18n(format, first, rest...);
}

class KConfigGroup;

class KConfig
{
public:
    enum OpenFlag { SimpleConfig = 0x01, CascadeConfig = 0x02, NoGlobals = 0x04 };

    explicit KConfig(const QString &fileName, OpenFlag = SimpleConfig)
        : fileName_(QFileInfo(fileName).absoluteFilePath())
    {
        QFile file(fileName_);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return;
        QTextStream input(&file);
        QString currentGroup;
        while (!input.atEnd()) {
            const QString line = input.readLine();
            const QString trimmed = line.trimmed();
            if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')) ||
                trimmed.startsWith(QLatin1Char(';')))
                continue;
            if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
                currentGroup = trimmed.mid(1, trimmed.size() - 2).trimmed();
                continue;
            }
            const qsizetype separator = line.indexOf(QLatin1Char('='));
            if (separator <= 0)
                continue;
            const QString key = line.left(separator).trimmed();
            if (!key.isEmpty())
                groups_[currentGroup].insert(key, line.mid(separator + 1));
        }
    }

    bool isConfigWritable(bool) const
    {
        const QFileInfo info(fileName_);
        if (info.exists())
            return info.isFile() && info.isWritable();
        const QFileInfo parent(info.absolutePath());
        return parent.isDir() && parent.isWritable();
    }

    bool sync()
    {
        const QFileInfo info(fileName_);
        if (!QDir().mkpath(info.absolutePath()))
            return false;
        QSaveFile file(fileName_);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
            return false;
        QTextStream output(&file);
        bool firstGroup = true;
        for (auto group = groups_.cbegin(); group != groups_.cend(); ++group) {
            if (!firstGroup)
                output << '\n';
            firstGroup = false;
            if (!group.key().isEmpty())
                output << '[' << group.key() << "]\n";
            for (auto entry = group.value().cbegin(); entry != group.value().cend(); ++entry)
                output << entry.key() << '=' << entry.value() << '\n';
        }
        output.flush();
        return output.status() == QTextStream::Ok && file.commit();
    }

    bool hasGroup(const QString &name) const
    {
        return groups_.contains(name) && !groups_.value(name).isEmpty();
    }

    KConfigGroup group(const QString &name);
    const QString &fileName() const { return fileName_; }

private:
    friend class KConfigGroup;
    QString readValue(const QString &group, const QString &key, bool *found = nullptr) const
    {
        const auto groupIt = groups_.constFind(group);
        if (groupIt == groups_.cend()) {
            if (found) *found = false;
            return {};
        }
        const auto valueIt = groupIt.value().constFind(key);
        if (valueIt == groupIt.value().cend()) {
            if (found) *found = false;
            return {};
        }
        if (found) *found = true;
        return valueIt.value();
    }
    void writeValue(const QString &group, const QString &key, const QString &value)
    {
        groups_[group].insert(key, value);
    }
    void removeValue(const QString &group, const QString &key)
    {
        auto it = groups_.find(group);
        if (it != groups_.end()) {
            it.value().remove(key);
            if (it.value().isEmpty())
                groups_.erase(it);
        }
    }

    QString fileName_;
    QMap<QString, QMap<QString, QString>> groups_;
};

class KConfigGroup
{
public:
    KConfigGroup(KConfig *config, const QString &group) : config_(config), group_(group) {}
    KConfigGroup(KConfig &config, const QString &group) : config_(&config), group_(group) {}

    bool hasKey(const QString &key) const
    {
        bool found = false;
        if (config_)
            config_->readValue(group_, key, &found);
        return found;
    }

    void deleteEntry(const QString &key)
    {
        if (config_)
            config_->removeValue(group_, key);
    }

    template<typename T>
    T readEntry(const QString &key, const T &fallback = T()) const
    {
        if (!config_)
            return fallback;
        bool found = false;
        const QString raw = config_->readValue(group_, key, &found);
        if (!found)
            return fallback;

        if constexpr (std::is_same_v<T, QString>) {
            return raw;
        } else if constexpr (std::is_same_v<T, QStringList>) {
            return raw.split(QLatin1Char(','), Qt::SkipEmptyParts);
        } else if constexpr (std::is_same_v<T, QColor>) {
            const QColor parsed(raw);
            return parsed.isValid() ? parsed : fallback;
        } else if constexpr (std::is_same_v<T, QFont>) {
            QFont font;
            return font.fromString(raw) ? font : fallback;
        } else if constexpr (std::is_same_v<T, bool>) {
            const QString text = raw.trimmed().toLower();
            if (text == QStringLiteral("true") || text == QStringLiteral("yes") || text == QStringLiteral("1"))
                return true;
            if (text == QStringLiteral("false") || text == QStringLiteral("no") || text == QStringLiteral("0"))
                return false;
            return fallback;
        } else if constexpr (std::is_enum_v<T>) {
            bool ok = false;
            const int value = raw.toInt(&ok);
            return ok ? static_cast<T>(value) : fallback;
        } else if constexpr (std::is_integral_v<T>) {
            bool ok = false;
            const qlonglong value = raw.toLongLong(&ok);
            return ok ? static_cast<T>(value) : fallback;
        } else if constexpr (std::is_floating_point_v<T>) {
            bool ok = false;
            const double value = raw.toDouble(&ok);
            return ok ? static_cast<T>(value) : fallback;
        } else {
            return QVariant(raw).value<T>();
        }
    }

    template<typename T>
    void writeEntry(const QString &key, const T &value)
    {
        if (!config_)
            return;
        QString raw;
        if constexpr (std::is_same_v<std::decay_t<T>, const char *> ||
                      std::is_same_v<std::decay_t<T>, char *>)
            raw = value ? QString::fromUtf8(value) : QString();
        else if constexpr (std::is_same_v<T, QString>)
            raw = value;
        else if constexpr (std::is_same_v<T, QStringList>)
            raw = value.join(QLatin1Char(','));
        else if constexpr (std::is_same_v<T, QColor>)
            raw = value.name(QColor::HexRgb);
        else if constexpr (std::is_same_v<T, QFont>)
            raw = value.toString();
        else if constexpr (std::is_same_v<T, bool>)
            raw = value ? QStringLiteral("true") : QStringLiteral("false");
        else if constexpr (std::is_enum_v<T>)
            raw = QString::number(static_cast<int>(value));
        else
            raw = QString::number(value);
        config_->writeValue(group_, key, raw);
    }

private:
    KConfig *config_ = nullptr;
    QString group_;
};

inline KConfigGroup KConfig::group(const QString &name)
{
    return KConfigGroup(this, name);
}

class KSharedConfig
{
public:
    static KConfig &openConfig()
    {
        static KConfig config(QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
                                  .filePath(QStringLiteral("kdeglobals")), KConfig::SimpleConfig);
        return config;
    }
};

class KGuiItem
{
public:
    KGuiItem(const QString &text = QString(), const QString &iconName = QString())
        : text_(text), icon_(QIcon::fromTheme(iconName)) {}

    static void assign(QAbstractButton *button, const KGuiItem &item)
    {
        if (!button)
            return;
        button->setText(item.text_);
        if (!item.icon_.isNull())
            button->setIcon(item.icon_);
    }

    QString text() const { return text_; }
    QIcon icon() const { return icon_; }

private:
    QString text_;
    QIcon icon_;
};

class KStandardGuiItem
{
public:
    static KGuiItem cancel() { return KGuiItem(QObject::tr("Cancel"), QStringLiteral("dialog-cancel")); }
    static KGuiItem overwrite() { return KGuiItem(QObject::tr("Overwrite"), QStringLiteral("document-save")); }
    static KGuiItem del() { return KGuiItem(QObject::tr("Delete"), QStringLiteral("edit-delete")); }
};

class KMessageBox
{
public:
    enum { PrimaryAction = 0, SecondaryAction = 1, Cancel = 2, Yes = QMessageBox::Yes, No = QMessageBox::No };

    static void error(QWidget *parent, const QString &text)
    {
        QMessageBox::critical(parent, QObject::tr("QtCurve"), text);
    }

    static void information(QWidget *parent, const QString &text)
    {
        QMessageBox::information(parent, QObject::tr("QtCurve"), text);
    }

    static int questionYesNo(QWidget *parent, const QString &text, const QString &caption = QString())
    {
        return QMessageBox::question(parent, caption.isEmpty() ? QObject::tr("QtCurve") : caption,
                                     text, QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes
            ? Yes : No;
    }

    static int questionTwoActions(QWidget *parent, const QString &text, const QString &caption,
                                  const KGuiItem &primary, const KGuiItem &secondary)
    {
        return ask(parent, text, caption, primary, secondary, false);
    }

    static int warningTwoActions(QWidget *parent, const QString &text, const QString &caption,
                                 const KGuiItem &primary, const KGuiItem &secondary)
    {
        return ask(parent, text, caption, primary, secondary, false, QMessageBox::Warning);
    }

    static int questionTwoActionsCancel(QWidget *parent, const QString &text, const QString &caption,
                                        const KGuiItem &primary, const KGuiItem &secondary)
    {
        return ask(parent, text, caption, primary, secondary, true);
    }

private:
    static int ask(QWidget *parent, const QString &text, const QString &caption,
                   const KGuiItem &primary, const KGuiItem &secondary, bool withCancel,
                   QMessageBox::Icon icon = QMessageBox::Question)
    {
        QMessageBox box(icon, caption.isEmpty() ? QObject::tr("QtCurve") : caption, text,
                        QMessageBox::NoButton, parent);
        QPushButton *first = box.addButton(primary.text(), QMessageBox::AcceptRole);
        QPushButton *second = box.addButton(secondary.text(), QMessageBox::DestructiveRole);
        if (!primary.icon().isNull()) first->setIcon(primary.icon());
        if (!secondary.icon().isNull()) second->setIcon(secondary.icon());
        QPushButton *cancelButton = nullptr;
        if (withCancel)
            cancelButton = box.addButton(QObject::tr("Cancel"), QMessageBox::RejectRole);
        box.setDefaultButton(first);
        box.exec();
        if (box.clickedButton() == first) return PrimaryAction;
        if (box.clickedButton() == second) return SecondaryAction;
        return withCancel && cancelButton ? Cancel : SecondaryAction;
    }
};

class KStandardAction
{
public:
    enum StandardAction { New, Open, OpenRecent, Save, SaveAs, Revert, Close, Quit,
                          Cut, Copy, Paste, ActionNone };
};

class KActionCollection
{
public:
    void addAction(KStandardAction::StandardAction) {}
};

class KXmlGuiWindow : public QMainWindow
{
public:
    explicit KXmlGuiWindow(QWidget *parent = nullptr) : QMainWindow(parent), toolbar_(addToolBar(QObject::tr("Preview"))) {}
    void setComponentName(const QString &, const QString &) {}
    KActionCollection *actionCollection() { return &actions_; }
    void createGUI() {}
    QToolBar *toolBar() const { return toolbar_; }
    void setCaption(const QString &caption) { setWindowTitle(caption); }

private:
    KActionCollection actions_;
    QToolBar *toolbar_ = nullptr;
};

class KAboutLicense
{
public:
    enum class LicenseKey { LGPL };
};

class KAboutData
{
public:
    KAboutData(const char *, const QString &, const QString &, const QString &,
               KAboutLicense::LicenseKey, const QString &) {}
};

class KCharSelect : public QWidget
{
public:
    explicit KCharSelect(QWidget *parent = nullptr, QWidget * = nullptr) : QWidget(parent)
    {
        auto *layout = new QVBoxLayout(this);
        edit_ = new QLineEdit(this);
        layout->addWidget(edit_);
    }
    void setCurrentChar(QChar value) { edit_->setText(QString(value)); }
    QChar currentChar() const { return edit_->text().isEmpty() ? QChar() : edit_->text().at(0); }
private:
    QLineEdit *edit_ = nullptr;
};

namespace KFile {
enum Mode { File = 0x01, Directory = 0x02, ExistingOnly = 0x04, LocalOnly = 0x08 };
}

class KUrlRequester : public QFrame
{
    Q_OBJECT
public:
    explicit KUrlRequester(QWidget *parent = nullptr) : QFrame(parent)
    {
        auto *layout = new QHBoxLayout(this);
        edit_ = new QLineEdit(this);
        auto *browse = new QPushButton(QObject::tr("Browse..."), this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(edit_, 1);
        layout->addWidget(browse);
        connect(browse, &QPushButton::clicked, this, [this] { browseFile(); });
    }
    QUrl url() const { return QUrl::fromLocalFile(edit_->text()); }
    void setUrl(const QUrl &url) { edit_->setText(url.toLocalFile()); }
    void setUrl(const QString &path) { edit_->setText(path); }
    QLineEdit *lineEdit() const { return edit_; }
    void setMode(int mode) { mode_ = mode; }
    void setMimeTypeFilters(const QStringList &filters) { mimeFilters_ = filters; }
private:
    void browseFile()
    {
        QString selected;
        if (mode_ & KFile::Directory) {
            selected = QFileDialog::getExistingDirectory(this, QObject::tr("Select folder"), edit_->text());
        } else {
            QStringList patterns;
            QMimeDatabase database;
            for (const QString &mimeName : mimeFilters_) {
                const QMimeType mime = database.mimeTypeForName(mimeName);
                if (mime.isValid())
                    patterns.append(mime.globPatterns());
            }
            const QString filter = patterns.isEmpty()
                ? QString() : QObject::tr("Supported files (%1)").arg(patterns.join(QLatin1Char(' ')));
            selected = QFileDialog::getOpenFileName(this, QObject::tr("Select file"), edit_->text(), filter);
        }
        if (!selected.isEmpty())
            edit_->setText(selected);
    }
    QLineEdit *edit_ = nullptr;
    int mode_ = KFile::File;
    QStringList mimeFilters_;
};

class KColorButton : public QPushButton
{
    Q_OBJECT
public:
    explicit KColorButton(QWidget *parent = nullptr) : QPushButton(parent)
    {
        connect(this, &QPushButton::clicked, this, [this] {
            const QColor selected = QColorDialog::getColor(color_, this, QObject::tr("Select color"));
            if (selected.isValid() && selected != color_) {
                setColor(selected);
                emit changed(color_);
            }
        });
    }
    QColor color() const { return color_; }
    void setColor(const QColor &color)
    {
        if (!color.isValid() || color_ == color)
            return;
        color_ = color;
        const QColor foreground = color_.lightness() > 140 ? Qt::black : Qt::white;
        setText(color_.name(QColor::HexRgb).toUpper());
        setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; }")
                          .arg(color_.name(), foreground.name()));
    }
Q_SIGNALS:
    void changed(const QColor &color);
private:
    QColor color_;
};

class KLineEdit : public QLineEdit
{
public:
    using QLineEdit::QLineEdit;
};

class KZip;

class KArchiveDirectory
{
public:
    explicit KArchiveDirectory(KZip *zip) : zip_(zip) {}
    bool copyTo(const QString &destination, bool overwrite = false) const;
private:
    KZip *zip_ = nullptr;
};

class KZip
{
public:
    explicit KZip(const QString &fileName) : fileName_(fileName), directory_(this) {}
    ~KZip() { close(); }

    bool open(QIODevice::OpenMode mode);
    const KArchiveDirectory *directory() const { return reader_ ? &directory_ : nullptr; }
    bool addLocalFile(const QString &source, const QString &archivePath);
    bool close();
    bool extractTo(const QString &destination, bool overwrite);
    QString errorString() const { return error_; }

private:
    QString fileName_;
    QString error_;
    struct archive *reader_ = nullptr;
    struct archive *writer_ = nullptr;
    KArchiveDirectory directory_;
};

inline bool KArchiveDirectory::copyTo(const QString &destination, bool overwrite) const
{
    return zip_ && zip_->extractTo(destination, overwrite);
}

namespace QtCurve {
QDialogButtonBox *createDialogButtonBox(QDialog *dialog);
QString qtcSaveDir();
QIcon loadKIcon(const QString &name);

class InputDialog
{
public:
    static QString getText(QWidget *parent, const QString &title, const QString &label,
                           const QString &text, QValidator *validator = nullptr,
                           bool *ok = nullptr, Qt::WindowFlags flags = {});
};
}

#endif
