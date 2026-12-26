#include "app/file_library.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <new>
#include <stdexcept>
#include <utility>

#include <QCollator>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#include "app/app_settings.h"

namespace {

constexpr qint64 kProgressIntervalMs = 80;
constexpr qsizetype kMaxNameLength = 200; // 与 LibraryStore 的名称规则一致

QString ReadyState()
{
    return QStringLiteral("ready");
}

QString WaitingState()
{
    return QStringLiteral("waiting");
}

QString ImportingState()
{
    return QStringLiteral("importing");
}

QCollator NameCollator()
{
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    return collator;
}

// 调整成符合文件库名称规则的样子，免得只因名称而导入失败
QString StorableFileName(const QString& fileName)
{
    QString name = fileName.trimmed();
    name.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QLatin1Char('\\'), QLatin1Char('_'));
    if (name.size() <= kMaxNameLength) {
        return name;
    }
    const QString extension = name.mid(ExtensionStart(name));
    name.truncate(kMaxNameLength - extension.size());
    if (name.back().isHighSurrogate()) {
        name.chop(1); // 不留下半个字符
    }
    return name + extension;
}

bool HasStepExtension(const QString& fileName)
{
    const QString extension = fileName.mid(ExtensionStart(fileName));
    return extension.compare(QLatin1String(".step"), Qt::CaseInsensitive) == 0
        || extension.compare(QLatin1String(".stp"), Qt::CaseInsensitive) == 0;
}

QString JoinPath(const QList<const FolderRecord*>& path)
{
    QStringList names;
    for (const FolderRecord* folder : path) {
        names.append(folder->name);
    }
    return names.join(QStringLiteral(" / "));
}

} // namespace

// 一次复制。结果由后台线程写，线程结束后界面线程才读
struct FileLibrary::ImportJob {
    std::atomic<bool> cancelRequested{false};
    std::optional<ImportedFile> imported;
    QString errorText;
};

FileLibrary::FileLibrary(const LibraryPaths& paths, const AppSettings* settings, QObject* parent)
    : QObject(parent), m_paths(paths), m_settings(settings)
{
    try {
        m_store = std::make_unique<LibraryStore>(m_paths.dataRoot);
        loadRecords();
        m_cacheBytes = m_store->modelCacheBytes();
    } catch (const std::exception& error) {
        m_store.reset();
        m_unavailableReason = QString::fromUtf8(error.what());
    }
    connect(m_settings, &AppSettings::sortChanged, this, &FileLibrary::refreshFiles);
    refreshAll();
}

FileLibrary::~FileLibrary()
{
    if (m_importWorker) {
        m_importJob->cancelRequested = true;
        m_importWorker->wait();
        delete m_importWorker;
        if (m_importJob->imported) {
            QFile::remove(m_importJob->imported->tempFile); // 复制完了，但来不及登记
        }
    }
}

qint64 FileLibrary::filesBytes() const
{
    qint64 bytes = 0;
    for (const FileRecord& file : m_fileRecords) {
        bytes += file.size;
    }
    return bytes;
}

void FileLibrary::setSearchText(const QString& text)
{
    if (m_searchText != text) {
        m_searchText = text;
        emit searchTextChanged();
        refreshAll();
    }
}

void FileLibrary::openFolder(qint64 id)
{
    if (id != 0 && !findFolder(id)) {
        return;
    }
    m_currentFolderId = id;
    const QList<const FolderRecord*> path = pathTo(id);
    for (const FolderRecord* folder : path) {
        if (folder->id != id) {
            m_expandedFolders.insert(folder->id);
        }
    }
    if (!m_searchText.isEmpty()) {
        m_searchText.clear();
        emit searchTextChanged();
    }
    refreshAll();
}

void FileLibrary::toggleExpanded(qint64 id)
{
    if (!m_expandedFolders.remove(id)) {
        m_expandedFolders.insert(id);
    }
    refreshAll();
}

void FileLibrary::importFiles(const QList<QUrl>& urls)
{
    queueImports(urls, false);
}

void FileLibrary::importAndOpen(const QUrl& url)
{
    queueImports({url}, true);
}

