#include "app/machining_zones.h"

#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <new>
#include <optional>
#include <utility>

#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QThread>

#include "app/app_settings.h"
#include "app/file_library.h"
#include "core/model_cache.h"
#include "library/library_store.h"

namespace {

constexpr double kProgressStep = 0.01; // 进度变化不到这么多、文件也没换时不通知界面

std::filesystem::path ToPath(const QString& file)
{
    return std::filesystem::path(file.toStdU16String());
}

// 模型缓存里的整体包围盒是由各实例的包围盒外包出来的，所以写“约”。没有缓存时为空
QString SizeText(const QString& cacheFile)
{
    const std::optional<std::array<double, 6>> bounds = ReadModelCacheBounds(ToPath(cacheFile));
    if (!bounds) {
        return {};
    }
    std::array<double, 3> size{};
    for (std::size_t axis = 0; axis < size.size(); ++axis) {
        size[axis] = (*bounds)[axis + 3] - (*bounds)[axis];
    }
    std::sort(size.begin(), size.end(), std::greater<>());
    if (!(size[0] > 0)) {
        return {}; // 没有可显示的零件时包围盒全为 0
    }
    const auto text = [](double length) { return QString::number(length, 'f', 1); };
    return QStringLiteral("约 %1 × %2 × %3").arg(text(size[0]), text(size[1]), text(size[2]));
}

} // namespace

bool MachiningRow::operator==(const MachiningRow& other) const
{
    return key == other.key && zoneId == other.zoneId && isLastInZone == other.isLastInZone && name == other.name
        && process == other.process && material == other.material && expanded == other.expanded
        && kindCount == other.kindCount && pieceCount == other.pieceCount && origin == other.origin
        && quantity == other.quantity && note == other.note && thumbnailUrl == other.thumbnailUrl
        && isPart == other.isPart;
}

QVariant MachiningRow::value(int role) const
{
    switch (role) {
    case IsZoneRole:
        return key < 0;
    case ZoneIdRole:
        return zoneId;
    case IsLastInZoneRole:
        return isLastInZone;
    case NameRole:
        return name;
    case ProcessRole:
        return process;
    case MaterialRole:
        return material;
    case ExpandedRole:
        return expanded;
    case KindCountRole:
        return kindCount;
    case PieceCountRole:
        return pieceCount;
    case ItemIdRole:
        return qMax(key, qint64(0));
    case OriginRole:
        return origin;
    case QuantityRole:
        return quantity;
    case NoteRole:
        return note;
    case ThumbnailUrlRole:
        return thumbnailUrl;
    case IsPartRole:
        return isPart;
    }
    return {};
}

QHash<int, QByteArray> MachiningRow::roleNames()
{
    return {{IsZoneRole, "isZone"},
            {ZoneIdRole, "zoneId"},
            {IsLastInZoneRole, "isLastInZone"},
            {NameRole, "name"},
            {ProcessRole, "process"},
            {MaterialRole, "material"},
            {ExpandedRole, "expanded"},
            {KindCountRole, "kindCount"},
            {PieceCountRole, "pieceCount"},
            {ItemIdRole, "itemId"},
            {OriginRole, "origin"},
            {QuantityRole, "quantity"},
            {NoteRole, "note"},
            {ThumbnailUrlRole, "thumbnailUrl"},
            {IsPartRole, "isPart"}};
}

// 一次导出。result 和 errorText 由后台线程写，线程结束后界面线程才读
struct MachiningZones::ExportJob {
    QString kind;
    QString targetDir;
    std::atomic<bool> cancelRequested{false};
    ExportResult result;
    QString errorText;
};

MachiningZones::MachiningZones(FileLibrary& library, AppSettings& settings, QObject* parent)
    : QObject(parent), m_library(library), m_settings(settings)
{
    connect(&m_library, &FileLibrary::recordsChanged, this, &MachiningZones::reload);
    reload();
}

