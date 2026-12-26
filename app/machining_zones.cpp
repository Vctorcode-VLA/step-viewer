#include "app/machining_zones.h"

#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <iterator>
#include <new>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>

#include "app/app_settings.h"
#include "app/file_library.h"
#include "app/power_throttling.h"
#include "app/step_document.h"
#include "core/model_cache.h"
#include "core/part_export.h"
#include "library/library_store.h"

namespace {

constexpr double kProgressStep = 0.01; // 进度变化不到这么多、文字也没变时不通知界面
constexpr uint kExportStackBytes = 64 * 1024 * 1024; // 要读装配体，与 StepDocument 的读入线程相同
constexpr double kReadAssembliesShare = 0.9; // 有装配体零件时，读装配体和写出零件占总进度的多少
// 读一个装配体的进度里，读取文件和转换几何各到哪里为止，其余是写出零件。按大文件的用时估的
constexpr double kReadFileEnd = 0.3;
constexpr double kTransferEnd = 0.9;

std::filesystem::path ToPath(const QString& file)
{
    return std::filesystem::path(file.toStdU16String());
}

// 从大到小。没有可显示的尺寸（全为 0）时为空
QString SizeText(std::array<double, 3> size)
{
    std::sort(size.begin(), size.end(), std::greater<>());
    if (!(size[0] > 0)) {
        return {};
    }
    const auto text = [](double length) { return QString::number(length, 'f', 1); };
    return QStringLiteral("%1 × %2 × %3").arg(text(size[0]), text(size[1]), text(size[2]));
}

// 整个文件的外形尺寸。模型缓存里的整体包围盒是由各实例的包围盒外包出来的，所以写“约”。没有缓存时为空
QString FileSizeText(const QString& cacheFile)
{
    const std::optional<std::array<double, 6>> bounds = ReadModelCacheBounds(ToPath(cacheFile));
    if (!bounds) {
        return {};
    }
    std::array<double, 3> size{};
    for (std::size_t axis = 0; axis < size.size(); ++axis) {
        size[axis] = (*bounds)[axis + 3] - (*bounds)[axis];
    }
    const QString text = SizeText(size);
    return text.isEmpty() ? text : QStringLiteral("约 ") + text;
}

QString PartDisplayName(const QString& name)
{
    return name.isEmpty() ? QStringLiteral("未命名") : name;
}

// 导出时要重新读一遍的一个装配体，和要从里面拆出来的零件。同一种零件只列一次
struct AssemblyToRead {
    qint64 fileId = 0;
    QString name;
    QString file;
    std::vector<PartExportRequest> requests; // target 在导出线程里才定
};

// 要导出的一项用的是哪个零件
struct PartUse {
    qsizetype zone = 0; // 以下两个是 ExportZone 列表和它的 items 里的序号
    qsizetype item = 0;
    std::size_t assembly = 0; // 以下两个是 AssemblyToRead 列表和它的 requests 里的序号
    std::size_t request = 0;
};

struct PartExtraction {
    std::vector<AssemblyToRead> assemblies;
    std::vector<PartUse> uses;

