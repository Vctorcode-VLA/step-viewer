// 把加工区导出成文件夹：每个加工区一个文件夹，里面是 STEP 文件和一张 BOM 表（xlsx）。
// 只做复制和写表，不读 STEP 的内容；装配体里的零件由调用方先拆成文件，再和文件库的文件一样交进来。
// 这里的函数可以在后台线程里调用。出错时抛 std::runtime_error，what() 是可以直接显示的中文原因。
#pragma once

#include <atomic>
#include <functional>

#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>

// 一项没有导出的原因
enum class ExportSkipReason {
    SourceMissing,  // 要复制的文件不见了
    PartNotFound,   // 装配体里没有与登记相符的零件
    PartNotWritten, // 装配体里的零件没能写成文件
};

struct ExportItem {
    QString name;       // 零件名称，也是导出文件名的主体（不含扩展名）
    QString extension;  // 导出文件的扩展名，带点，如“.step”“.stp”
    QString sourceFile; // 要复制的文件
    QString origin;     // BOM 表的“来源”：装配体里的零件写它所属的文件，文件库的文件为空
    int quantity = 1;
    QString sizeText;   // BOM 表的“外形尺寸”，没有就留空
    QString note;
    ExportSkipReason skipReason = ExportSkipReason::SourceMissing; // sourceFile 不存在时，记进 skippedItems 的原因
};

struct SkippedExportItem {
    QString zoneName; // ExportFilesTo 里为空
    QString name;     // 零件名称；ExportFilesTo 里带扩展名
    QString origin;   // 同 ExportItem::origin
    ExportSkipReason reason = ExportSkipReason::SourceMissing;
};

struct ExportZone {
    QString name;
    QString process;
    QString material;
    QString folderName; // PlanExportFolders 给出的文件夹名
    QList<ExportItem> items;
};

struct ExportFolderPlan {
    QString folderName;    // 要新建的文件夹名
    bool nameTaken = false; // 以加工区名称命名的文件夹已经存在，所以改用了带“(2)”之类的名字
};

// 给每个加工区定一个要新建的文件夹名：名称里 Windows 不允许的字符换掉；
// 与 targetDir 里已有的文件或文件夹重名、或彼此重名时加“ (2)”“ (3)”……不分大小写。
// 已有的文件夹一律不动。结果与 zoneNames 一一对应
QList<ExportFolderPlan> PlanExportFolders(const QString& targetDir, const QStringList& zoneNames);

struct ExportProgress {
    qint64 doneBytes = 0;
    qint64 totalBytes = 0;
    QString currentFile; // 正在写的文件名
};
using ExportProgressCallback = std::function<void(const ExportProgress&)>;

struct ExportResult {
    bool cancelled = false;
    QStringList folders;      // 建好的文件夹的完整路径
    int stepFileCount = 0;
    QList<SkippedExportItem> skippedItems; // 源文件不存在而没有导出的
    QStringList emptyZones;                // 没有可导出的零件、因而没有建文件夹的加工区
};

// 逐个加工区新建文件夹、复制文件、写“<加工区名称> - BOM 表.xlsx”。
// - 文件夹必须是这次新建的：folderName 已经存在时不写进去，整次导出失败。
// - 同一个文件夹里文件重名时加“ (2)”，BOM 表里写实际的文件名。
// - 源文件不见了的那一项跳过并记进 skippedItems；一项都没有的加工区不建文件夹。
// - 取消（cancelRequested 变为 true）或中途失败时，删掉这次建的文件夹和里面这次写的文件；
//   targetDir 原来不存在时，为它新建的各级目录空着的也删掉。
ExportResult ExportZones(const QString& targetDir, const QList<ExportZone>& zones, const QDate& date,
                         const std::atomic<bool>& cancelRequested, const ExportProgressCallback& onProgress);

// 把一个文件另存为 target，已存在就覆盖。先写到同一文件夹里的临时文件，写完再改名过去，
// 所以取消或失败时原来的 target 不受影响，临时文件也会删掉。onProgress 不能为空
ExportResult ExportOneFile(const QString& target, const QString& source, const std::atomic<bool>& cancelRequested,
                           const ExportProgressCallback& onProgress);

// 把若干文件复制到已有的文件夹 targetDir，不建子文件夹、不写 BOM 表。
// 不覆盖已有的文件：与已有的或彼此重名时加“ (2)”。源文件不见了的跳过并记进 skippedItems；
// 取消或失败时删掉这次写的文件。onProgress 不能为空
ExportResult ExportFilesTo(const QString& targetDir, const QList<ExportItem>& items,
                           const std::atomic<bool>& cancelRequested, const ExportProgressCallback& onProgress);

// 分块复制一个文件，块之间检查取消。只新建：target 已存在时失败。取消时删掉没写完的 target，返回 false
bool CopyFileInChunks(const QString& source, const QString& target, const std::atomic<bool>& cancelRequested,
                      const std::function<void(qint64 copiedBytes)>& onChunk = {});
