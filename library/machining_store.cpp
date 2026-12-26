#include "library/machining_store.h"

#include <QSqlQuery>
#include <QVariant>

#include "library/library_database.h"

namespace {

constexpr qsizetype kMaxZoneNameLength = 60;
constexpr qsizetype kMaxOptionNameLength = 40;
constexpr qsizetype kMaxNoteLength = 200;

QString ValidatedName(const QString& name, qsizetype maxLength)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        Throw(QStringLiteral("名称不能为空"));
    }
    if (trimmed.size() > maxLength) {
        Throw(QStringLiteral("名称不能超过 %1 个字符").arg(maxLength));
    }
    return trimmed;
}

// 空的 QString 绑定成 NULL，会违反 NOT NULL
QVariant TextValue(const QString& text)
{
    return text.isNull() ? QVariant(QStringLiteral("")) : QVariant(text);
}

// query 的两列是 id 和 name。不分大小写；SQLite 的 NOCASE 只认英文字母，所以在这里比较
bool IsNameUsed(QSqlQuery query, const QString& name, qint64 ignoredId)
{
    while (LibraryDatabase::next(query)) {
        if (query.value(0).toLongLong() != ignoredId
            && query.value(1).toString().compare(name, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void RequireUnusedZoneName(const LibraryDatabase& database, const QString& name, qint64 ignoredId)
{
    if (IsNameUsed(database.run(QStringLiteral("SELECT id, name FROM machining_zones")), name,
                   ignoredId)) {
        Throw(QStringLiteral("已经有名为“%1”的加工区").arg(name));
    }
}

void RequireUnusedOptionName(const LibraryDatabase& database, int kind, const QString& name,
                             qint64 ignoredId)
{
    if (IsNameUsed(database.run(QStringLiteral("SELECT id, name FROM machining_options WHERE kind = ?"),
                                {kind}),
                   name, ignoredId)) {
        Throw(QStringLiteral("清单里已经有“%1”").arg(name));
    }
}

bool Exists(const LibraryDatabase& database, const QString& sql, qint64 id)
{
    QSqlQuery query = database.run(sql, {id});
    return LibraryDatabase::next(query);
}

void RequireZone(const LibraryDatabase& database, qint64 zoneId)
{
    if (!Exists(database, QStringLiteral("SELECT 1 FROM machining_zones WHERE id = ?"), zoneId)) {
        Throw(QStringLiteral("加工区不存在"));
    }
}

void RequireFile(const LibraryDatabase& database, qint64 fileId)
{
    if (!Exists(database, QStringLiteral("SELECT 1 FROM files WHERE id = ?"), fileId)) {
        Throw(QStringLiteral("文件不存在"));
    }
}

// 改、删单条记录：没有改到任何行说明记录不存在
void RunOnExisting(LibraryDatabase& database, const QString& sql, const QVariantList& values,
                   const QString& missingReason)
{
    LibraryDatabase::Transaction transaction(database);
    if (database.run(sql, values).numRowsAffected() == 0) {
        Throw(missingReason);
    }
    transaction.commit();
}

qint64 InsertOption(const LibraryDatabase& database, MachiningOptionKind kind, const QString& name)
{
    return database
        .run(QStringLiteral("INSERT INTO machining_options(kind, name) VALUES(?, ?)"),
             {static_cast<int>(kind), name})
        .lastInsertId()
        .toLongLong();
}

} // namespace

MachiningStore::MachiningStore(LibraryDatabase& database) : m_database(database)
{
    LibraryDatabase::Transaction transaction(m_database);
    bool hasOptions = false;
    {
        QSqlQuery query = m_database.run(QStringLiteral(
            "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'machining_options'"));
        hasOptions = LibraryDatabase::next(query);
    }
    m_database.run(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS machining_zones("
        "id INTEGER PRIMARY KEY, name TEXT NOT NULL, process TEXT NOT NULL, material TEXT NOT NULL)"));
    m_database.run(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS machining_items("
        "id INTEGER PRIMARY KEY, "
        "zone_id INTEGER NOT NULL REFERENCES machining_zones(id) ON DELETE CASCADE, "
        "file_id INTEGER NOT NULL REFERENCES files(id) ON DELETE CASCADE, "
        "part_index INTEGER NOT NULL DEFAULT -1, "
        "part_name TEXT NOT NULL DEFAULT '', "
        "size_x REAL NOT NULL DEFAULT 0, size_y REAL NOT NULL DEFAULT 0, size_z REAL NOT NULL DEFAULT 0, "
        "face_count INTEGER NOT NULL DEFAULT 0, "
        "quantity INTEGER NOT NULL DEFAULT 1, "
        "note TEXT NOT NULL DEFAULT '', "
        "UNIQUE(zone_id, file_id, part_index))"));
    m_database.run(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS machining_options("
        "id INTEGER PRIMARY KEY, kind INTEGER NOT NULL, name TEXT NOT NULL)"));
    if (!hasOptions) {
        for (const QString& name : {QStringLiteral("CNC 加工"), QStringLiteral("钣金"),
                                    QStringLiteral("激光切割"), QStringLiteral("3D 打印")}) {
            InsertOption(m_database, MachiningOptionKind::Process, name);
        }
        for (const QString& name :
             {QStringLiteral("铝 6061"), QStringLiteral("铝 7075"), QStringLiteral("不锈钢 304"),
              QStringLiteral("45 钢"), QStringLiteral("亚克力"), QStringLiteral("PLA")}) {
            InsertOption(m_database, MachiningOptionKind::Material, name);
        }
    }
    transaction.commit();
}

QList<MachiningZoneRecord> MachiningStore::zones() const
{
    QSqlQuery query = m_database.run(
        QStringLiteral("SELECT id, name, process, material FROM machining_zones ORDER BY id"));
    QList<MachiningZoneRecord> records;
    while (LibraryDatabase::next(query)) {
        records.append({query.value(0).toLongLong(), query.value(1).toString(),
                        query.value(2).toString(), query.value(3).toString()});
    }
    return records;
}

QList<MachiningItemRecord> MachiningStore::items() const
{
    QSqlQuery query = m_database.run(QStringLiteral(
        "SELECT id, zone_id, file_id, part_index, part_name, size_x, size_y, size_z, "
        "face_count, quantity, note FROM machining_items ORDER BY id"));
    QList<MachiningItemRecord> records;
    while (LibraryDatabase::next(query)) {
        records.append({query.value(0).toLongLong(),
                        query.value(1).toLongLong(),
                        query.value(2).toLongLong(),
                        query.value(3).toInt(),
                        query.value(4).toString(),
                        {query.value(5).toDouble(), query.value(6).toDouble(), query.value(7).toDouble()},
                        query.value(8).toInt(),
                        query.value(9).toInt(),
                        query.value(10).toString()});
    }
    return records;
}

QList<MachiningOptionRecord> MachiningStore::options() const
{
    QSqlQuery query = m_database.run(
        QStringLiteral("SELECT id, kind, name FROM machining_options ORDER BY id"));
    QList<MachiningOptionRecord> records;
    while (LibraryDatabase::next(query)) {
        records.append({query.value(0).toLongLong(),
                        static_cast<MachiningOptionKind>(query.value(1).toInt()),
                        query.value(2).toString()});
    }
    return records;
}

qint64 MachiningStore::createZone(const QString& name, const QString& process, const QString& material)
{
    const QString validName = ValidatedName(name, kMaxZoneNameLength);
    LibraryDatabase::Transaction transaction(m_database);
    RequireUnusedZoneName(m_database, validName, 0);
    const qint64 id =
        m_database
            .run(QStringLiteral("INSERT INTO machining_zones(name, process, material) VALUES(?, ?, ?)"),
                 {validName, TextValue(process), TextValue(material)})
            .lastInsertId()
            .toLongLong();
    transaction.commit();
    return id;
}

void MachiningStore::updateZone(qint64 id, const QString& name, const QString& process,
                                const QString& material)
{
    const QString validName = ValidatedName(name, kMaxZoneNameLength);
    LibraryDatabase::Transaction transaction(m_database);
    RequireZone(m_database, id);
    RequireUnusedZoneName(m_database, validName, id);
    m_database.run(
        QStringLiteral("UPDATE machining_zones SET name = ?, process = ?, material = ? WHERE id = ?"),
        {validName, TextValue(process), TextValue(material), id});
    transaction.commit();
}

void MachiningStore::deleteZone(qint64 id)
{
    // 区里的登记由外键一并删除
    RunOnExisting(m_database, QStringLiteral("DELETE FROM machining_zones WHERE id = ?"), {id},
                  QStringLiteral("加工区不存在"));
}

int MachiningStore::addFiles(qint64 zoneId, const QList<qint64>& fileIds)
{
    LibraryDatabase::Transaction transaction(m_database);
    RequireZone(m_database, zoneId);
    int added = 0;
    for (const qint64 fileId : fileIds) {
        RequireFile(m_database, fileId);
        added += m_database
                     .run(QStringLiteral(
                              "INSERT OR IGNORE INTO machining_items(zone_id, file_id) VALUES(?, ?)"),
                          {zoneId, fileId})
                     .numRowsAffected();
    }
    transaction.commit();
    return added;
}

int MachiningStore::addParts(qint64 zoneId, qint64 fileId, const QList<MachiningPart>& parts)
{
    LibraryDatabase::Transaction transaction(m_database);
    RequireZone(m_database, zoneId);
    RequireFile(m_database, fileId);
    int added = 0;
    for (const MachiningPart& part : parts) {
        const int inserted = m_database
                                 .run(QStringLiteral("INSERT OR IGNORE INTO machining_items("
                                                     "zone_id, file_id, part_index, part_name, "
                                                     "size_x, size_y, size_z, face_count) "
                                                     "VALUES(?, ?, ?, ?, ?, ?, ?, ?)"),
                                      {zoneId, fileId, part.partIndex, TextValue(part.name), part.size[0],
                                       part.size[1], part.size[2], part.faceCount})
                                 .numRowsAffected();
        if (inserted == 0) {
            m_database.run(QStringLiteral("UPDATE machining_items SET part_name = ?, size_x = ?, size_y = ?, "
                                          "size_z = ?, face_count = ? "
                                          "WHERE zone_id = ? AND file_id = ? AND part_index = ?"),
                           {TextValue(part.name), part.size[0], part.size[1], part.size[2], part.faceCount,
                            zoneId, fileId, part.partIndex});
        }
        added += inserted;
    }
    transaction.commit();
    return added;
}

void MachiningStore::setQuantity(qint64 itemId, int quantity)
{
    if (quantity < 1 || quantity > kMaxMachiningQuantity) {
        Throw(QStringLiteral("数量应在 1 到 %1 之间").arg(kMaxMachiningQuantity));
    }
    RunOnExisting(m_database, QStringLiteral("UPDATE machining_items SET quantity = ? WHERE id = ?"),
                  {quantity, itemId}, QStringLiteral("这条登记不存在"));
}

void MachiningStore::setNote(qint64 itemId, const QString& note)
{
    QString text = note;
    text.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    text.replace(QLatin1Char('\r'), QLatin1Char(' '));
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    text = text.trimmed();
    if (text.size() > kMaxNoteLength) {
        Throw(QStringLiteral("备注不能超过 %1 个字符").arg(kMaxNoteLength));
    }
    RunOnExisting(m_database, QStringLiteral("UPDATE machining_items SET note = ? WHERE id = ?"),
                  {TextValue(text), itemId}, QStringLiteral("这条登记不存在"));
}

void MachiningStore::removeItem(qint64 itemId)
{
    RunOnExisting(m_database, QStringLiteral("DELETE FROM machining_items WHERE id = ?"), {itemId},
                  QStringLiteral("这条登记不存在"));
}

qint64 MachiningStore::addOption(MachiningOptionKind kind, const QString& name)
{
    const QString validName = ValidatedName(name, kMaxOptionNameLength);
    LibraryDatabase::Transaction transaction(m_database);
    RequireUnusedOptionName(m_database, static_cast<int>(kind), validName, 0);
    const qint64 id = InsertOption(m_database, kind, validName);
    transaction.commit();
    return id;
}

void MachiningStore::renameOption(qint64 id, const QString& name)
{
    const QString validName = ValidatedName(name, kMaxOptionNameLength);
    LibraryDatabase::Transaction transaction(m_database);
    int kind = 0;
    {
        QSqlQuery query =
            m_database.run(QStringLiteral("SELECT kind FROM machining_options WHERE id = ?"), {id});
        if (!LibraryDatabase::next(query)) {
            Throw(QStringLiteral("清单里没有这一项"));
        }
        kind = query.value(0).toInt();
    }
    RequireUnusedOptionName(m_database, kind, validName, id);
    m_database.run(QStringLiteral("UPDATE machining_options SET name = ? WHERE id = ?"), {validName, id});
    transaction.commit();
}

void MachiningStore::deleteOption(qint64 id)
{
    RunOnExisting(m_database, QStringLiteral("DELETE FROM machining_options WHERE id = ?"), {id},
                  QStringLiteral("清单里没有这一项"));
}

int MachiningStore::zoneCountOfFile(qint64 fileId) const
{
    QSqlQuery query = m_database.run(
        QStringLiteral("SELECT COUNT(DISTINCT zone_id) FROM machining_items WHERE file_id = ?"),
        {fileId});
    return LibraryDatabase::next(query) ? query.value(0).toInt() : 0;
}
