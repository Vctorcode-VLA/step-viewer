// 文件库的导入、归类、删除和缓存清理。用法：check_file_library <小型 STEP 文件> <工作目录>
// 数据目录建在工作目录下的“文件库测试数据”里，每次运行前清空

#include <atomic>
#include <cstdio>
#include <exception>
#include <stdexcept>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

#include "library/file_import.h"
#include "library/library_store.h"

namespace {

QString g_sample;
QString g_dataRoot;

template <typename Value>
void ExpectEqual(const Value& actual, const Value& expected, const char* what)
{
    if (actual == expected) {
        return;
    }
    throw std::runtime_error(QStringLiteral("%1：期望 %2，实际 %3")
                                 .arg(QString::fromUtf8(what), QVariant::fromValue(expected).toString(),
                                      QVariant::fromValue(actual).toString())
                                 .toStdString());
}

void Expect(bool condition, const char* what)
{
    ExpectEqual(condition, true, what);
}

QByteArray ReadAll(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("无法读取 " + path.toStdString());
    }
    return file.readAll();
}

void WriteFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
        throw std::runtime_error("无法写入 " + path.toStdString());
    }
}

qsizetype FileCount(const QString& directory)
{
    return QDir(directory).entryList(QDir::Files).size();
}

// 每一项用自己的数据目录，目录名带中文
QString DataDir(const char* name)
{
    return g_dataRoot + QLatin1Char('/') + QString::fromUtf8(name);
}

FileRecord Import(LibraryStore& store, qint64 folderId, bool* added = nullptr)
{
    const std::atomic<bool> cancelRequested{false};
    const ImportedFile imported = CopyForImport(g_sample, store.paths().filesDir, {}, cancelRequested);
    bool isAdded = false;
    const FileRecord record = store.addImportedFile(imported, QStringLiteral("样例装配.step"), folderId, &isAdded);
    if (added) {
        *added = isAdded;
    }
    return record;
}

FolderRecord FindFolder(const LibraryStore& store, qint64 id)
{
    for (const FolderRecord& folder : store.folders()) {
        if (folder.id == id) {
            return folder;
        }
    }
    throw std::runtime_error("找不到应当存在的文件夹");
}

void CheckImportCopiesOnce()
{
    LibraryStore store(DataDir("导入"));
    bool added = false;
    const FileRecord first = Import(store, 0, &added);
    Expect(added, "第一次导入应新增记录");
    ExpectEqual(store.files().size(), qsizetype(1), "记录数");
    Expect(ReadAll(store.paths().storedFile(first.hash)) == ReadAll(g_sample), "副本应与原文件逐字节相同");

    const FileRecord second = Import(store, 0, &added);
    Expect(!added, "再次导入不应新增记录");
    ExpectEqual(second.id, first.id, "再次导入返回的记录");
    ExpectEqual(store.files().size(), qsizetype(1), "再次导入后的记录数");
    ExpectEqual(FileCount(store.paths().filesDir), qsizetype(1), "再次导入后 files 下的文件数");

    Expect(QFile::remove(store.paths().storedFile(first.hash)), "删掉副本");
    Import(store, 0, &added);
    Expect(!added, "副本丢失后再次导入不应新增记录");
    Expect(ReadAll(store.paths().storedFile(first.hash)) == ReadAll(g_sample), "丢失的副本应补回");
}

// 导入期间目标文件夹被删掉
void CheckImportIntoMissingFolder()
{
    LibraryStore store(DataDir("文件夹已删"));
    bool added = false;
    const FileRecord record = Import(store, 9999, &added);
    Expect(added, "文件夹不存在时仍应导入");
    ExpectEqual(record.folderId, qint64(0), "文件夹不存在时的归属");
}

