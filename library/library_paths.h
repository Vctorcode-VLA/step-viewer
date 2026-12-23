#pragma once

#include <QString>

// 数据目录里各项内容的位置。hash 是文件内容的 SHA-256（小写十六进制），这三种文件都用它命名
struct LibraryPaths {
    explicit LibraryPaths(const QString& dataRoot);

    QString dataRoot;
    QString databaseFile;
    QString filesDir;
    QString thumbnailsDir;
    QString modelCacheDir;

    QString storedFile(const QString& hash) const;
    QString thumbnailFile(const QString& hash) const;
    QString modelCacheFile(const QString& hash) const;
};
