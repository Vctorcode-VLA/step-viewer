// 界面用的文件库：把 LibraryStore 里的文件夹和文件整理成列表模型，在后台线程里导入文件。
// 只在界面线程里使用。数据目录或数据库打不开时 available 为 false，列表为空，写操作一律失败。
#pragma once

#include <memory>
#include <optional>

#include <QAbstractItemModel>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include "app/library_list_models.h"
#include "library/library_store.h"

class AppSettings;
class QThread;

class FileLibrary : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("由 main.cpp 创建")
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString unavailableReason READ unavailableReason CONSTANT)

    // 当前可见的文件夹，按树的先序排列
    Q_PROPERTY(QAbstractItemModel* folderTree READ folderTree CONSTANT)
    // 当前位置的直接子文件夹；搜索时为空
    Q_PROPERTY(QAbstractItemModel* subfolders READ subfolders CONSTANT)
    // 当前位置或搜索到的文件。正在导入和等待导入的排在最前，其余按 AppSettings 的方式排序
    Q_PROPERTY(QAbstractItemModel* files READ files CONSTANT)

    Q_PROPERTY(qint64 currentFolderId READ currentFolderId NOTIFY currentFolderChanged) // 0 = 全部文件
    // 从顶层到当前文件夹，每项有 folderId 和 name；“全部文件”时为空
    Q_PROPERTY(QVariantList currentPath READ currentPath NOTIFY currentFolderChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)

    Q_PROPERTY(int totalFileCount READ totalFileCount NOTIFY usageChanged)
    Q_PROPERTY(qint64 filesBytes READ filesBytes NOTIFY usageChanged)
    // 打开文件会写缓存，这里不会自动知道，界面要用到时先调用 refreshUsage()
    Q_PROPERTY(qint64 cacheBytes READ cacheBytes NOTIFY usageChanged)

    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)
    Q_PROPERTY(QString noticeText READ noticeText NOTIFY noticeTextChanged)

public:
    // settings 要比本对象存在得久
    FileLibrary(const LibraryPaths& paths, const AppSettings* settings, QObject* parent = nullptr);
    ~FileLibrary() override; // 取消正在进行的导入并等它停下

    bool available() const { return m_store != nullptr; }
    QString unavailableReason() const { return m_unavailableReason; }
    QAbstractItemModel* folderTree() { return &m_folderTree; }
    QAbstractItemModel* subfolders() { return &m_subfolders; }
    QAbstractItemModel* files() { return &m_files; }
    qint64 currentFolderId() const { return m_currentFolderId; }
    QVariantList currentPath() const { return m_currentPath; }
    QString searchText() const { return m_searchText; }
    void setSearchText(const QString& text);
    int totalFileCount() const { return int(m_fileRecords.size()); }
    qint64 filesBytes() const;
    qint64 cacheBytes() const { return m_cacheBytes; }
    QString errorText() const { return m_errorText; }
    QString noticeText() const { return m_noticeText; }

    // 以下三个给 MachiningZones 用。返回的指针在下次重读记录之前有效
    LibraryStore* store() { return m_store.get(); } // 不可用时为空
    const FileRecord* findFile(qint64 id) const;    // 没有时为空
    QUrl thumbnailUrl(const FileRecord& file) const; // 没有缩略图时为空

    // 切换位置，同时结束搜索，并在树上展开它的各级上级
    Q_INVOKABLE void openFolder(qint64 id);
    Q_INVOKABLE void toggleExpanded(qint64 id);

    // 排队导入到当前文件夹。每个文件的结果由 importFinished 或 importFailed 给出，
    // 类型不对等不必读文件就知道的失败在返回前发出
    Q_INVOKABLE void importFiles(const QList<QUrl>& urls);
    // 同 importFiles，只导入一个；成功（包括内容已在库中）后另外发 openRequested。用于从外部交来要看的文件
    Q_INVOKABLE void importAndOpen(const QUrl& url);

    // 写操作：失败时返回 false（createFolder 返回 0），原因在 errorText 里
    Q_INVOKABLE qint64 createFolder(qint64 parentId, const QString& name); // 返回新文件夹的 id
    Q_INVOKABLE bool renameFolder(qint64 id, const QString& name);
    Q_INVOKABLE bool deleteFolder(qint64 id); // 其中的文件变为未归类
    Q_INVOKABLE bool renameFile(qint64 id, const QString& baseName); // 扩展名保持不变
    Q_INVOKABLE bool moveFile(qint64 id, qint64 folderId);
    Q_INVOKABLE bool deleteFile(qint64 id);
    // 一次处理多个文件（文件库的多选）。中途出错时前面的已经生效，原因在 errorText 里
    Q_INVOKABLE bool moveFiles(const QList<qint64>& ids, qint64 folderId);
    Q_INVOKABLE bool deleteFiles(const QList<qint64>& ids);
    Q_INVOKABLE bool clearModelCache();

    // 全部文件夹，按树的先序排列，不受树上展开状态影响。每项有 folderId、name、depth 和 fileCount
    Q_INVOKABLE QVariantList allFolders() const;

    // 以下几个在文件不存在时返回空值
    Q_INVOKABLE QUrl fileUrl(qint64 id) const;
    Q_INVOKABLE QString fileName(qint64 id) const;
    Q_INVOKABLE QString thumbnailTarget(qint64 id) const; // 缩略图该存到哪里；已有缩略图时返回空串
    Q_INVOKABLE void thumbnailSaved(const QString& pngFile);
    // 文件是否在 files 当前列出的范围里
    Q_INVOKABLE bool isListed(qint64 id) const { return m_files.contains(id); }
    // files 当前列出的、已经在库里的文件，按显示的顺序。用于按住 Shift 选一段
    Q_INVOKABLE QList<qint64> listedFileIds() const;

    Q_INVOKABLE void refreshUsage();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearNotice();
    Q_INVOKABLE QString formatSize(qint64 bytes) const { return FormatSize(bytes); }