void CheckFoldersPersist()
{
    const QString dataDir = DataDir("归类");
    qint64 parentId = 0;
    qint64 childId = 0;
    qint64 fileId = 0;
    {
        LibraryStore store(dataDir);
        parentId = store.createFolder(0, QStringLiteral("项目"));
        childId = store.createFolder(parentId, QStringLiteral("夹具"));
        fileId = Import(store, 0).id;
        store.moveFile(fileId, childId);
    }
    LibraryStore store(dataDir);
    ExpectEqual(store.folders().size(), qsizetype(2), "重新打开后的文件夹数");
    ExpectEqual(FindFolder(store, parentId).parentId, qint64(0), "上级文件夹的父级");
    ExpectEqual(FindFolder(store, childId).parentId, parentId, "子文件夹的父级");
    ExpectEqual(FindFolder(store, childId).name, QStringLiteral("夹具"), "子文件夹的名称");
    ExpectEqual(FindFolder(store, childId).fileCount, 1, "子文件夹的文件数");
    ExpectEqual(store.files().size(), qsizetype(1), "重新打开后的记录数");
    ExpectEqual(store.files().first().folderId, childId, "重新打开后文件的归属");

    store.moveFile(fileId, 0);
    ExpectEqual(store.files().first().folderId, qint64(0), "移回未归类后文件的归属");
}

void CheckDeleteRemovesFiles()
{
    LibraryStore store(DataDir("删除文件"));
    const LibraryPaths& paths = store.paths();
    const FileRecord record = Import(store, 0);
    // 库不解析内容，另一个文件随便写几个字节
    const QString otherSource = paths.dataRoot + QStringLiteral("/另一个.step");
    WriteFile(otherSource, "内容不同的另一个文件");
    const std::atomic<bool> cancelRequested{false};
    bool added = false;
    const FileRecord other =
        store.addImportedFile(CopyForImport(otherSource, paths.filesDir, {}, cancelRequested),
                              QStringLiteral("另一个.step"), 0, &added);
    for (const FileRecord& file : {record, other}) {
        WriteFile(paths.thumbnailFile(file.hash), "假缩略图");
        WriteFile(paths.modelCacheFile(file.hash), "假缓存");
    }

    store.deleteFile(record.id);
    ExpectEqual(store.files().size(), qsizetype(1), "删除后的记录数");
    Expect(!QFile::exists(paths.storedFile(record.hash)), "副本应已删除");
    Expect(!QFile::exists(paths.thumbnailFile(record.hash)), "缩略图应已删除");
    Expect(!QFile::exists(paths.modelCacheFile(record.hash)), "模型缓存应已删除");
    Expect(QFile::exists(paths.storedFile(other.hash)), "另一个文件的副本应还在");
    Expect(QFile::exists(paths.thumbnailFile(other.hash)), "另一个文件的缩略图应还在");
    Expect(QFile::exists(paths.modelCacheFile(other.hash)), "另一个文件的缓存应还在");

    Import(store, 0, &added);
    Expect(added, "删除后应能重新导入");
    ExpectEqual(store.files().size(), qsizetype(2), "重新导入后的记录数");
    Expect(QFile::exists(paths.storedFile(record.hash)), "重新导入后副本应回来");
}

// 残留文件与内容大小相同时沿用，不同时换掉
void CheckLeftoverCopy()
{
    const QByteArray sample = ReadAll(g_sample);
    const QString hash =
        QString::fromLatin1(QCryptographicHash::hash(sample, QCryptographicHash::Sha256).toHex());
    const struct {
        const char* directory;
        QByteArray leftover;
    } cases[] = {{"残留完整副本", sample}, {"残留不完整副本", sample.left(sample.size() / 2)}};
    for (const auto& item : cases) {
        LibraryStore store(DataDir(item.directory));
        WriteFile(store.paths().storedFile(hash), item.leftover);
        bool added = false;
        const FileRecord record = Import(store, 0, &added);
        Expect(added, "有残留文件时导入应成功");
        ExpectEqual(record.hash, hash, "哈希");
        Expect(ReadAll(store.paths().storedFile(hash)) == sample, "副本应与原文件逐字节相同");
        ExpectEqual(FileCount(store.paths().filesDir), qsizetype(1), "files 下的文件数");
    }
}

