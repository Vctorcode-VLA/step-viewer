#include "library/machining_export.h"

#include <filesystem>
#include <stdexcept>
#include <system_error>
#include <utility>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSet>
#include <QUuid>

#include "library/export_names.h"
#include "library/xlsx_writer.h"

namespace {

constexpr qint64 kChunkBytes = 1024 * 1024;

[[noreturn]] void Fail(const QString& reason)
{
    throw std::runtime_error(reason.toStdString());
}

[[noreturn]] void FailOnFile(const QString& action, const QString& path, const QString& reason)
{
    Fail(QStringLiteral("无法%1 %2：%3").arg(action, QDir::toNativeSeparators(path), reason));
}

std::filesystem::path ToPath(const QString& file)
{
    return std::filesystem::path(file.toStdU16String());
}

// path 和它的各级上层目录里现在还不存在的那些，从深到浅
QStringList MissingDirs(const QString& path)
{
    QStringList missing;
    QString current = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    while (!QFileInfo::exists(current)) {
        missing.append(current);
        const QString parent = QFileInfo(current).path();
        if (parent == current) {
            break; // 盘符本身就不存在
        }
        current = parent;
    }
    return missing;
}

// 这次导出建出来的东西，取消或失败时只删这些
struct Written {
    QStringList files;
    QStringList folders;
    QStringList targetDirs; // 为目标位置新建的各级目录，从深到浅

    void remove() const
    {
        for (const QString& file : files) {
            QFile::remove(file);
        }
        // rmdir 只删空文件夹，别人放进来的文件不受影响
        for (const QString& folder : folders) {
            QDir().rmdir(folder);
        }
        for (const QString& dir : targetDirs) {
            QDir().rmdir(dir);
        }
    }
};

XlsxSheet BomSheet(const ExportZone& zone, const QDate& date, const QList<ExportItem>& items,
                   const QStringList& fileNames)
{
    XlsxSheet sheet;
    sheet.name = QStringLiteral("BOM");
    sheet.columnWidths = {8, 28, 32, 28, 8, 14, 14, 26, 40};
    const auto field = [&sheet](const QString& label, const QString& value) {
        sheet.rows.append({XlsxCell::Text(label, true), XlsxCell::Text(value)});
    };
    field(QStringLiteral("加工区"), zone.name);
    field(QStringLiteral("工艺"), zone.process);
    field(QStringLiteral("材料"), zone.material);
    field(QStringLiteral("导出日期"), date.toString(QStringLiteral("yyyy-MM-dd")));
    sheet.rows.append(QList<XlsxCell>());

    QList<XlsxCell> header;
    for (const QString& title :
         {QStringLiteral("序号"), QStringLiteral("零件名称"), QStringLiteral("STEP 文件名"), QStringLiteral("来源"),
          QStringLiteral("数量"), QStringLiteral("工艺"), QStringLiteral("材料"), QStringLiteral("外形尺寸（mm）"),
          QStringLiteral("备注")}) {
        header.append(XlsxCell::Text(title, true));
    }
    sheet.rows.append(header);

    for (qsizetype i = 0; i < items.size(); ++i) {
        const ExportItem& item = items.at(i);
        sheet.rows.append({XlsxCell::Number(static_cast<double>(i + 1)), XlsxCell::Text(item.name),
                           XlsxCell::Text(fileNames.at(i)), XlsxCell::Text(item.origin),
                           XlsxCell::Number(item.quantity), XlsxCell::Text(zone.process),
                           XlsxCell::Text(zone.material), XlsxCell::Text(item.sizeText),
                           XlsxCell::Text(item.note)});
    }
    return sheet;
}

} // namespace

QList<ExportFolderPlan> PlanExportFolders(const QString& targetDir, const QStringList& zoneNames)
{
    UniqueNames names;
    QSet<QString> existing; // 小写
    const QStringList entries =
        QDir(targetDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        names.reserve(entry);
        existing.insert(entry.toLower());
    }

    QList<ExportFolderPlan> plans;
    for (const QString& zoneName : zoneNames) {
        const QString base = SafeFileName(zoneName);
        plans.append({names.take(base, QString()), existing.contains(base.toLower())});
    }
    return plans;
}

