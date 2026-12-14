#include "qt_compat.h"

#include <QFormLayout>
#include <QInputDialog>
#include <QTextStream>
#include <QValidator>

bool KZip::open(QIODevice::OpenMode mode)
{
    close();
    error_.clear();
    if (mode.testFlag(QIODevice::ReadOnly)) {
        reader_ = archive_read_new();
        if (!reader_) {
            error_ = QObject::tr("Cannot allocate ZIP reader.");
            return false;
        }
        if (archive_read_support_filter_all(reader_) != ARCHIVE_OK ||
            archive_read_support_format_zip(reader_) != ARCHIVE_OK) {
            error_ = QString::fromLocal8Bit(archive_error_string(reader_));
            archive_read_free(reader_);
            reader_ = nullptr;
            return false;
        }
        const QByteArray path = QFile::encodeName(fileName_);
        if (archive_read_open_filename(reader_, path.constData(), 10240) != ARCHIVE_OK) {
            error_ = QString::fromLocal8Bit(archive_error_string(reader_));
            archive_read_free(reader_);
            reader_ = nullptr;
            return false;
        }
        return true;
    }
    if (mode.testFlag(QIODevice::WriteOnly)) {
        writer_ = archive_write_new();
        if (!writer_) {
            error_ = QObject::tr("Cannot allocate ZIP writer.");
            return false;
        }
        if (archive_write_set_format_zip(writer_) != ARCHIVE_OK ||
            archive_write_add_filter_none(writer_) != ARCHIVE_OK) {
            error_ = QString::fromLocal8Bit(archive_error_string(writer_));
            archive_write_free(writer_);
            writer_ = nullptr;
            return false;
        }
        const QByteArray path = QFile::encodeName(fileName_);
        if (archive_write_open_filename(writer_, path.constData()) != ARCHIVE_OK) {
            error_ = QString::fromLocal8Bit(archive_error_string(writer_));
            archive_write_free(writer_);
            writer_ = nullptr;
            return false;
        }
        return true;
    }
    error_ = QObject::tr("Unsupported archive open mode.");
    return false;
}

bool KZip::addLocalFile(const QString &source, const QString &archivePath)
{
    if (!writer_) {
        error_ = QObject::tr("ZIP archive is not open for writing.");
        return false;
    }
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        error_ = input.errorString();
        return false;
    }
    struct archive_entry *entry = archive_entry_new();
    const QByteArray name = archivePath.toUtf8();
    archive_entry_set_pathname(entry, name.constData());
    archive_entry_set_filetype(entry, AE_IFREG);
    archive_entry_set_perm(entry, 0644);
    archive_entry_set_size(entry, input.size());
    if (archive_write_header(writer_, entry) != ARCHIVE_OK) {
        error_ = QString::fromLocal8Bit(archive_error_string(writer_));
        archive_entry_free(entry);
        return false;
    }
    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    while (!input.atEnd()) {
        const qint64 count = input.read(buffer.data(), buffer.size());
        if (count < 0) {
            error_ = input.errorString();
            archive_entry_free(entry);
            return false;
        }
        qint64 written = 0;
        while (written < count) {
            const la_ssize_t chunk = archive_write_data(writer_, buffer.constData() + written,
                                                        size_t(count - written));
            if (chunk <= 0) {
                error_ = QString::fromLocal8Bit(archive_error_string(writer_));
                archive_entry_free(entry);
                return false;
            }
            written += chunk;
        }
    }
    if (archive_write_finish_entry(writer_) != ARCHIVE_OK) {
        error_ = QString::fromLocal8Bit(archive_error_string(writer_));
        archive_entry_free(entry);
        return false;
    }
    archive_entry_free(entry);
    return true;
}

bool KZip::extractTo(const QString &destination, bool overwrite)
{
    if (!reader_) {
        error_ = QObject::tr("ZIP archive is not open for reading.");
        return false;
    }
    if (!QDir().mkpath(destination)) {
        error_ = QObject::tr("Cannot create extraction directory: %1").arg(destination);
        return false;
    }
    struct archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(reader_, &entry)) == ARCHIVE_OK) {
        const char *rawName = archive_entry_pathname(entry);
        if (!rawName)
            continue;
        QString relative = QDir::cleanPath(QString::fromUtf8(rawName));
        if (relative.isEmpty() || relative == QStringLiteral(".") ||
            relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../")) ||
            QDir::isAbsolutePath(relative)) {
            error_ = QObject::tr("Unsafe path in ZIP archive: %1").arg(QString::fromUtf8(rawName));
            return false;
        }
        const QString target = QDir(destination).filePath(relative);
        const QFileInfo targetInfo(target);
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            if (!QDir().mkpath(target)) {
                error_ = QObject::tr("Cannot create directory: %1").arg(target);
                return false;
            }
            archive_read_data_skip(reader_);
            continue;
        }
        if (!QDir().mkpath(targetInfo.absolutePath())) {
            error_ = QObject::tr("Cannot create directory: %1").arg(targetInfo.absolutePath());
            return false;
        }
        if (targetInfo.exists() && !overwrite) {
            archive_read_data_skip(reader_);
            continue;
        }
        QFile output(target);
        if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            error_ = output.errorString();
            return false;
        }
        QByteArray buffer(64 * 1024, Qt::Uninitialized);
        la_ssize_t count = 0;
        while ((count = archive_read_data(reader_, buffer.data(), size_t(buffer.size()))) > 0) {
            if (output.write(buffer.constData(), count) != count) {
                error_ = output.errorString();
                return false;
            }
        }
        if (count < 0) {
            error_ = QString::fromLocal8Bit(archive_error_string(reader_));
            return false;
        }
    }
    if (status != ARCHIVE_EOF) {
        error_ = QString::fromLocal8Bit(archive_error_string(reader_));
        return false;
    }
    return true;
}

bool KZip::close()
{
    bool success = true;
    if (reader_) {
        if (archive_read_close(reader_) != ARCHIVE_OK) {
            error_ = QString::fromLocal8Bit(archive_error_string(reader_));
            success = false;
        }
        archive_read_free(reader_);
        reader_ = nullptr;
    }
    if (writer_) {
        if (archive_write_close(writer_) != ARCHIVE_OK) {
            error_ = QString::fromLocal8Bit(archive_error_string(writer_));
            success = false;
        }
        archive_write_free(writer_);
        writer_ = nullptr;
    }
    return success;
}

namespace QtCurve {

QDialogButtonBox *createDialogButtonBox(QDialog *dialog)
{
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    QObject::connect(box, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return box;
}

QString qtcSaveDir()
{
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
                             .filePath(QStringLiteral("QtCurve/"));
    QDir().mkpath(path);
    return QDir::cleanPath(path) + QLatin1Char('/');
}

QIcon loadKIcon(const QString &name)
{
    return QIcon::fromTheme(name);
}

QString InputDialog::getText(QWidget *parent, const QString &title, const QString &label,
                             const QString &text, QValidator *validator, bool *ok,
                             Qt::WindowFlags flags)
{
    QInputDialog dialog(parent, flags);
    dialog.setWindowTitle(title);
    dialog.setLabelText(label);
    dialog.setTextValue(text);
    if (validator) {
        if (auto *edit = dialog.findChild<QLineEdit *>())
            edit->setValidator(validator);
    }
    const bool accepted = dialog.exec() == QDialog::Accepted;
    if (ok)
        *ok = accepted;
    return accepted ? dialog.textValue() : QString();
}

} // namespace QtCurve
