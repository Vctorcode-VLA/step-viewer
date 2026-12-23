#include "library/library_store.h"

#include <atomic>
#include <stdexcept>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

constexpr int kSchemaVersion = 1;
constexpr qsizetype kMaxNameLength = 200;

[[noreturn]] void Throw(const QString& reason)
{
    throw std::runtime_error(reason.toStdString());
}

[[noreturn]] void ThrowDatabaseError(const QSqlError& error)
{
    Throw(QStringLiteral("文件库数据库出错：") + error.text());
}

// 接口上的 0（顶层、未归类）在数据库里是 NULL
QVariant IdValue(qint64 id)
{
    return id == 0 ? QVariant() : QVariant(id);
}

QString ValidatedName(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        Throw(QStringLiteral("名称不能为空"));
    }
    if (trimmed.size() > kMaxNameLength) {
        Throw(QStringLiteral("名称不能超过 %1 个字符").arg(kMaxNameLength));
    }
    if (trimmed.contains(QLatin1Char('/')) || trimmed.contains(QLatin1Char('\\'))) {
        Throw(QStringLiteral("名称不能包含 / 或 \\"));
    }
    return trimmed;
}

} // namespace

// 一个数据库连接。析构时关闭并注销，构造 LibraryStore 中途抛错时也一样
class LibraryStore::Database {
public:
    explicit Database(const QString& file)
    {
        static std::atomic<quint64> serial{0};
        m_name = QStringLiteral("step_library_%1").arg(++serial);
        m_connection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name);
        m_connection.setDatabaseName(file);
    }

    ~Database()
    {
        m_connection.close();
        m_connection = QSqlDatabase(); // removeDatabase 要求没有别的副本
        QSqlDatabase::removeDatabase(m_name);
    }

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void open()
    {
        if (!m_connection.open()) {
            ThrowDatabaseError(m_connection.lastError());
        }
    }

    QSqlQuery run(const QString& sql, const QVariantList& values = {}) const
    {
        QSqlQuery query(m_connection);
        if (!query.prepare(sql)) {
            ThrowDatabaseError(query.lastError());
        }
        for (const QVariant& value : values) {
            query.addBindValue(value);
        }
        if (!query.exec()) {
            ThrowDatabaseError(query.lastError());
        }
        return query;
    }

    // 查询结果逐行读取时出错（例如文件损坏），next() 只返回 false
    static bool next(QSqlQuery& query)
    {
        if (query.next()) {
            return true;
        }
        if (query.lastError().isValid()) {
            ThrowDatabaseError(query.lastError());
        }
        return false;
    }

    bool folderExists(qint64 id) const
    {
        QSqlQuery query = run(QStringLiteral("SELECT 1 FROM folders WHERE id = ?"), {id});
        return next(query);
    }

    // 同一个父文件夹下不能重名，不分大小写。SQLite 的 NOCASE 只认英文字母，所以在这里比较
    void requireUnusedFolderName(qint64 parentId, const QString& name, qint64 ignoredId) const
    {
        QSqlQuery query = run(QStringLiteral("SELECT id, name FROM folders WHERE parent_id IS ?"),
                              {IdValue(parentId)});
        while (next(query)) {
            if (query.value(0).toLongLong() != ignoredId
                && query.value(1).toString().compare(name, Qt::CaseInsensitive) == 0) {
                Throw(QStringLiteral("这里已经有名为“%1”的文件夹").arg(name));
            }
        }
    }

    // 没有提交就离开作用域时回滚
    class Transaction {
    public:
        explicit Transaction(Database& database) : m_connection(database.m_connection)
        {
            if (!m_connection.transaction()) {
                ThrowDatabaseError(m_connection.lastError());
            }
        }

        ~Transaction()
        {
            if (!m_isCommitted) {
                m_connection.rollback();
            }
        }

        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;

        void commit()
        {
            if (!m_connection.commit()) {
                ThrowDatabaseError(m_connection.lastError());
            }
            m_isCommitted = true;
        }

    private:
        QSqlDatabase& m_connection;
        bool m_isCommitted = false;
    };

private:
    QString m_name;
    QSqlDatabase m_connection;
};