void CheckDeleteFolderKeepsFiles()
{
    LibraryStore store(DataDir("删除文件夹"));
    const qint64 parentId = store.createFolder(0, QStringLiteral("项目"));
    const qint64 childId = store.createFolder(parentId, QStringLiteral("夹具"));
    Import(store, childId);
    ExpectEqual(store.files().first().folderId, childId, "删除前文件的归属");

    store.deleteFolder(parentId);
    ExpectEqual(store.folders().size(), qsizetype(0), "删除后的文件夹数");
    ExpectEqual(store.files().size(), qsizetype(1), "删除文件夹后的记录数");
    ExpectEqual(store.files().first().folderId, qint64(0), "删除文件夹后文件的归属");
    Expect(QFile::exists(store.paths().storedFile(store.files().first().hash)), "删除文件夹不应删除副本");
}

void CheckDuplicateFolderNames()
{
    LibraryStore store(DataDir("重名"));
    const qint64 parentId = store.createFolder(0, QStringLiteral("Parts"));
    store.createFolder(parentId, QStringLiteral("Jig"));
    const struct {
        qint64 parentId;
        QString name;
    } duplicates[] = {{0, QStringLiteral("parts")}, {parentId, QStringLiteral(" jig ")}};
    for (const auto& duplicate : duplicates) {
        bool isRejected = false;
        try {
            store.createFolder(duplicate.parentId, duplicate.name);
        } catch (const std::runtime_error&) {
            isRejected = true;
        }
        Expect(isRejected, "同一个父文件夹下的重名应被拒绝");
    }
    ExpectEqual(store.folders().size(), qsizetype(2), "文件夹数");
}

void CheckClearModelCache()
{
    LibraryStore store(DataDir("清理缓存"));
    const FileRecord record = Import(store, 0);
    const LibraryPaths& paths = store.paths();
    WriteFile(paths.thumbnailFile(record.hash), "假缩略图");
    WriteFile(paths.modelCacheFile(record.hash), "假缓存");
    Expect(store.modelCacheBytes() > 0, "清理前缓存占用应大于 0");

    store.clearModelCache();
    ExpectEqual(store.modelCacheBytes(), qint64(0), "清理后缓存占用");
    ExpectEqual(FileCount(paths.modelCacheDir), qsizetype(0), "清理后缓存文件数");
    ExpectEqual(store.files().size(), qsizetype(1), "清理后的记录数");
    ExpectEqual(store.filesBytes(), record.size, "清理后库里文件大小之和");
    Expect(QFile::exists(paths.storedFile(record.hash)), "清理缓存不应删除副本");
    Expect(QFile::exists(paths.thumbnailFile(record.hash)), "清理缓存不应删除缩略图");
}

void CheckFailedImportLeavesNothing()
{
    LibraryStore store(DataDir("导入失败"));
    const QString filesDir = store.paths().filesDir;

    // 复制了一块之后才取消
    std::atomic<bool> cancelRequested{false};
    bool isCancelled = false;
    try {
        CopyForImport(g_sample, filesDir, [&cancelRequested](double) { cancelRequested = true; },
                      cancelRequested);
    } catch (const ImportCancelled&) {
        isCancelled = true;
    }
    Expect(isCancelled, "取消应抛 ImportCancelled");
    ExpectEqual(FileCount(filesDir), qsizetype(0), "取消后 files 下的文件数");

    cancelRequested = false;
    bool isRejected = false;
    try {
        CopyForImport(DataDir("不存在的文件.step"), filesDir, {}, cancelRequested);
    } catch (const std::runtime_error&) {
        isRejected = true;
    }
    Expect(isRejected, "源文件不存在应抛 std::runtime_error");
    ExpectEqual(FileCount(filesDir), qsizetype(0), "源文件不存在时 files 下的文件数");
}

template <typename Action>
void ExpectRejected(Action action, const char* what)
{
    bool isRejected = false;
    try {
        action();
    } catch (const std::runtime_error&) {
        isRejected = true;
    }
    Expect(isRejected, what);
}

QStringList OptionNames(MachiningStore& machining, MachiningOptionKind kind)
{
    QStringList names;
    for (const MachiningOptionRecord& option : machining.options()) {
        if (option.kind == kind) {
            names.append(option.name);
        }
    }
    return names;
}

