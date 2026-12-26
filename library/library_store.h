#pragma once

#include <memory>

#include <QDateTime>
#include <QList>
#include <QString>

#include "library/file_import.h"
#include "library/library_paths.h"
#include "library/machining_store.h"

struct FolderRecord {
    qint64 id = 0;
    qint64 parentId = 0; // 0 = 顶层
    QString name;
    int fileCount = 0; // 直接属于它的文件数
};

struct FileRecord {
    qint64 id = 0;
    qint64 folderId = 0; // 0 = 未归类
    QString name;
    qint64 size = 0;
    QDateTime importedAt;
    QString hash;
};

// 只在创建它的线程（界面线程）里使用。出错时抛 std::runtime_error，what() 是可以直接显示的中文原因。
class LibraryStore {
public:
    // 建目录、打开数据库、建表、清理导入临时文件
    explicit LibraryStore(const QString& dataRoot);
    ~LibraryStore();

    const LibraryPaths& paths() const { return m_paths; }

    QList<FolderRecord> folders() const;
    QList<FileRecord> files() const;
    qint64 createFolder(qint64 parentId, const QString& name);
    void renameFolder(qint64 id, const QString& name);
    void deleteFolder(qint64 id); // 子文件夹一并删除；其中的文件变为未归类

    // 登记 CopyForImport 的结果：临时文件改名为 files/<哈希>.step。内容已在库中时删掉临时文件，
    // 返回已有的记录，*added 为 false。
    FileRecord addImportedFile(const ImportedFile& imported, const QString& name, qint64 folderId, bool* added);
    void renameFile(qint64 id, const QString& name);
    void moveFile(qint64 id, qint64 folderId);
    void deleteFile(qint64 id); // 连同 files、thumbnails、cache/models 下以它的哈希命名的文件

    qint64 filesBytes() const;      // 库里各文件大小之和
    qint64 modelCacheBytes() const; // cache/models 下文件大小之和
    void clearModelCache();

    MachiningStore& machining(); // 加工区，与文件库共用数据库连接

private:
    LibraryPaths m_paths;
    std::unique_ptr<LibraryDatabase> m_database;
    std::unique_ptr<MachiningStore> m_machining; // 声明在连接之后，析构时先销毁
};