void FileLibrary::queueImports(const QList<QUrl>& urls, bool openWhenDone)
{
    if (m_imports.isEmpty()) {
        m_importFailureCount = 0;
        m_importDuplicateCount = 0;
    }
    for (const QUrl& url : urls) {
        const bool isContentUrl = url.scheme() == QLatin1String("content");
        // 系统按地址的原文核对读取授权，content 地址里的编码字符不能解码
        const QString source = isContentUrl ? url.toString(QUrl::FullyEncoded) : url.toLocalFile();
        const QFileInfo info(source);
        QString name = info.fileName(); // content 地址由 Qt 查询显示名
        if (isContentUrl && name.isEmpty()) {
            name = QStringLiteral("已导入文件.step"); // 无从判断类型，直接尝试
        }
        if (!m_store) {
            reportImportFailure(name, m_unavailableReason);
        } else if (source.isEmpty()) {
            reportImportFailure(url.toDisplayString(), QStringLiteral("只能导入本机上的文件"));
        } else if (!HasStepExtension(name)) {
            reportImportFailure(name, QStringLiteral("不是 STEP 文件（.step 或 .stp）"));
        } else {
            PendingImport pending;
            pending.row.key = -(++m_importSerial);
            pending.row.name = StorableFileName(name);
            pending.row.size = info.size();
            pending.row.state = WaitingState();
            pending.source = source;
            pending.folderId = m_currentFolderId;
            pending.openWhenDone = openWhenDone;
            m_imports.append(pending);
        }
    }
    startNextImport();
    refreshFiles();
}

qint64 FileLibrary::createFolder(qint64 parentId, const QString& name)
{
    qint64 id = 0;
    const bool isCreated = write([&] {
        id = m_store->createFolder(parentId, name);
        m_expandedFolders.insert(parentId); // 让新文件夹在树上看得到
    });
    return isCreated ? id : 0;
}

bool FileLibrary::renameFolder(qint64 id, const QString& name)
{
    return write([&] { m_store->renameFolder(id, name); });
}

bool FileLibrary::deleteFolder(qint64 id)
{
    return write([&] { m_store->deleteFolder(id); });
}

bool FileLibrary::renameFile(qint64 id, const QString& baseName)
{
    return write([&] {
        const QString trimmed = baseName.trimmed();
        if (trimmed.isEmpty()) {
            throw std::runtime_error("名称不能为空"); // 加上扩展名后 LibraryStore 就看不出来了
        }
        const QString oldName = fileName(id);
        m_store->renameFile(id, trimmed + oldName.mid(ExtensionStart(oldName)));
    });
}

bool FileLibrary::moveFile(qint64 id, qint64 folderId)
{
    return write([&] { m_store->moveFile(id, folderId); });
}

bool FileLibrary::deleteFile(qint64 id)
{
    const bool isDeleted = write([&] { m_store->deleteFile(id); });
    refreshUsage(); // 它的模型缓存也删掉了
    return isDeleted;
}

bool FileLibrary::moveFiles(const QList<qint64>& ids, qint64 folderId)
{
    return write([&] {
        for (const qint64 id : ids) {
            m_store->moveFile(id, folderId);
        }
    });
}

bool FileLibrary::deleteFiles(const QList<qint64>& ids)
{
    const bool isDeleted = write([&] {
        for (const qint64 id : ids) {
            m_store->deleteFile(id);
        }
    });
    refreshUsage();
    return isDeleted;
}

bool FileLibrary::clearModelCache()
{
    const bool isCleared = write([&] { m_store->clearModelCache(); });
    refreshUsage();
    return isCleared;
}

QVariantList FileLibrary::allFolders() const
{
    QVariantList folders;
    const auto appendChildren = [&](const auto& self, qint64 parentId, int depth) -> void {
        for (const FolderRecord& folder : m_folderRecords) {
            if (folder.parentId == parentId) {
                folders.append(QVariantMap{{QStringLiteral("folderId"), folder.id},
                                           {QStringLiteral("name"), folder.name},
                                           {QStringLiteral("depth"), depth},
                                           {QStringLiteral("fileCount"), folder.fileCount}});
                self(self, folder.id, depth + 1);
            }
        }
    };
    appendChildren(appendChildren, 0, 0);
    return folders;
}