void CheckMachiningPersists()
{
    const QString dataDir = DataDir("加工区保存");
    qint64 firstZone = 0;
    qint64 secondZone = 0;
    qint64 fileId = 0;
    {
        LibraryStore store(dataDir);
        MachiningStore& machining = store.machining();
        fileId = Import(store, 0).id;
        firstZone = machining.createZone(QStringLiteral("一号区"), {}, {});
        secondZone = machining.createZone(QStringLiteral("二号区"), QStringLiteral("钣金"), QStringLiteral("PLA"));
        const qint64 doomedZone = machining.createZone(QStringLiteral("待删区"), {}, {});
        machining.updateZone(firstZone, QStringLiteral(" 改名区 "), QStringLiteral("CNC 加工"),
                             QStringLiteral("铝 6061"));
        machining.deleteZone(doomedZone);

        ExpectEqual(machining.addFiles(firstZone, {fileId}), 1, "登记整个文件的条数");
        ExpectEqual(machining.addParts(firstZone, fileId, {{2, QStringLiteral("底板"), {10.5, 20, 3}, 6}}), 1,
                    "登记零件的条数");
        ExpectEqual(machining.addFiles(secondZone, {fileId}), 1, "登记到第二个区的条数");
        const qint64 partItem = machining.items().at(1).id;
        machining.setQuantity(partItem, 4);
        machining.setNote(partItem, QStringLiteral(" 倒角\r\n去毛刺 "));
        machining.removeItem(machining.items().at(2).id);

        const qint64 added = machining.addOption(MachiningOptionKind::Process, QStringLiteral("车削"));
        machining.renameOption(added, QStringLiteral("铣削"));
        machining.deleteOption(machining.options().first().id);
    }
    LibraryStore store(dataDir);
    MachiningStore& machining = store.machining();
    const QList<MachiningZoneRecord> zones = machining.zones();
    ExpectEqual(zones.size(), qsizetype(2), "加工区数");
    ExpectEqual(zones.at(0).id, firstZone, "第一个加工区");
    ExpectEqual(zones.at(0).name, QStringLiteral("改名区"), "加工区名称");
    ExpectEqual(zones.at(0).process, QStringLiteral("CNC 加工"), "加工区工艺");
    ExpectEqual(zones.at(0).material, QStringLiteral("铝 6061"), "加工区材料");
    ExpectEqual(zones.at(1).id, secondZone, "第二个加工区");

    const QList<MachiningItemRecord> items = machining.items();
    ExpectEqual(items.size(), qsizetype(2), "登记条数");
    ExpectEqual(items.at(0).partIndex, -1, "整个文件的零件序号");
    ExpectEqual(items.at(0).quantity, 1, "默认数量");
    const MachiningItemRecord& part = items.at(1);
    ExpectEqual(part.zoneId, firstZone, "零件登记的加工区");
    ExpectEqual(part.fileId, fileId, "零件登记的文件");
    ExpectEqual(part.partIndex, 2, "零件序号");
    ExpectEqual(part.partName, QStringLiteral("底板"), "零件名称");
    Expect(part.size == std::array<double, 3>{10.5, 20, 3}, "零件尺寸");
    ExpectEqual(part.faceCount, 6, "面数");
    ExpectEqual(part.quantity, 4, "数量");
    ExpectEqual(part.note, QStringLiteral("倒角 去毛刺"), "备注");

    ExpectEqual(OptionNames(machining, MachiningOptionKind::Process).join(QLatin1Char('|')),
                QStringLiteral("钣金|激光切割|3D 打印|铣削"), "工艺清单");
    ExpectEqual(OptionNames(machining, MachiningOptionKind::Material).size(), qsizetype(6), "材料清单项数");
}