    // 记下 zone、item 这一项要用 file 里登记为 registered 的零件
    void add(qsizetype zone, qsizetype item, const FileRecord& file, const QString& storedFile,
             const MachiningItemRecord& registered)
    {
        auto assembly = std::find_if(assemblies.begin(), assemblies.end(),
                                     [&](const AssemblyToRead& known) { return known.fileId == file.id; });
        if (assembly == assemblies.end()) {
            assembly = assemblies.insert(assembly, {file.id, file.name, storedFile, {}});
        }
        PartExportRequest request;
        request.partIndex = registered.partIndex;
        request.identity = {registered.partName.toStdString(), registered.size,
                            static_cast<std::uint32_t>(registered.faceCount)};
        // 几个加工区里都有的只拆一次。登记的先后不同，记下的尺寸可能不同，要一起比
        std::vector<PartExportRequest>& requests = assembly->requests;
        auto same = std::find_if(requests.begin(), requests.end(), [&](const PartExportRequest& known) {
            return known.partIndex == request.partIndex && known.identity.name == request.identity.name
                && known.identity.size == request.identity.size
                && known.identity.faceCount == request.identity.faceCount;
        });
        if (same == requests.end()) {
            same = requests.insert(same, std::move(request));
        }
        uses.push_back({zone, item, static_cast<std::size_t>(std::distance(assemblies.begin(), assembly)),
                        static_cast<std::size_t>(std::distance(requests.begin(), same))});
    }
};

// 把装配体里的零件拆到 directory 里，结果填进 zones：拆出来的填 sourceFile，没拆出来的填 skipReason。
// 取消时抛 LoadCancelled
template <typename Report>
void ExtractParts(PartExtraction& extraction, QList<ExportZone>& zones, const QString& directory,
                  const std::atomic<bool>& cancelRequested, const Report& report)
{
    double totalBytes = 0;
    std::size_t totalParts = 0;
    for (const AssemblyToRead& assembly : extraction.assemblies) {
        totalBytes += double(QFileInfo(assembly.file).size());
        totalParts += assembly.requests.size();
    }

    double doneBytes = 0;
    std::size_t partsBefore = 0; // 前面几个装配体的零件数
    for (std::size_t index = 0; index < extraction.assemblies.size(); ++index) {
        AssemblyToRead& assembly = extraction.assemblies[index];
        const std::size_t partCount = assembly.requests.size();
        const QFileInfo info(assembly.file);
        if (info.isFile()) { // 文件不见了的，由 ExportZones 按默认的原因跳过
            for (std::size_t i = 0; i < partCount; ++i) {
                // 内核在路径很长时写不出来，所以用短的序号名
                const QString name =
                    QStringLiteral("p%1.step").arg(qulonglong(partsBefore + i + 1), 4, 10, QLatin1Char('0'));
                assembly.requests[i].target = ToPath(QDir(directory).filePath(name));
            }

            PartExportOptions options;
            options.cancelRequested = &cancelRequested;
            options.onProgress = [&](PartExportStage stage, double fraction) {
                double done = 0;
                QString status = QStringLiteral("正在读“%1”").arg(assembly.name);
                switch (stage) {
                case PartExportStage::ReadFile:
                    done = kReadFileEnd * fraction;
                    break;
                case PartExportStage::Transfer:
                    done = kReadFileEnd + (kTransferEnd - kReadFileEnd) * fraction;
                    break;
                case PartExportStage::WriteParts: {
                    done = kTransferEnd + (1 - kTransferEnd) * fraction;
                    const std::size_t current = std::min(std::size_t(fraction * double(partCount) + 0.5), partCount - 1);
                    status = QStringLiteral("写出零件 %1 / %2：%3")
                                 .arg(partsBefore + current + 1)
                                 .arg(totalParts)
                                 .arg(PartDisplayName(
                                     QString::fromStdString(assembly.requests[current].identity.name)));
                    break;
                }
                }
                report((doneBytes + done * double(info.size())) / qMax(totalBytes, 1.0), status);
            };

            std::vector<PartExportStatus> statuses;
            try {
                statuses = ExportParts(ToPath(assembly.file), assembly.requests, options);
            } catch (const std::runtime_error& error) { // 内核不知道文件显示成什么名字
                throw std::runtime_error(
                    QStringLiteral("无法读取“%1”：%2").arg(assembly.name, QString::fromUtf8(error.what())).toStdString());
            }
            for (const PartUse& use : extraction.uses) {
                if (use.assembly != index) {
                    continue;
                }
                ExportItem& item = zones[use.zone].items[use.item];
                item.skipReason = statuses[use.request] == PartExportStatus::NotFound
                                    ? ExportSkipReason::PartNotFound
                                    : ExportSkipReason::PartNotWritten;
                if (statuses[use.request] == PartExportStatus::Written) {
                    item.sourceFile = QString::fromStdU16String(assembly.requests[use.request].target.u16string());
                }
            }
        }
        doneBytes += double(info.size());
        partsBefore += partCount;
    }
}

// 把复制文件的进度排到总进度的 start 到 1 这一段
template <typename Report>
ExportProgressCallback CopyProgress(const Report& report, double start = 0.0)
{
    return [report, start](const ExportProgress& progress) {
        const double fraction =
            progress.totalBytes > 0 ? qBound(0.0, double(progress.doneBytes) / double(progress.totalBytes), 1.0) : 0.0;
        report(start + (1 - start) * fraction, QStringLiteral("正在复制 %1").arg(progress.currentFile));
    };
}

QString SkipReasonName(ExportSkipReason reason)
{
    switch (reason) {
    case ExportSkipReason::SourceMissing:
        break;
    case ExportSkipReason::PartNotFound:
        return QStringLiteral("mismatch");
    case ExportSkipReason::PartNotWritten:
        return QStringLiteral("failed");
    }
    return QStringLiteral("missing");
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

MachiningZones::MachiningZones(FileLibrary& library, AppSettings& settings, const StepDocument& document,
                               QObject* parent)
    : QObject(parent), m_library(library), m_settings(settings), m_document(document)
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

int MachiningZones::addParts(qint64 zoneId, qint64 fileId, const QList<int>& partIndexes)
{
    const std::shared_ptr<const LoadedModel> model = m_document.model();
    QList<MachiningPart> parts;
    int unfindable = 0;
    for (const int index : partIndexes) {
        if (!model || index < 0 || std::size_t(index) >= model->parts.size()) {
            setErrorText(QStringLiteral("要放入的零件不在当前打开的文件里"));
            return -1;
        }
        if (!IsFindableOnExport(*model, std::size_t(index))) {
            ++unfindable;
            continue;
        }
        const PartIdentity identity = IdentityOf(model->parts[index]);
        parts.append({index, QString::fromStdString(identity.name), identity.size, int(identity.faceCount)});
    }
    int count = 0;
    const bool isAdded = parts.isEmpty() || write([&](MachiningStore& store) {
        count = store.addParts(zoneId, fileId, parts);
        m_collapsedZones.remove(zoneId);
    });
    if (isAdded && unfindable > 0) {
        setErrorText(QStringLiteral("有 %1 种零件没有放入：这个文件里有没能读出的零件，"
                                    "而它们各有名称、尺寸和面数都相同的另一种零件，导出时分不清是哪一个")
                         .arg(unfindable));
    }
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

QVariantMap MachiningZones::assemblyPartsIn(const QList<qint64>& zoneIds) const
{
    QSet<std::pair<qint64, int>> parts;
    QSet<qint64> files;
    QStringList names;
    for (const MachiningItemRecord& item : m_items) {
        if (item.partIndex < 0 || !zoneIds.contains(item.zoneId)) {
            continue;
        }
        parts.insert({item.fileId, item.partIndex});
        if (!files.contains(item.fileId)) {
            files.insert(item.fileId);
            names.append(m_library.fileName(item.fileId));
        }
    }
    return {{QStringLiteral("partCount"), int(parts.size())}, {QStringLiteral("assemblyNames"), names}};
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

    QStringList names;
    for (const MachiningZoneRecord& record : records) {
        names.append(record.name);
    }
    const QList<ExportFolderPlan> plans = PlanExportFolders(targetDir, names);
    QList<ExportZone> zones;
    PartExtraction extraction;
    for (qsizetype i = 0; i < records.size(); ++i) {
        const MachiningZoneRecord& record = records[i];
        ExportZone zone{record.name, record.process, record.material, plans[i].folderName, {}};
        for (const MachiningItemRecord& registered : std::as_const(m_items)) {
            if (registered.zoneId != record.id) {
                continue;
            }
            const FileRecord* file = m_library.findFile(registered.fileId);
            ExportItem item; // 没有源文件的会被跳过，并记进 skippedItems
            if (registered.partIndex >= 0) {
                item.name = PartDisplayName(registered.partName);
                item.extension = QStringLiteral(".step");
                item.sizeText = SizeText(registered.size);
                if (file) {
                    item.origin = file->name;
                    extraction.add(zones.size(), zone.items.size(), *file,
                                   m_library.store()->paths().storedFile(file->hash), registered);
                }
            } else if (file) {
                item = exportItemOf(*file);
            } else {
                item.name = QStringLiteral("已删除的文件");
            }
            item.quantity = registered.quantity;
            item.note = registered.note;
            zone.items.append(item);
        }
        zones.append(zone);
    }
    // 内核读 STEP 时用到全局变量，不能同时读两个
    if (!extraction.assemblies.empty() && m_document.state() == StepDocument::Loading) {
        setErrorText(QStringLiteral("正在读入模型，读完后再导出装配体里的零件"));
        return;
    }
    m_settings.setExportDirectory(targetDir);
    runExport(QStringLiteral("zones"), targetDir,
              [targetDir, zones, extraction, date = QDate::currentDate()](const std::atomic<bool>& cancelRequested,
                                                                          const ExportStatusCallback& report) mutable {
                  if (extraction.assemblies.empty()) {
                      return ExportZones(targetDir, zones, date, cancelRequested, CopyProgress(report));
                  }
                  const PowerThrottlingDisabler fullSpeed; // 只在这里用：它不能嵌套，而这时不会同时在读入模型
                  // 先拆到临时文件夹，再和文件库的文件一样复制。离开这里时（包括取消和出错）连同内容一起删掉
                  const QTemporaryDir directory;
                  if (!directory.isValid()) {
                      throw std::runtime_error(
                          QStringLiteral("无法建立临时文件夹：%1").arg(directory.errorString()).toStdString());
                  }
                  ExtractParts(extraction, zones, directory.path(), cancelRequested,
                               [&report](double progress, const QString& status) {
                                   report(kReadAssembliesShare * progress, status);
                               });
                  return ExportZones(targetDir, zones, date, cancelRequested,
                                     CopyProgress(report, kReadAssembliesShare));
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
                                                                  const ExportStatusCallback& report) {
                      return ExportOneFile(targetPath, source, cancelRequested, CopyProgress(report));
                  });
    } else {
        runExport(QStringLiteral("files"), targetPath,
                  [targetPath, items](const std::atomic<bool>& cancelRequested,
                                      const ExportStatusCallback& report) {
                      return ExportFilesTo(targetPath, items, cancelRequested, CopyProgress(report));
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
            row.name = row.isPart ? PartDisplayName(item.partName) : fileName;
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
    item.sizeText = FileSizeText(paths.modelCacheFile(file.hash));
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
    // CopyProgress 会复制它，所以记住的内容放在外面
    struct Sent {
        double progress = -1.0;
        QString status;
    };
    const auto sendProgress = [this, sent = std::make_shared<Sent>()](double progress, const QString& status) {
        if (progress - sent->progress < kProgressStep && status == sent->status) {
            return;
        }
        *sent = {progress, status};
        QMetaObject::invokeMethod(
            this, [this, progress, status] { showExportProgress(progress, status); }, Qt::QueuedConnection);
    };
    m_exportWorker = QThread::create([job, sendProgress, task = std::move(task)] {
        try {
            job->result = task(job->cancelRequested, sendProgress);
        } catch (const LoadCancelled&) {
            job->result.cancelled = true;
        } catch (const std::bad_alloc&) {
            job->errorText = QStringLiteral("内存不足");
        } catch (const std::exception& error) {
            job->errorText = QString::fromUtf8(error.what());
        } catch (...) {
            job->errorText = QStringLiteral("发生未知错误");
        }
    });
    m_exportWorker->setStackSize(kExportStackBytes);
    // 与进度排在同一个事件队列里，所以在最后一次进度之后处理
    connect(m_exportWorker, &QThread::finished, this, [this, job] { finishExport(*job); });
    connect(m_exportWorker, &QThread::finished, m_exportWorker, &QObject::deleteLater);
    m_exportWorker->start();
    emit exportStateChanged();
}

void MachiningZones::showExportProgress(double progress, const QString& status)
{
    m_exportProgress = progress;
    m_exportStatus = status;
    emit exportStateChanged();
}

void MachiningZones::finishExport(const ExportJob& job)
{
    m_exportWorker = nullptr;
    m_exportProgress = 0.0;
    m_exportStatus.clear();
    emit exportStateChanged();

    const ExportResult& result = job.result;
    QVariantList skippedItems;
    for (const SkippedExportItem& item : result.skippedItems) {
        skippedItems.append(QVariantMap{{QStringLiteral("zoneName"), item.zoneName},
                                        {QStringLiteral("name"), item.name},
                                        {QStringLiteral("origin"), item.origin},
                                        {QStringLiteral("reason"), SkipReasonName(item.reason)}});
    }
    emit exportFinished({{QStringLiteral("kind"), job.kind},
                         {QStringLiteral("cancelled"), result.cancelled},
                         {QStringLiteral("error"), job.errorText},
                         {QStringLiteral("targetDir"), job.targetDir},
                         {QStringLiteral("folders"), result.folders},
                         {QStringLiteral("stepFileCount"), result.stepFileCount},
                         {QStringLiteral("bomCount"), int(result.folders.size())}, // 每个文件夹里一张
                         {QStringLiteral("skippedItems"), skippedItems},
                         {QStringLiteral("emptyZones"), result.emptyZones}});
}