MachiningZones::~MachiningZones()
{
    stopExport();
}

int MachiningZones::pieceCount() const
{
    int count = 0;
    for (const MachiningItemRecord& item : m_items) {
        count += item.quantity;
    }
    return count;
}

bool MachiningZones::cancelling() const
{
    return m_exportWorker && m_exportJob->cancelRequested;
}

qint64 MachiningZones::createZone(const QString& name, const QString& process, const QString& material)
{
    qint64 id = 0;
    const bool isCreated = write([&](MachiningStore& store) {
        id = store.createZone(name, process, material);
        m_collapsedZones.remove(id); // 数据库会重新使用已删除的 id
    });
    return isCreated ? id : 0;
}

bool MachiningZones::updateZone(qint64 zoneId, const QString& name, const QString& process, const QString& material)
{
    return write([&](MachiningStore& store) { store.updateZone(zoneId, name, process, material); });
}

bool MachiningZones::deleteZone(qint64 zoneId)
{
    return write([&](MachiningStore& store) { store.deleteZone(zoneId); });
}

int MachiningZones::addFiles(qint64 zoneId, const QList<qint64>& fileIds)
{
    int count = 0;
    const bool isAdded = write([&](MachiningStore& store) {
        count = store.addFiles(zoneId, fileIds);
        m_collapsedZones.remove(zoneId);
    });
    return isAdded ? count : -1;
}

bool MachiningZones::setQuantity(qint64 itemId, int quantity)
{
    return write([&](MachiningStore& store) { store.setQuantity(itemId, quantity); });
}

bool MachiningZones::setNote(qint64 itemId, const QString& note)
{
    return write([&](MachiningStore& store) { store.setNote(itemId, note); });
}

bool MachiningZones::removeItem(qint64 itemId)
{
    return write([&](MachiningStore& store) { store.removeItem(itemId); });
}

qint64 MachiningZones::addOption(int kind, const QString& name)
{
    qint64 id = 0;
    const bool isAdded = write([&](MachiningStore& store) {
        id = store.addOption(kind == 0 ? MachiningOptionKind::Process : MachiningOptionKind::Material, name);
    });
    return isAdded ? id : 0;
}

bool MachiningZones::renameOption(qint64 optionId, const QString& name)
{
    return write([&](MachiningStore& store) { store.renameOption(optionId, name); });
}

bool MachiningZones::deleteOption(qint64 optionId)
{
    return write([&](MachiningStore& store) { store.deleteOption(optionId); });
}

void MachiningZones::toggleExpanded(qint64 zoneId)
{
    if (!m_collapsedZones.remove(zoneId)) {
        m_collapsedZones.insert(zoneId);
    }
    refreshRows();
}

int MachiningZones::zoneCountOfFile(qint64 fileId)
{
    try {
        LibraryStore* store = m_library.store();
        return store ? store->machining().zoneCountOfFile(fileId) : 0;
    } catch (const std::exception& error) {
        setErrorText(QString::fromUtf8(error.what()));
        return 0;
    }
}

QVariantList MachiningZones::planExport(const QList<qint64>& zoneIds, const QUrl& folder) const
{
    const QString targetDir = folder.toLocalFile();
    if (targetDir.isEmpty()) {
        return {};
    }
    const QList<MachiningZoneRecord> zones = zonesByIds(zoneIds);
    QStringList names;
    for (const MachiningZoneRecord& zone : zones) {
        names.append(zone.name);
    }
    const QList<ExportFolderPlan> plans = PlanExportFolders(targetDir, names);
    QVariantList list;
    for (qsizetype i = 0; i < zones.size(); ++i) {
        list.append(QVariantMap{{QStringLiteral("zoneId"), zones[i].id},
                                {QStringLiteral("name"), zones[i].name},
                                {QStringLiteral("folderName"), plans[i].folderName},
                                {QStringLiteral("nameTaken"), plans[i].nameTaken}});
    }
    return list;
}