void CheckMachiningNoDuplicateItems()
{
    LibraryStore store(DataDir("加工区重复登记"));
    MachiningStore& machining = store.machining();
    const qint64 fileId = Import(store, 0).id;
    const qint64 zoneId = machining.createZone(QStringLiteral("一号区"), {}, {});
    const QList<MachiningPart> parts = {{0, QStringLiteral("底板"), {1, 2, 3}, 6}};
    machining.addFiles(zoneId, {fileId});
    machining.addParts(zoneId, fileId, parts);
    for (const MachiningItemRecord& item : machining.items()) {
        machining.setQuantity(item.id, 5);
        machining.setNote(item.id, QStringLiteral("原备注"));
    }

    ExpectEqual(machining.addFiles(zoneId, {fileId}), 0, "重复放入文件新增的条数");
    ExpectEqual(machining.addParts(zoneId, fileId, {{0, QStringLiteral("新底板"), {1, 2, 4}, 7}}), 0,
                "重复放入零件新增的条数");
    ExpectEqual(machining.items().size(), qsizetype(2), "登记条数");
    for (const MachiningItemRecord& item : machining.items()) {
        ExpectEqual(item.quantity, 5, "原来的数量");
        ExpectEqual(item.note, QStringLiteral("原备注"), "原来的备注");
    }
    const MachiningItemRecord part = machining.items().at(1);
    Expect(part.partName == QStringLiteral("新底板") && part.size[2] == 4 && part.faceCount == 7,
           "重复放入的零件没有更新核对用的名称、尺寸和面数");
    const qint64 otherZone = machining.createZone(QStringLiteral("二号区"), {}, {});
    ExpectEqual(machining.addFiles(otherZone, {fileId}), 1, "放进另一个加工区的条数");
}

void CheckMachiningCascade()
{
    LibraryStore store(DataDir("加工区级联删除"));
    MachiningStore& machining = store.machining();
    const qint64 fileId = Import(store, 0).id;
    const qint64 firstZone = machining.createZone(QStringLiteral("一号区"), {}, {});
    const qint64 secondZone = machining.createZone(QStringLiteral("二号区"), {}, {});
    machining.addFiles(firstZone, {fileId});
    machining.addParts(firstZone, fileId, {{0, QStringLiteral("底板"), {1, 2, 3}, 6}});
    machining.addFiles(secondZone, {fileId});
    ExpectEqual(machining.zoneCountOfFile(fileId), 2, "删除前文件所在的加工区数");

    machining.deleteZone(firstZone);
    ExpectEqual(machining.items().size(), qsizetype(1), "删除加工区后的登记条数");
    ExpectEqual(machining.zoneCountOfFile(fileId), 1, "删除加工区后文件所在的加工区数");

    store.deleteFile(fileId);
    ExpectEqual(machining.items().size(), qsizetype(0), "删除文件后的登记条数");
    ExpectEqual(machining.zoneCountOfFile(fileId), 0, "删除文件后文件所在的加工区数");
}

// 绕过 LibraryStore 直接改数据库文件
void RunSql(const QString& databaseFile, const QStringList& statements, QVariant* result = nullptr)
{
    const QString connectionName = QStringLiteral("check_raw");
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        database.setDatabaseName(databaseFile);
        Expect(database.open(), "打开数据库");
        for (const QString& statement : statements) {
            QSqlQuery query(database);
            Expect(query.exec(statement), "执行 SQL");
            if (result && query.next()) {
                *result = query.value(0);
            }
        }
    }
    QSqlDatabase::removeDatabase(connectionName);
}

// 1.1.0 留下的数据库没有加工区的三张表
void CheckMachiningUpgradesOldDatabase()
{
    const QString dataDir = DataDir("加工区老数据库");
    QString databaseFile;
    qint64 fileId = 0;
    {
        LibraryStore store(dataDir);
        databaseFile = store.paths().databaseFile;
        fileId = Import(store, 0).id;
    }
    RunSql(databaseFile, {QStringLiteral("DROP TABLE machining_items"), QStringLiteral("DROP TABLE machining_zones"),
                          QStringLiteral("DROP TABLE machining_options")});
    {
        LibraryStore store(dataDir);
        MachiningStore& machining = store.machining();
        ExpectEqual(store.files().size(), qsizetype(1), "原有的文件");
        ExpectEqual(OptionNames(machining, MachiningOptionKind::Process).size(), qsizetype(4), "自带工艺数");
        ExpectEqual(OptionNames(machining, MachiningOptionKind::Material).size(), qsizetype(6), "自带材料数");
        const qint64 zoneId = machining.createZone(QStringLiteral("一号区"), {}, {});
        ExpectEqual(machining.addFiles(zoneId, {fileId}), 1, "补表后登记的条数");
    }
    QVariant version;
    RunSql(databaseFile, {QStringLiteral("PRAGMA user_version")}, &version);
    ExpectEqual(version.toInt(), 1, "数据库版本号");
}