LibraryStore::LibraryStore(const QString& dataRoot) : m_paths(dataRoot)
{
    for (const QString& directory : {m_paths.filesDir, m_paths.thumbnailsDir, m_paths.modelCacheDir}) {
        if (!QDir().mkpath(directory)) {
            Throw(QStringLiteral("无法创建目录：") + QDir::toNativeSeparators(directory));
        }
    }

    m_database = std::make_unique<Database>(m_paths.databaseFile);
    m_database->open();
    m_database->run(QStringLiteral("PRAGMA foreign_keys = ON"));

    int version = 0;
    {
        QSqlQuery query = m_database->run(QStringLiteral("PRAGMA user_version"));
        if (Database::next(query)) {
            version = query.value(0).toInt();
        }
    }
    if (version > kSchemaVersion) {
        Throw(QStringLiteral("文件库是由更新版本的应用创建的"));
    }
    if (version < kSchemaVersion) {
        Database::Transaction transaction(*m_database);
        m_database->run(QStringLiteral(
            "CREATE TABLE folders("
            "id INTEGER PRIMARY KEY, "
            "parent_id INTEGER REFERENCES folders(id) ON DELETE CASCADE, "
            "name TEXT NOT NULL)"));
        m_database->run(QStringLiteral(
            "CREATE TABLE files("
            "id INTEGER PRIMARY KEY, "
            "folder_id INTEGER REFERENCES folders(id) ON DELETE SET NULL, "
            "name TEXT NOT NULL, "
            "size INTEGER NOT NULL, "
            "imported_at INTEGER NOT NULL, "
            "content_hash TEXT NOT NULL UNIQUE)"));
        m_database->run(QStringLiteral("PRAGMA user_version = %1").arg(kSchemaVersion));
        transaction.commit();
    }

    RemoveStaleImportFiles(m_paths.filesDir);
}

LibraryStore::~LibraryStore() = default;

QList<FolderRecord> LibraryStore::folders() const
{
    QSqlQuery query = m_database->run(QStringLiteral(
        "SELECT id, parent_id, name, "
        "(SELECT COUNT(*) FROM files WHERE files.folder_id = folders.id) "
        "FROM folders ORDER BY id"));
    QList<FolderRecord> records;
    while (Database::next(query)) {
        // NULL 的 toLongLong() 是 0
        records.append({query.value(0).toLongLong(), query.value(1).toLongLong(),
                        query.value(2).toString(), query.value(3).toInt()});
    }
    return records;
}

QList<FileRecord> LibraryStore::files() const
{
    QSqlQuery query = m_database->run(QStringLiteral(
        "SELECT id, folder_id, name, size, imported_at, content_hash FROM files ORDER BY id"));
    QList<FileRecord> records;
    while (Database::next(query)) {
        records.append({query.value(0).toLongLong(), query.value(1).toLongLong(),
                        query.value(2).toString(), query.value(3).toLongLong(),
                        QDateTime::fromMSecsSinceEpoch(query.value(4).toLongLong()),
                        query.value(5).toString()});
    }
    return records;
}

qint64 LibraryStore::createFolder(qint64 parentId, const QString& name)
{
    const QString validName = ValidatedName(name);
    Database::Transaction transaction(*m_database);
    if (parentId != 0 && !m_database->folderExists(parentId)) {
        Throw(QStringLiteral("上级文件夹不存在"));
    }
    m_database->requireUnusedFolderName(parentId, validName, 0);
    const qint64 id = m_database
                          ->run(QStringLiteral("INSERT INTO folders(parent_id, name) VALUES(?, ?)"),
                                {IdValue(parentId), validName})
                          .lastInsertId()
                          .toLongLong();
    transaction.commit();
    return id;
}

void LibraryStore::renameFolder(qint64 id, const QString& name)
{
    const QString validName = ValidatedName(name);
    Database::Transaction transaction(*m_database);
    qint64 parentId = 0;
    {
        QSqlQuery query =
            m_database->run(QStringLiteral("SELECT parent_id FROM folders WHERE id = ?"), {id});
        if (!Database::next(query)) {
            Throw(QStringLiteral("文件夹不存在"));
        }
        parentId = query.value(0).toLongLong();
    }
    m_database->requireUnusedFolderName(parentId, validName, id);
    m_database->run(QStringLiteral("UPDATE folders SET name = ? WHERE id = ?"), {validName, id});
    transaction.commit();
}

void LibraryStore::deleteFolder(qint64 id)
{
    Database::Transaction transaction(*m_database);
    // 子文件夹和其中文件的归属由外键处理
    m_database->run(QStringLiteral("DELETE FROM folders WHERE id = ?"), {id});
    transaction.commit();
}