void MachiningZones::startExport(const QList<qint64>& zoneIds, const QUrl& folder)
{
    if (exporting()) {
        return;
    }
    const QString targetDir = folder.toLocalFile();
    const QList<MachiningZoneRecord> records = zonesByIds(zoneIds);
    if (targetDir.isEmpty() || records.isEmpty()) {
        setErrorText(targetDir.isEmpty() ? QStringLiteral("只能导出到本机上的文件夹")
                                         : QStringLiteral("没有要导出的加工区"));
        return;
    }
    m_settings.setExportDirectory(targetDir);

    QStringList names;
    for (const MachiningZoneRecord& record : records) {
        names.append(record.name);
    }
    const QList<ExportFolderPlan> plans = PlanExportFolders(targetDir, names);
    QList<ExportZone> zones;
    for (qsizetype i = 0; i < records.size(); ++i) {
        const MachiningZoneRecord& record = records[i];
        ExportZone zone{record.name, record.process, record.material, plans[i].folderName, {}};
        for (const MachiningItemRecord& registered : std::as_const(m_items)) {
            const FileRecord* file = registered.zoneId == record.id ? m_library.findFile(registered.fileId) : nullptr;
            if (!file) {
                continue;
            }
            ExportItem item = exportItemOf(*file);
            if (registered.partIndex >= 0) {
                // 还不能把零件从装配体里拆出来：没有源文件的会被跳过，并记进 skippedItems
                item = ExportItem();
                item.name = registered.partName;
                item.origin = file->name;
            }
            item.quantity = registered.quantity;
            item.note = registered.note;
            zone.items.append(item);
        }
        zones.append(zone);
    }
    runExport(QStringLiteral("zones"), targetDir,
              [targetDir, zones, date = QDate::currentDate()](const std::atomic<bool>& cancelRequested,
                                                              const ExportProgressCallback& onProgress) {
                  return ExportZones(targetDir, zones, date, cancelRequested, onProgress);
              });
}

void MachiningZones::exportFiles(const QList<qint64>& fileIds, const QUrl& target)
{
    if (exporting()) {
        return;
    }
    const QString targetPath = target.toLocalFile();
    QList<ExportItem> items;
    for (const qint64 id : fileIds) {
        if (const FileRecord* file = m_library.findFile(id)) {
            items.append(exportItemOf(*file));
        }
    }
    if (targetPath.isEmpty() || items.isEmpty()) {
        setErrorText(targetPath.isEmpty() ? QStringLiteral("只能导出到本机上的位置")
                                          : QStringLiteral("要导出的文件已经不在文件库里"));
        return;
    }
    // target 是文件还是文件夹由选了几个决定，与其中有没有已经删除的无关
    if (fileIds.size() == 1) {
        runExport(QStringLiteral("files"), QFileInfo(targetPath).absolutePath(),
                  [targetPath, source = items.first().sourceFile](const std::atomic<bool>& cancelRequested,
                                                                  const ExportProgressCallback& onProgress) {
                      return ExportOneFile(targetPath, source, cancelRequested, onProgress);
                  });
    } else {
        runExport(QStringLiteral("files"), targetPath,
                  [targetPath, items](const std::atomic<bool>& cancelRequested,
                                      const ExportProgressCallback& onProgress) {
                      return ExportFilesTo(targetPath, items, cancelRequested, onProgress);
                  });
    }
}

void MachiningZones::cancelExport()
{
    if (m_exportWorker && !m_exportJob->cancelRequested) {
        m_exportJob->cancelRequested = true;
        emit exportStateChanged();
    }
}

void MachiningZones::showInFolder(const QString& path)
{
    if (!QFileInfo(path).isDir() || !QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        setErrorText(QStringLiteral("无法打开文件夹：%1").arg(QDir::toNativeSeparators(path)));
    }
}