void CheckMachiningDefaultsOnlyOnce()
{
    const QString dataDir = DataDir("加工区清单只放一次");
    {
        LibraryStore store(dataDir);
        for (const MachiningOptionRecord& option : store.machining().options()) {
            store.machining().deleteOption(option.id);
        }
    }
    LibraryStore store(dataDir);
    ExpectEqual(store.machining().options().size(), qsizetype(0), "删光后重新打开的清单项数");
}

void CheckMachiningNameAndQuantityRules()
{
    LibraryStore store(DataDir("加工区名称规则"));
    MachiningStore& machining = store.machining();
    const qint64 zoneId = machining.createZone(QStringLiteral("Zone A"), {}, {});
    const qint64 otherZone = machining.createZone(QStringLiteral("Zone B"), {}, {});
    ExpectRejected([&] { machining.createZone(QStringLiteral(" zone a "), {}, {}); }, "重名的加工区应被拒绝");
    ExpectRejected([&] { machining.updateZone(otherZone, QStringLiteral("ZONE A"), {}, {}); },
                   "改成重名应被拒绝");
    ExpectRejected([&] { machining.createZone(QStringLiteral("  "), {}, {}); }, "空名应被拒绝");
    ExpectRejected([&] { machining.addOption(MachiningOptionKind::Material, QStringLiteral("pla")); },
                   "清单重名应被拒绝");
    machining.updateZone(zoneId, QStringLiteral("zone a"), {}, {});

    machining.addFiles(zoneId, {Import(store, 0).id});
    const qint64 itemId = machining.items().first().id;
    ExpectRejected([&] { machining.setQuantity(itemId, 0); }, "数量 0 应被拒绝");
    ExpectRejected([&] { machining.setQuantity(itemId, 10000); }, "数量 10000 应被拒绝");
    ExpectEqual(machining.items().first().quantity, 1, "被拒绝后的数量");
}

} // namespace

int main(int argc, char* argv[])
{
    // 没有应用对象时加载不了 SQLite 驱动插件
    const QCoreApplication application(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() != 3) {
        std::fputs("用法：check_file_library <小型 STEP 文件> <工作目录>\n", stderr);
        return 2;
    }
    g_sample = arguments.at(1);
    g_dataRoot = arguments.at(2) + QStringLiteral("/文件库测试数据");
    if (!QDir(g_dataRoot).removeRecursively()) {
        std::fputs("无法清空测试数据目录\n", stderr);
        return 1;
    }

    const struct {
        const char* name;
        void (*run)();
    } checks[] = {
        {"导入只保存一份副本", CheckImportCopiesOnce},
        {"导入到已删除的文件夹时归为未归类", CheckImportIntoMissingFolder},
        {"归类在重新打开后仍在", CheckFoldersPersist},
        {"删除文件清掉副本、缩略图和缓存", CheckDeleteRemovesFiles},
        {"导入时处理残留副本", CheckLeftoverCopy},
        {"删除文件夹不删文件", CheckDeleteFolderKeepsFiles},
        {"同级文件夹不能重名", CheckDuplicateFolderNames},
        {"清理缓存只删缓存", CheckClearModelCache},
        {"导入取消或失败不留临时文件", CheckFailedImportLeavesNothing},
        {"加工区、登记和清单在重新打开后仍在", CheckMachiningPersists},
        {"同一加工区不重复登记", CheckMachiningNoDuplicateItems},
        {"删除文件或加工区时登记一并删除", CheckMachiningCascade},
        {"老数据库补上加工区的表且版本号不变", CheckMachiningUpgradesOldDatabase},
        {"自带清单只放一次", CheckMachiningDefaultsOnlyOnce},
        {"加工区的名称和数量规则", CheckMachiningNameAndQuantityRules},
    };
    int failures = 0;
    for (const auto& check : checks) {
        try {
            check.run();
            std::printf("通过：%s\n", check.name);
        } catch (const std::exception& error) {
            std::printf("失败：%s。%s\n", check.name, error.what());
            ++failures;
        }
        std::fflush(stdout);
    }
    return failures == 0 ? 0 : 1;
}
