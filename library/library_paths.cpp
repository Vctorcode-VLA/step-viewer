#include "library/library_paths.h"

#include <QDir>

LibraryPaths::LibraryPaths(const QString& root)
    : dataRoot(QDir::cleanPath(QDir(root).absolutePath())),
      databaseFile(QDir(dataRoot).filePath(QStringLiteral("library.sqlite"))),
      filesDir(QDir(dataRoot).filePath(QStringLiteral("files"))),
      thumbnailsDir(QDir(dataRoot).filePath(QStringLiteral("thumbnails"))),
      modelCacheDir(QDir(dataRoot).filePath(QStringLiteral("cache/models")))
{
}

QString LibraryPaths::storedFile(const QString& hash) const
{
    return QDir(filesDir).filePath(hash + QStringLiteral(".step"));
}

QString LibraryPaths::thumbnailFile(const QString& hash) const
{
    return QDir(thumbnailsDir).filePath(hash + QStringLiteral(".png"));
}

QString LibraryPaths::modelCacheFile(const QString& hash) const
{
    return QDir(modelCacheDir).filePath(hash + QStringLiteral(".stepcache"));
}