void MachiningZones::stopExport()
{
    if (m_exportWorker) {
        m_exportJob->cancelRequested = true;
        m_exportWorker->wait();
        m_exportWorker->disconnect(this);
        delete m_exportWorker;
        m_exportWorker = nullptr;
    }
}

template <typename Operation>
bool MachiningZones::write(Operation&& operation)
{
    LibraryStore* store = m_library.store();
    if (!store) {
        setErrorText(m_library.unavailableReason());
        return false;
    }
    try {
        operation(store->machining());
        loadRecords();
    } catch (const std::exception& error) {
        setErrorText(QString::fromUtf8(error.what()));
        return false;
    }
    refreshRows();
    return true;
}

void MachiningZones::loadRecords()
{
    MachiningStore& store = m_library.store()->machining();
    QList<MachiningZoneRecord> zones = store.zones();
    QList<MachiningItemRecord> items = store.items();
    const QList<MachiningOptionRecord> options = store.options();

    m_zoneRecords = std::move(zones);
    m_items = std::move(items);
    QVariantList processes;
    QVariantList materials;
    for (const MachiningOptionRecord& option : options) {
        QVariantList& list = option.kind == MachiningOptionKind::Process ? processes : materials;
        list.append(QVariantMap{{QStringLiteral("optionId"), option.id}, {QStringLiteral("name"), option.name}});
    }
    if (m_processes != processes || m_materials != materials) {
        m_processes = processes;
        m_materials = materials;
        emit optionsChanged();
    }
}

void MachiningZones::reload()
{
    if (!m_library.store()) {
        return;
    }
    try {
        loadRecords();
    } catch (const std::exception& error) {
        setErrorText(QString::fromUtf8(error.what()));
        return;
    }
    refreshRows();
}

void MachiningZones::refreshRows()
{
    QList<MachiningRow> rows;
    QVariantList zoneList;
    for (const MachiningZoneRecord& zone : std::as_const(m_zoneRecords)) {
        const qsizetype titleIndex = rows.size();
        MachiningRow title;
        title.key = -zone.id;
        title.zoneId = zone.id;
        title.name = zone.name;
        title.process = zone.process;
        title.material = zone.material;
        title.expanded = !m_collapsedZones.contains(zone.id);
        rows.append(title);
        for (const MachiningItemRecord& item : std::as_const(m_items)) {
            if (item.zoneId != zone.id) {
                continue;
            }
            ++title.kindCount;
            title.pieceCount += item.quantity;
            if (!title.expanded) {
                continue;
            }
            const FileRecord* file = m_library.findFile(item.fileId);
            const QString fileName = file ? file->name : QString();
            MachiningRow row;
            row.key = item.id;
            row.zoneId = zone.id;
            row.isPart = item.partIndex >= 0;
            row.name = row.isPart ? item.partName : fileName;
            row.origin = row.isPart ? fileName : QString();
            row.quantity = item.quantity;
            row.note = item.note;
            if (file && !row.isPart) {
                row.thumbnailUrl = m_library.thumbnailUrl(*file);
            }
            rows.append(row);
        }
        rows[titleIndex] = title; // 数量到这里才算好
        rows.last().isLastInZone = true;
        zoneList.append(QVariantMap{{QStringLiteral("zoneId"), zone.id},
                                    {QStringLiteral("name"), zone.name},
                                    {QStringLiteral("process"), zone.process},
                                    {QStringLiteral("material"), zone.material},
                                    {QStringLiteral("kindCount"), title.kindCount},
                                    {QStringLiteral("pieceCount"), title.pieceCount}});
    }
    m_rows.setRecords(rows);
    if (m_zoneList != zoneList) {
        m_zoneList = zoneList;
        emit zonesChanged();
    }
}

void MachiningZones::setErrorText(const QString& text)
{
    if (m_errorText != text) {
        m_errorText = text;
        emit errorTextChanged();
    }
}