QUrl FileLibrary::fileUrl(qint64 id) const
{
    const FileRecord* file = findFile(id);
    return file ? QUrl::fromLocalFile(m_paths.storedFile(file->hash)) : QUrl();
}

QString FileLibrary::fileName(qint64 id) const
{
    const FileRecord* file = findFile(id);
    return file ? file->name : QString();
}

QString FileLibrary::thumbnailTarget(qint64 id) const
{
    const FileRecord* file = findFile(id);
    return file && !m_thumbnailHashes.contains(file->hash) ? m_paths.thumbnailFile(file->hash) : QString();
}

void FileLibrary::thumbnailSaved(const QString& pngFile)
{
    m_thumbnailHashes.insert(QFileInfo(pngFile).completeBaseName());
    refreshFiles();
    emit recordsChanged();
}

QList<qint64> FileLibrary::listedFileIds() const
{
    QList<qint64> ids;
    for (const FileRow& row : m_files.records()) {
        if (row.key > 0) { // 还没有登记入库的是负数
            ids.append(row.key);
        }
    }
    return ids;
}

void FileLibrary::refreshUsage()
{
    m_cacheBytes = m_store ? m_store->modelCacheBytes() : 0;
    emit usageChanged();
}

void FileLibrary::clearError()
{
    m_importFailureCount = 0;
    setErrorText(QString());
}

void FileLibrary::clearNotice()
{
    m_importDuplicateCount = 0;
    setNoticeText(QString());
}

template <typename Operation>
bool FileLibrary::write(Operation&& operation)
{
    if (!m_store) {
        setErrorText(m_unavailableReason);
        return false;
    }
    bool isDone = true;
    try {
        operation();
    } catch (const std::exception& error) {
        setErrorText(QString::fromUtf8(error.what()));
        isDone = false;
    }
    // 一次处理多个文件时，出错前的那几个已经生效，所以失败了也要重读
    try {
        loadRecords();
    } catch (const std::exception& error) {
        setErrorText(QString::fromUtf8(error.what()));
        return false;
    }
    refreshAll();
    emit recordsChanged();
    return isDone;
}

void FileLibrary::loadRecords()
{
    QList<FolderRecord> folders = m_store->folders();
    QList<FileRecord> files = m_store->files();

    const QCollator collator = NameCollator();
    std::stable_sort(folders.begin(), folders.end(), [&](const FolderRecord& a, const FolderRecord& b) {
        return collator.compare(a.name, b.name) < 0;
    });

    // 当前文件夹被删时退到还存在的最近一级上级。旧的上级关系只有替换之前才查得到
    QList<qint64> currentPath;
    for (const FolderRecord* folder : pathTo(m_currentFolderId)) {
        currentPath.append(folder->id);
    }
    m_folderRecords = std::move(folders);
    m_fileRecords = std::move(files);
    while (!currentPath.isEmpty() && !findFolder(currentPath.last())) {
        currentPath.removeLast();
    }
    m_currentFolderId = currentPath.isEmpty() ? 0 : currentPath.last();
    for (PendingImport& pending : m_imports) {
        if (!findFolder(pending.folderId)) {
            pending.folderId = 0; // 登记时也会按未归类处理
        }
    }

    m_thumbnailHashes.clear();
    const QStringList thumbnails = QDir(m_paths.thumbnailsDir).entryList({QStringLiteral("*.png")}, QDir::Files);
    for (const QString& thumbnail : thumbnails) {
        m_thumbnailHashes.insert(QFileInfo(thumbnail).completeBaseName());
    }
}