ExportResult ExportZones(const QString& targetDir, const QList<ExportZone>& zones, const QDate& date,
                         const std::atomic<bool>& cancelRequested, const ExportProgressCallback& onProgress)
{
    ExportProgress progress;
    for (const ExportZone& zone : zones) {
        for (const ExportItem& item : zone.items) {
            const QFileInfo source(item.sourceFile);
            if (source.isFile()) {
                progress.totalBytes += source.size();
            }
        }
    }

    ExportResult result;
    Written written;
    const auto cancel = [&written] {
        written.remove();
        ExportResult cancelled;
        cancelled.cancelled = true;
        return cancelled;
    };

    try {
        for (const ExportZone& zone : zones) {
            if (cancelRequested) {
                return cancel();
            }

            QList<ExportItem> items;
            for (const ExportItem& item : zone.items) {
                if (QFileInfo(item.sourceFile).isFile()) {
                    items.append(item);
                } else {
                    result.skippedItems.append({zone.name, item.name, item.origin, item.skipReason});
                }
            }
            if (items.isEmpty()) {
                result.emptyZones.append(zone.name);
                continue;
            }

            const QDir target(targetDir);
            if (!target.exists()) {
                // 先记下缺哪几级：mkpath 半途失败时建出来的那几级也要清掉
                written.targetDirs = MissingDirs(targetDir);
                if (!QDir().mkpath(targetDir)) {
                    Fail(QStringLiteral("无法建立文件夹：%1").arg(QDir::toNativeSeparators(targetDir)));
                }
            }
            const QString folderPath = target.absoluteFilePath(zone.folderName);
            const QString shownFolder = QDir::toNativeSeparators(folderPath);
            if (QFileInfo::exists(folderPath)) {
                Fail(QStringLiteral("文件夹已经存在：%1").arg(shownFolder));
            }
            if (!target.mkdir(zone.folderName)) {
                Fail(QStringLiteral("无法建立文件夹：%1").arg(shownFolder));
            }
            written.folders.append(folderPath);
            const QDir folder(folderPath);

            UniqueNames names;
            const QString bomName =
                SafeFileName(zone.name + QStringLiteral(" - BOM 表")) + QStringLiteral(".xlsx");
            names.reserve(bomName);

            QStringList fileNames;
            for (const ExportItem& item : items) {
                const QString fileName = names.take(SafeFileName(item.name), item.extension);
                const QString filePath = folder.filePath(fileName);
                fileNames.append(fileName);
                written.files.append(filePath);

                progress.currentFile = fileName;
                const qint64 doneBefore = progress.doneBytes;
                const bool copied = CopyFileInChunks(item.sourceFile, filePath, cancelRequested,
                                                     [&](qint64 copiedBytes) {
                                                         progress.doneBytes = doneBefore + copiedBytes;
                                                         if (onProgress) {
                                                             onProgress(progress);
                                                         }
                                                     });
                if (!copied || cancelRequested) {
                    return cancel();
                }
                ++result.stepFileCount;
            }

            const QString bomPath = folder.filePath(bomName);
            written.files.append(bomPath);
            WriteXlsx(bomPath, BomSheet(zone, date, items, fileNames));
            result.folders.append(shownFolder);
        }
    } catch (...) {
        written.remove();
        throw;
    }
    return result;
}