QList<MachiningZoneRecord> MachiningZones::zonesByIds(const QList<qint64>& zoneIds) const
{
    QList<MachiningZoneRecord> zones;
    for (const qint64 id : zoneIds) {
        const auto found = std::find_if(m_zoneRecords.cbegin(), m_zoneRecords.cend(),
                                        [id](const MachiningZoneRecord& zone) { return zone.id == id; });
        if (found != m_zoneRecords.cend()) {
            zones.append(*found);
        }
    }
    return zones;
}

ExportItem MachiningZones::exportItemOf(const FileRecord& file) const
{
    const LibraryPaths& paths = m_library.store()->paths();
    const qsizetype extensionStart = ExtensionStart(file.name);
    ExportItem item;
    item.name = file.name.left(extensionStart);
    item.extension = file.name.mid(extensionStart);
    item.sourceFile = paths.storedFile(file.hash);
    item.sizeText = SizeText(paths.modelCacheFile(file.hash));
    return item;
}

void MachiningZones::runExport(const QString& kind, const QString& targetDir, ExportTask task)
{
    const auto job = std::make_shared<ExportJob>();
    job->kind = kind;
    job->targetDir = QDir::toNativeSeparators(targetDir);
    m_exportJob = job;
    m_exportProgress = 0.0;
    m_exportStatus = QStringLiteral("正在准备导出");

    // 析构函数会等线程结束，所以线程里可以直接向本对象投递
    const auto sendProgress = [this, sent = -1.0, sentFile = QString()](const ExportProgress& progress) mutable {
        const double fraction =
            progress.totalBytes > 0 ? qBound(0.0, double(progress.doneBytes) / double(progress.totalBytes), 1.0) : 0.0;
        if (fraction - sent < kProgressStep && progress.currentFile == sentFile) {
            return;
        }
        sent = fraction;
        sentFile = progress.currentFile;
        QMetaObject::invokeMethod(
            this, [this, fraction, file = sentFile] { showExportProgress(fraction, file); }, Qt::QueuedConnection);
    };
    m_exportWorker = QThread::create([job, sendProgress, task = std::move(task)] {
        try {
            job->result = task(job->cancelRequested, sendProgress);
        } catch (const std::bad_alloc&) {
            job->errorText = QStringLiteral("内存不足");
        } catch (const std::exception& error) {
            job->errorText = QString::fromUtf8(error.what());
        } catch (...) {
            job->errorText = QStringLiteral("发生未知错误");
        }
    });
    // 与进度排在同一个事件队列里，所以在最后一次进度之后处理
    connect(m_exportWorker, &QThread::finished, this, [this, job] { finishExport(*job); });
    connect(m_exportWorker, &QThread::finished, m_exportWorker, &QObject::deleteLater);
    m_exportWorker->start();
    emit exportStateChanged();
}

void MachiningZones::showExportProgress(double progress, const QString& fileName)
{
    m_exportProgress = progress;
    m_exportStatus = QStringLiteral("正在复制 %1").arg(fileName);
    emit exportStateChanged();
}

void MachiningZones::finishExport(const ExportJob& job)
{
    m_exportWorker = nullptr;
    m_exportProgress = 0.0;
    m_exportStatus.clear();
    emit exportStateChanged();

    const ExportResult& result = job.result;
    emit exportFinished({{QStringLiteral("kind"), job.kind},
                         {QStringLiteral("cancelled"), result.cancelled},
                         {QStringLiteral("error"), job.errorText},
                         {QStringLiteral("targetDir"), job.targetDir},
                         {QStringLiteral("folders"), result.folders},
                         {QStringLiteral("stepFileCount"), result.stepFileCount},
                         {QStringLiteral("bomCount"), int(result.folders.size())}, // 每个文件夹里一张
                         {QStringLiteral("skippedItems"), result.skippedItems},
                         {QStringLiteral("emptyZones"), result.emptyZones}});
}