void FileLibrary::refreshAll()
{
    QHash<qint64, QList<const FolderRecord*>> children; // 沿用 m_folderRecords 的顺序
    for (const FolderRecord& folder : std::as_const(m_folderRecords)) {
        children[folder.parentId].append(&folder);
    }
    const auto makeRow = [&](const FolderRecord& folder, int depth) {
        FolderRow row;
        row.key = folder.id;
        row.name = folder.name;
        row.depth = depth;
        row.hasChildren = children.contains(folder.id);
        row.expanded = row.hasChildren && m_expandedFolders.contains(folder.id);
        row.fileCount = folder.fileCount;
        return row;
    };

    QList<FolderRow> tree;
    const auto appendChildren = [&](const auto& self, qint64 parentId, int depth) -> void {
        const QList<const FolderRecord*> folders = children.value(parentId);
        for (const FolderRecord* folder : folders) {
            tree.append(makeRow(*folder, depth));
            if (tree.last().expanded) {
                self(self, folder->id, depth + 1);
            }
        }
    };
    appendChildren(appendChildren, 0, 0);

    QList<FolderRow> subfolders;
    if (m_searchText.trimmed().isEmpty()) {
        const QList<const FolderRecord*> folders = children.value(m_currentFolderId);
        for (const FolderRecord* folder : folders) {
            subfolders.append(makeRow(*folder, 0));
        }
    }

    QVariantList currentPath;
    for (const FolderRecord* folder : pathTo(m_currentFolderId)) {
        currentPath.append(QVariantMap{{QStringLiteral("folderId"), folder->id},
                                         {QStringLiteral("name"), folder->name}});
    }

    m_folderTree.setRecords(tree);
    m_subfolders.setRecords(subfolders);
    refreshFiles();
    if (m_currentPath != currentPath) { // 位置变了，或者路径上的文件夹改了名
        m_currentPath = currentPath;
        emit currentFolderChanged();
    }
    emit usageChanged();
}

void FileLibrary::refreshFiles()
{
    const QString search = m_searchText.trimmed();
    const auto isShown = [&](const QString& name, qint64 folderId) {
        return search.isEmpty() ? m_currentFolderId == 0 || folderId == m_currentFolderId
                                : name.contains(search, Qt::CaseInsensitive);
    };

    QList<const FileRecord*> shown;
    for (const FileRecord& file : std::as_const(m_fileRecords)) {
        if (isShown(file.name, file.folderId)) {
            shown.append(&file);
        }
    }
    const QCollator collator = NameCollator();
    const QString sortKey = m_settings->sortKey();
    const auto isBefore = [&](const FileRecord* a, const FileRecord* b) {
        if (sortKey == QLatin1String("time") && a->importedAt != b->importedAt) {
            return a->importedAt < b->importedAt;
        }
        if (sortKey == QLatin1String("size") && a->size != b->size) {
            return a->size < b->size;
        }
        const int order = collator.compare(a->name, b->name);
        return order != 0 ? order < 0 : a->id < b->id;
    };
    const bool isDescending = m_settings->sortDescending();
    std::sort(shown.begin(), shown.end(), [&](const FileRecord* a, const FileRecord* b) {
        return isDescending ? isBefore(b, a) : isBefore(a, b);
    });

    QList<FileRow> rows;
    for (const PendingImport& pending : std::as_const(m_imports)) {
        if (isShown(pending.row.name, pending.folderId)) {
            rows.append(pending.row);
            rows.last().folderPath = JoinPath(pathTo(pending.folderId));
        }
    }
    for (const FileRecord* file : std::as_const(shown)) {
        FileRow row;
        row.key = file->id;
        row.name = file->name;
        row.size = file->size;
        row.importedAt = file->importedAt;
        row.thumbnailUrl = thumbnailUrl(*file);
        row.state = ReadyState();
        row.folderPath = JoinPath(pathTo(file->folderId));
        rows.append(row);
    }
    m_files.setRecords(rows);
}

const FileRecord* FileLibrary::findFile(qint64 id) const
{
    const auto found = std::find_if(m_fileRecords.cbegin(), m_fileRecords.cend(),
                                    [id](const FileRecord& file) { return file.id == id; });
    return found == m_fileRecords.cend() ? nullptr : &*found;
}

QUrl FileLibrary::thumbnailUrl(const FileRecord& file) const
{
    return m_thumbnailHashes.contains(file.hash) ? QUrl::fromLocalFile(m_paths.thumbnailFile(file.hash)) : QUrl();
}

const FolderRecord* FileLibrary::findFolder(qint64 id) const
{
    const auto found = std::find_if(m_folderRecords.cbegin(), m_folderRecords.cend(),
                                    [id](const FolderRecord& folder) { return folder.id == id; });
    return found == m_folderRecords.cend() ? nullptr : &*found;
}

