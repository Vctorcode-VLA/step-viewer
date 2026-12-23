#include "app/library_list_models.h"

namespace {

// 卡片用的短日期
QString ShortDate(const QDateTime& time)
{
    const QDate today = QDate::currentDate();
    if (time.date() == today) {
        return time.toString(QStringLiteral("今天 HH:mm"));
    }
    return time.toString(time.date().year() == today.year() ? QStringLiteral("M月d日")
                                                            : QStringLiteral("yyyy年M月d日"));
}

} // namespace

bool FolderRow::operator==(const FolderRow& other) const
{
    return key == other.key && name == other.name && depth == other.depth && hasChildren == other.hasChildren
        && expanded == other.expanded && fileCount == other.fileCount;
}

QVariant FolderRow::value(int role) const
{
    switch (role) {
    case FolderIdRole:
        return key;
    case NameRole:
        return name;
    case DepthRole:
        return depth;
    case HasChildrenRole:
        return hasChildren;
    case ExpandedRole:
        return expanded;
    case FileCountRole:
        return fileCount;
    }
    return {};
}

QHash<int, QByteArray> FolderRow::roleNames()
{
    return {{FolderIdRole, "folderId"},       {NameRole, "name"},         {DepthRole, "depth"},
            {HasChildrenRole, "hasChildren"}, {ExpandedRole, "expanded"}, {FileCountRole, "fileCount"}};
}

bool FileRow::operator==(const FileRow& other) const
{
    return key == other.key && name == other.name && size == other.size && importedAt == other.importedAt
        && thumbnailUrl == other.thumbnailUrl && state == other.state && progress == other.progress
        && folderPath == other.folderPath;
}

QVariant FileRow::value(int role) const
{
    switch (role) {
    case FileIdRole:
        return qMax(key, qint64(0));
    case NameRole:
        return name;
    case BaseNameRole:
        return name.left(ExtensionStart(name));
    case ExtensionRole:
        return name.mid(ExtensionStart(name));
    case SizeRole:
        return size;
    case SizeTextRole:
        return FormatSize(size);
    case ImportedAtRole:
        return importedAt;
    case DateTextRole:
        return importedAt.isValid() ? ShortDate(importedAt) : QString();
    case DateTimeTextRole:
        return importedAt.isValid() ? importedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString();
    case ThumbnailUrlRole:
        return thumbnailUrl;
    case StateRole:
        return state;
    case ProgressRole:
        return progress;
    case FolderPathRole:
        return folderPath;
    }
    return {};
}

QHash<int, QByteArray> FileRow::roleNames()
{
    return {{FileIdRole, "fileId"},
            {NameRole, "name"},
            {BaseNameRole, "baseName"},
            {ExtensionRole, "extension"},
            {SizeRole, "size"},
            {SizeTextRole, "sizeText"},
            {ImportedAtRole, "importedAt"},
            {DateTextRole, "dateText"},
            {DateTimeTextRole, "dateTimeText"},
            {ThumbnailUrlRole, "thumbnailUrl"},
            {StateRole, "state"},
            {ProgressRole, "progress"},
            {FolderPathRole, "folderPath"}};
}

QString FormatSize(qint64 bytes)
{
    constexpr double kKilobyte = 1024.0;
    constexpr double kMegabyte = 1024.0 * kKilobyte;
    constexpr double kGigabyte = 1024.0 * kMegabyte;
    const double size = double(bytes);
    if (size < kMegabyte) {
        // 不足 1 KB 的按 1 KB 显示，只有空的才显示 0
        return QStringLiteral("%1 KB").arg((bytes + 1023) / 1024);
    }
    if (size < 100.0 * kMegabyte) {
        return QStringLiteral("%1 MB").arg(size / kMegabyte, 0, 'f', 1);
    }
    if (size < kGigabyte) {
        return QStringLiteral("%1 MB").arg(size / kMegabyte, 0, 'f', 0);
    }
    return QStringLiteral("%1 GB").arg(size / kGigabyte, 0, 'f', 2);
}

qsizetype ExtensionStart(const QString& fileName)
{
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? fileName.size() : dot;
}