ExportResult ExportOneFile(const QString& target, const QString& source, const std::atomic<bool>& cancelRequested,
                           const ExportProgressCallback& onProgress)
{
    const QFileInfo info(target);
    const QString tempFile = info.dir().filePath(
        QStringLiteral("step-export-%1.tmp").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    const qint64 totalBytes = QFileInfo(source).size();
    ExportResult result;
    try {
        result.cancelled = !CopyFileInChunks(source, tempFile, cancelRequested, [&](qint64 copiedBytes) {
            onProgress({copiedBytes, totalBytes, info.fileName()});
        });
        if (!result.cancelled) {
            std::error_code error;
            std::filesystem::rename(ToPath(tempFile), ToPath(target), error);
            if (error) {
                throw std::runtime_error(QStringLiteral("无法写入 %1：没有写入权限，或文件正被别的程序使用")
                                             .arg(QDir::toNativeSeparators(target))
                                             .toStdString());
            }
            result.stepFileCount = 1;
        }
    } catch (...) {
        QFile::remove(tempFile);
        throw;
    }
    return result;
}

ExportResult ExportFilesTo(const QString& targetDir, const QList<ExportItem>& items,
                           const std::atomic<bool>& cancelRequested, const ExportProgressCallback& onProgress)
{
    const QDir folder(targetDir);
    ExportProgress progress;
    for (const ExportItem& item : items) {
        progress.totalBytes += QFileInfo(item.sourceFile).size();
    }
    ExportResult result;
    QStringList written;
    const auto removeWritten = [&written] {
        for (const QString& file : std::as_const(written)) {
            QFile::remove(file);
        }
    };
    try {
        UniqueNames names;
        for (const ExportItem& item : items) {
            if (!QFileInfo(item.sourceFile).isFile()) {
                result.skippedItems.append({QString(), item.name + item.extension, item.origin, item.skipReason});
                continue;
            }
            const QString base = SafeFileName(item.name);
            QString target;
            do {
                progress.currentFile = names.take(base, item.extension);
                target = folder.filePath(progress.currentFile);
            } while (QFileInfo::exists(target));

            const qint64 doneBefore = progress.doneBytes;
            const bool isCopied =
                CopyFileInChunks(item.sourceFile, target, cancelRequested, [&](qint64 copiedBytes) {
                    progress.doneBytes = doneBefore + copiedBytes;
                    onProgress(progress);
                });
            if (!isCopied) {
                removeWritten();
                ExportResult cancelled;
                cancelled.cancelled = true;
                return cancelled;
            }
            // 复制成功后才记：没写成的文件 CopyFileInChunks 自己会删；先记的话，打开时发现别的程序
            // 刚建了同名文件，清理时会把那个文件删掉
            written.append(target);
            ++result.stepFileCount;
        }
    } catch (...) {
        removeWritten();
        throw;
    }
    return result;
}

bool CopyFileInChunks(const QString& source, const QString& target, const std::atomic<bool>& cancelRequested,
                      const std::function<void(qint64 copiedBytes)>& onChunk)
{
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        FailOnFile(QStringLiteral("读取"), source, input.errorString());
    }
    // 不缓冲：磁盘写满之类的错误在 write 时就能发现。打不开时 target 没被动过，不删
    QFile output(target);
    if (!output.open(QIODevice::NewOnly | QIODevice::Unbuffered)) {
        FailOnFile(QStringLiteral("写入"), target, output.errorString());
    }
    // 没有完整写完就离开（取消、出错、onChunk 抛出异常）时删掉半截文件
    bool isComplete = false;
    const auto removeIncomplete = qScopeGuard([&] {
        if (!isComplete) {
            output.remove();
        }
    });

    QByteArray buffer(kChunkBytes, Qt::Uninitialized);
    qint64 copiedBytes = 0;
    while (true) {
        const qint64 size = input.read(buffer.data(), buffer.size());
        if (size < 0) {
            FailOnFile(QStringLiteral("读取"), source, input.errorString());
        }
        if (size == 0) {
            break;
        }
        if (cancelRequested) {
            return false;
        }
        if (output.write(buffer.constData(), size) != size) {
            FailOnFile(QStringLiteral("写入"), target, output.errorString());
        }
        copiedBytes += size;
        if (onChunk) {
            onChunk(copiedBytes);
        }
    }

    output.close();
    if (output.error() != QFileDevice::NoError) {
        FailOnFile(QStringLiteral("写入"), target, output.errorString());
    }
    isComplete = true;
    return true;
}