signals:
    void recordsChanged(); // 文件夹、文件的记录或缩略图变了，列表已经刷新
    void currentFolderChanged();
    void searchTextChanged();
    void usageChanged();
    void errorTextChanged();
    void noticeTextChanged();
    // added 为 false 表示内容已在库中，fileId 是已有的那条
    void importFinished(qint64 fileId, bool added);
    void importFailed(const QString& name, const QString& reason);
    void openRequested(qint64 fileId); // importAndOpen 的文件已经在库里，要求显示它

private:
    struct PendingImport {
        FileRow row;
        QString source; // 本机路径，或安卓的 content:// 地址原文
        qint64 folderId = 0;
        bool openWhenDone = false;
    };
    struct ImportJob;

    template <typename Operation>
    bool write(Operation&& operation);
    void loadRecords(); // 出错时抛异常，原有的记录不变
    void refreshAll();
    void refreshFiles();
    const FolderRecord* findFolder(qint64 id) const;
    QList<const FolderRecord*> pathTo(qint64 folderId) const; // 从顶层到这个文件夹
    void setErrorText(const QString& text);
    void setNoticeText(const QString& text);

    void queueImports(const QList<QUrl>& urls, bool openWhenDone);
    void startNextImport();
    void showImportProgress(double progress);
    void finishImport(ImportJob& job);
    void reportImportFailure(const QString& name, const QString& reason);

    const LibraryPaths m_paths;
    const AppSettings* const m_settings;
    std::unique_ptr<LibraryStore> m_store; // 打不开时为空
    QString m_unavailableReason;

    QList<FolderRecord> m_folderRecords; // 按名称排序
    QList<FileRecord> m_fileRecords;
    QSet<QString> m_thumbnailHashes; // 已有缩略图的文件内容
    qint64 m_cacheBytes = 0;

    RecordListModel<FolderRow> m_folderTree;
    RecordListModel<FolderRow> m_subfolders;
    RecordListModel<FileRow> m_files;
    QSet<qint64> m_expandedFolders;
    qint64 m_currentFolderId = 0;
    QVariantList m_currentPath;
    QString m_searchText;
    QString m_errorText;
    QString m_noticeText;

    // 一次只有一个后台线程，处理队列的第一项；它结束并登记入库后才开始下一项
    QList<PendingImport> m_imports;
    QThread* m_importWorker = nullptr;
    std::shared_ptr<ImportJob> m_importJob;
    qint64 m_importSerial = 0;
    // 这一批导入里的失败数和重复数，提示只有一行，多于一个时改为报数量
    int m_importFailureCount = 0;
    int m_importDuplicateCount = 0;
};