FileRecord LibraryStore::addImportedFile(const ImportedFile& imported, const QString& name,
                                         qint64 folderId, bool* added)
{
    // 改名成功后临时文件已经不在，其余情况（包括出错）都在这里删掉
    const auto removeTemp = qScopeGuard([&imported] { QFile::remove(imported.tempFile); });
    *added = false;

    for (const FileRecord& record : files()) {
        if (record.hash == imported.hash) {
            // 副本被外部删掉时，用这次复制的补上，否则这个文件再也打不开
            const QString stored = m_paths.storedFile(record.hash);
            if (!QFile::exists(stored)) {
                QFile::rename(imported.tempFile, stored);
            }
            return record;
        }
    }

    FileRecord record;
    record.folderId = folderId;
    record.name = ValidatedName(name);
    record.size = imported.size;
    record.importedAt = QDateTime::currentDateTime();
    record.hash = imported.hash;
    if (record.folderId != 0 && !m_database->folderExists(record.folderId)) {
        record.folderId = 0; // 导入期间文件夹被删掉了
    }

    Database::Transaction transaction(*m_database);
    record.id = m_database
                    ->run(QStringLiteral("INSERT INTO files(folder_id, name, size, imported_at, content_hash) "
                                         "VALUES(?, ?, ?, ?, ?)"),
                          {IdValue(record.folderId), record.name, record.size,
                           record.importedAt.toMSecsSinceEpoch(), record.hash})
                    .lastInsertId()
                    .toLongLong();

    // 磁盘上可能有没有记录的残留副本，QFile::rename 不覆盖已有文件
    const QString target = m_paths.storedFile(record.hash);
    const QFileInfo existing(target);
    if (!existing.exists() || existing.size() != imported.size) {
        QFile::remove(target);
        QFile temp(imported.tempFile);
        if (!temp.rename(target)) {
            Throw(QStringLiteral("无法保存到文件库：") + temp.errorString());
        }
    }
    transaction.commit();
    *added = true;
    return record;
}

void LibraryStore::renameFile(qint64 id, const QString& name)
{
    const QString validName = ValidatedName(name);
    Database::Transaction transaction(*m_database);
    if (m_database->run(QStringLiteral("UPDATE files SET name = ? WHERE id = ?"), {validName, id})
            .numRowsAffected() == 0) {
        Throw(QStringLiteral("文件不存在"));
    }
    transaction.commit();
}

void LibraryStore::moveFile(qint64 id, qint64 folderId)
{
    Database::Transaction transaction(*m_database);
    if (folderId != 0 && !m_database->folderExists(folderId)) {
        Throw(QStringLiteral("目标文件夹不存在"));
    }
    if (m_database->run(QStringLiteral("UPDATE files SET folder_id = ? WHERE id = ?"),
                        {IdValue(folderId), id})
            .numRowsAffected() == 0) {
        Throw(QStringLiteral("文件不存在"));
    }
    transaction.commit();
}

void LibraryStore::deleteFile(qint64 id)
{
    Database::Transaction transaction(*m_database);
    QString hash;
    {
        QSqlQuery query =
            m_database->run(QStringLiteral("SELECT content_hash FROM files WHERE id = ?"), {id});
        if (!Database::next(query)) {
            return;
        }
        hash = query.value(0).toString();
    }
    m_database->run(QStringLiteral("DELETE FROM files WHERE id = ?"), {id});
    transaction.commit();

    // 记录已经删掉，删不掉的文件（例如正被占用）留在磁盘上
    QFile::remove(m_paths.storedFile(hash));
    QFile::remove(m_paths.thumbnailFile(hash));
    QFile::remove(m_paths.modelCacheFile(hash));
}

qint64 LibraryStore::filesBytes() const
{
    QSqlQuery query = m_database->run(QStringLiteral("SELECT COALESCE(SUM(size), 0) FROM files"));
    return Database::next(query) ? query.value(0).toLongLong() : 0;
}

qint64 LibraryStore::modelCacheBytes() const
{
    qint64 bytes = 0;
    const QFileInfoList entries = QDir(m_paths.modelCacheDir).entryInfoList(QDir::Files);
    for (const QFileInfo& entry : entries) {
        bytes += entry.size();
    }
    return bytes;
}

void LibraryStore::clearModelCache()
{
    const QFileInfoList entries = QDir(m_paths.modelCacheDir).entryInfoList(QDir::Files);
    for (const QFileInfo& entry : entries) {
        QFile::remove(entry.filePath());
    }
}