QList<const FolderRecord*> FileLibrary::pathTo(qint64 folderId) const
{
    QList<const FolderRecord*> path;
    for (const FolderRecord* folder = findFolder(folderId); folder; folder = findFolder(folder->parentId)) {
        path.prepend(folder);
    }
    return path;
}

void FileLibrary::setErrorText(const QString& text)
{
    if (m_errorText != text) {
        m_errorText = text;
        emit errorTextChanged();
    }
}

void FileLibrary::setNoticeText(const QString& text)
{
    if (m_noticeText != text) {
        m_noticeText = text;
        emit noticeTextChanged();
    }
}

void FileLibrary::startNextImport()
{
    if (m_importWorker || m_imports.isEmpty()) {
        return;
    }
    m_imports.first().row.state = ImportingState();
    const auto job = std::make_shared<ImportJob>();
    m_importJob = job;

    // 析构函数会等线程结束，所以线程里可以直接向本对象投递
    const auto sendProgress = [this, sinceSent = QElapsedTimer()](double progress) mutable {
        if (sinceSent.isValid() && sinceSent.elapsed() < kProgressIntervalMs) {
            return;
        }
        sinceSent.start();
        QMetaObject::invokeMethod(this, [this, progress] { showImportProgress(progress); }, Qt::QueuedConnection);
    };
    m_importWorker = QThread::create(
        [job, sendProgress, source = m_imports.first().source, filesDir = m_paths.filesDir] {
            try {
                job->imported = CopyForImport(source, filesDir, sendProgress, job->cancelRequested);
            } catch (const ImportCancelled&) {
                // 只有析构时才取消，结果没有人看
            } catch (const std::bad_alloc&) {
                job->errorText = QStringLiteral("内存不足");
            } catch (const std::exception& error) {
                job->errorText = QString::fromUtf8(error.what());
            } catch (...) {
                job->errorText = QStringLiteral("发生未知错误");
            }
        });
    // 与进度排在同一个事件队列里，所以在最后一次进度之后处理
    connect(m_importWorker, &QThread::finished, this, [this, job] { finishImport(*job); });
    connect(m_importWorker, &QThread::finished, m_importWorker, &QObject::deleteLater);
    m_importWorker->start();
}

void FileLibrary::showImportProgress(double progress)
{
    PendingImport& current = m_imports.first();
    current.row.progress = progress;
    FileRow row = current.row;
    row.folderPath = JoinPath(pathTo(current.folderId));
    m_files.updateRecord(row);
}

void FileLibrary::finishImport(ImportJob& job)
{
    m_importWorker = nullptr;
    const PendingImport finished = m_imports.takeFirst();

    std::optional<FileRecord> record;
    bool isAdded = false;
    QString failure = job.errorText;
    if (job.imported) {
        try {
            record = m_store->addImportedFile(*job.imported, finished.row.name, finished.folderId, &isAdded);
            loadRecords();
        } catch (const std::exception& error) {
            failure = QString::fromUtf8(error.what());
        }
    }
    startNextImport();
    refreshAll();
    if (isAdded) {
        emit recordsChanged();
    }

    if (!failure.isEmpty()) {
        reportImportFailure(finished.row.name, failure);
        return;
    }
    if (!isAdded) {
        ++m_importDuplicateCount;
        setNoticeText(m_importDuplicateCount > 1
                          ? QStringLiteral("有 %1 个文件已在文件库中").arg(m_importDuplicateCount)
                          : record->name == finished.row.name
                          ? QStringLiteral("“%1”已在文件库中").arg(record->name)
                          : QStringLiteral("“%1”已在文件库中，名为“%2”").arg(finished.row.name, record->name));
    }
    emit importFinished(record->id, isAdded);
    if (finished.openWhenDone) {
        emit openRequested(record->id);
    }
}

void FileLibrary::reportImportFailure(const QString& name, const QString& reason)
{
    ++m_importFailureCount;
    const QString failure = QStringLiteral("无法导入“%1”：%2").arg(name, reason);
    setErrorText(m_importFailureCount > 1
                     ? QStringLiteral("有 %1 个文件没有导入。最后一个：%2").arg(m_importFailureCount).arg(failure)
                     : failure);
    emit importFailed(name, reason);
}
