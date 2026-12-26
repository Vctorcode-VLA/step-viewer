// 加工区导出：文件名处理、xlsx 写出、导出成文件夹。用法：check_machining_export <工作目录>
// 工作目录每次运行前清空

#include <atomic>
#include <cstdio>
#include <exception>
#include <stdexcept>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QStringList>
#include <QXmlStreamReader>

#include "library/export_names.h"
#include "library/machining_export.h"
#include "library/xlsx_writer.h"

namespace {

QString g_workDir;

void ExpectEqual(const QString& actual, const QString& expected, const char* what)
{
    if (actual == expected) {
        return;
    }
    throw std::runtime_error(QStringLiteral("%1：期望“%2”，实际“%3”")
                                 .arg(QString::fromUtf8(what), expected, actual)
                                 .toStdString());
}

void Expect(bool condition, const char* what)
{
    if (!condition) {
        throw std::runtime_error(what);
    }
}

QByteArray ReadAll(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("无法读取 " + path.toStdString());
    }
    return file.readAll();
}

void CheckSafeFileNames()
{
    ExpectEqual(SafeFileName(QStringLiteral("a<b>c:d\"e/f\\g|h?i*j\tk")),
                QStringLiteral("a_b_c_d_e_f_g_h_i_j_k"), "非法字符没有换掉");
    ExpectEqual(SafeFileName(QStringLiteral("  上盖. . ")), QStringLiteral("上盖"), "开头空格或末尾点、空格没有去掉");
    ExpectEqual(SafeFileName(QStringLiteral("con.step")), QStringLiteral("_con.step"), "带扩展名的保留名");
    ExpectEqual(SafeFileName(QStringLiteral("Lpt9")), QStringLiteral("_Lpt9"), "保留名");
    ExpectEqual(SafeFileName(QStringLiteral("COM10")), QStringLiteral("COM10"), "不是保留名的被改了");
    ExpectEqual(SafeFileName(QStringLiteral(" .. ")), QStringLiteral("未命名"), "空名");
}

void CheckLongFileNames()
{
    ExpectEqual(SafeFileName(QString(130, QLatin1Char('a'))), QString(120, QLatin1Char('a')), "超长的名称没有截短");
    ExpectEqual(SafeFileName(QString(119, QLatin1Char('a')) + QStringLiteral(".尾巴")),
                QString(119, QLatin1Char('a')), "截短后末尾的点没有去掉");
}

void CheckUniqueNames()
{
    const QString step = QStringLiteral(".step");

    UniqueNames repeated;
    ExpectEqual(repeated.take(QStringLiteral("上盖"), step), QStringLiteral("上盖.step"), "第一个名字");
    ExpectEqual(repeated.take(QStringLiteral("上盖"), step), QStringLiteral("上盖 (2).step"), "第二个同名");
    ExpectEqual(repeated.take(QStringLiteral("上盖"), step), QStringLiteral("上盖 (3).step"), "第三个同名");

    UniqueNames caseInsensitive;
    caseInsensitive.take(QStringLiteral("ABC"), step);
    ExpectEqual(caseInsensitive.take(QStringLiteral("abc"), step), QStringLiteral("abc (2).step"),
                "只差大小写的名字");

    UniqueNames occupied;
    occupied.take(QStringLiteral("X (2)"), step);
    occupied.take(QStringLiteral("X"), step);
    ExpectEqual(occupied.take(QStringLiteral("X"), step), QStringLiteral("X (3).step"), "编号已被直接占用");
}

// 下面是只认“存储”方式的读取代码，和被测代码各写各的

quint32 Read16(const QByteArray& data, qsizetype at)
{
    Expect(at >= 0 && at + 2 <= data.size(), "zip 读取越界");
    return static_cast<quint8>(data[at]) | (static_cast<quint8>(data[at + 1]) << 8);
}

quint32 Read32(const QByteArray& data, qsizetype at)
{
    return Read16(data, at) | (Read16(data, at + 2) << 16);
}

quint32 BitwiseCrc32(const QByteArray& data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (const char byte : data) {
        crc ^= static_cast<quint8>(byte);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

struct Entry {
    QString name;
    QByteArray data;
};

QList<Entry> Unzip(const QByteArray& zip)
{
    const qsizetype end = zip.size() - 22;
    Expect(Read32(zip, end) == 0x06054b50, "找不到 zip 结尾记录");
    const quint32 count = Read16(zip, end + 10);
    qsizetype at = Read32(zip, end + 16);
    QList<Entry> entries;
    for (quint32 i = 0; i < count; ++i) {
        Expect(Read32(zip, at) == 0x02014b50, "中央目录签名不对");
        Expect(Read16(zip, at + 10) == 0, "条目不是存储方式");
        const quint32 crc = Read32(zip, at + 16);
        const quint32 size = Read32(zip, at + 20);
        Expect(Read32(zip, at + 24) == size, "压缩前后大小不同");
        const quint32 nameLength = Read16(zip, at + 28);
        const qsizetype local = Read32(zip, at + 42);
        const QByteArray name = zip.mid(at + 46, nameLength);

        Expect(Read32(zip, local) == 0x04034b50, "本地文件头签名不对");
        Expect(Read32(zip, local + 14) == crc && Read32(zip, local + 18) == size
                   && Read32(zip, local + 22) == size && zip.mid(local + 30, Read16(zip, local + 26)) == name,
               "本地文件头和中央目录不一致");
        const QByteArray data = zip.mid(local + 30 + Read16(zip, local + 26) + Read16(zip, local + 28), size);
        Expect(data.size() == static_cast<qsizetype>(size) && BitwiseCrc32(data) == crc, "条目的 CRC 或大小不对");

        entries.append({QString::fromUtf8(name), data});
        at += 46 + nameLength + Read16(zip, at + 30) + Read16(zip, at + 32);
    }
    Expect(at == end, "中央目录长度不对");
    return entries;
}

// 每个单元格读成“引用|样式|类型|内容”
QStringList ReadCells(const QByteArray& xml)
{
    QXmlStreamReader reader(xml);
    QStringList cells;
    QString reference;
    QString style;
    QString type;
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        if (reader.name() == QLatin1String("c")) {
            reference = reader.attributes().value(QLatin1String("r")).toString();
            style = reader.attributes().value(QLatin1String("s")).toString();
            type = reader.attributes().value(QLatin1String("t")).toString();
        } else if (reader.name() == QLatin1String("t") || reader.name() == QLatin1String("v")) {
            cells.append(QStringList{reference, style, type, reader.readElementText()}.join(QLatin1Char('|')));
        }
    }
    Expect(!reader.hasError(), "sheet1.xml 不是合法的 XML");
    return cells;
}

QString TablePath()
{
    Expect(QDir().mkpath(g_workDir + QStringLiteral("/表格")), "无法建立工作目录");
    return g_workDir + QStringLiteral("/表格/加工区 - BOM 表.xlsx");
}

void CheckXlsxContent()
{
    XlsxSheet sheet;
    sheet.name = QStringLiteral("BOM");
    sheet.columnWidths = {12, 30.5};
    sheet.rows = {
        {XlsxCell::Text(QStringLiteral("名称"), true), XlsxCell::Text(QStringLiteral("数量"), true)},
        {},
        {XlsxCell::Text(QStringLiteral("盖板 <&\"> %1") + QChar(0x01)), XlsxCell::Number(2),
         XlsxCell::Text(QString()), XlsxCell::Number(0.125)},
    };
    const QString path = TablePath();
    WriteXlsx(path, sheet);

    const QList<Entry> entries = Unzip(ReadAll(path));
    QStringList names;
    for (const Entry& entry : entries) {
        names.append(entry.name);
    }
    ExpectEqual(names.join(QLatin1Char(' ')),
                QStringLiteral("[Content_Types].xml _rels/.rels xl/workbook.xml xl/_rels/workbook.xml.rels "
                               "xl/styles.xml xl/worksheets/sheet1.xml"),
                "部件或顺序不对");
    ExpectEqual(ReadCells(entries.last().data).join(QLatin1Char('\n')),
                QStringLiteral("A1|1|inlineStr|名称\n"
                               "B1|1|inlineStr|数量\n"
                               "A3||inlineStr|盖板 <&\"> %1\n"
                               "B3|||2\n"
                               "D3|||0.125"),
                "单元格内容不对");
}

// 下面是导出成文件夹的检查

QString FreshDir(const char* name)
{
    const QString path = g_workDir + QLatin1Char('/') + QString::fromUtf8(name);
    Expect(QDir().mkpath(path), "无法建立工作目录");
    return path;
}

void WriteBytes(const QString& path, const QByteArray& content)
{
    QFile file(path);
    Expect(file.open(QIODevice::WriteOnly) && file.write(content) == content.size(), "无法准备测试文件");
}

// 内容有变化的数据，分块复制时块的顺序错了能看出来
QByteArray Pattern(qsizetype size)
{
    QByteArray data(size, Qt::Uninitialized);
    for (qsizetype i = 0; i < size; ++i) {
        data[i] = static_cast<char>((i * 31 + i / 4096) & 0xFF);
    }
    return data;
}

ExportItem Item(const QString& name, const QString& sourceFile)
{
    ExportItem item;
    item.name = name;
    item.extension = QStringLiteral(".step");
    item.sourceFile = sourceFile;
    return item;
}

ExportZone Zone(const QString& name, const QList<ExportItem>& items)
{
    ExportZone zone;
    zone.name = name;
    zone.folderName = name;
    zone.items = items;
    return zone;
}

QStringList Entries(const QString& dir)
{
    return QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
}

QString BomCells(const QString& path)
{
    return ReadCells(Unzip(ReadAll(path)).last().data).join(QLatin1Char('\n'));
}

ExportResult Export(const QString& targetDir, const QList<ExportZone>& zones)
{
    const std::atomic<bool> cancelRequested{false};
    return ExportZones(targetDir, zones, QDate(2026, 3, 5), cancelRequested, {});
}

void CheckFolderPlan()
{
    const QString target = FreshDir("plan");
    Expect(QDir(target).mkdir(QStringLiteral("CNC 加工")) && QDir(target).mkdir(QStringLiteral("Laser")),
           "无法准备已有文件夹");

    const QList<ExportFolderPlan> plans = PlanExportFolders(
        target, {QStringLiteral("CNC 加工"), QStringLiteral("A/B"), QStringLiteral("A_B"), QStringLiteral("LASER")});
    QStringList lines;
    for (const ExportFolderPlan& plan : plans) {
        lines.append(plan.folderName + (plan.nameTaken ? QStringLiteral("|已存在") : QString()));
    }
    ExpectEqual(lines.join(QLatin1Char('\n')),
                QStringLiteral("CNC 加工 (2)|已存在\nA_B\nA_B (2)\nLASER (2)|已存在"), "文件夹名不对");
}

void CheckExport()
{
    const QString sources = FreshDir("export-source");
    const QString target = g_workDir + QStringLiteral("/export-target/还没有的一层");
    const QByteArray large = Pattern(3 * 1024 * 1024 + 17);
    const QByteArray small = "small";
    WriteBytes(sources + QStringLiteral("/large"), large);
    WriteBytes(sources + QStringLiteral("/small"), small);

    ExportItem first = Item(QStringLiteral("x"), sources + QStringLiteral("/large"));
    first.origin = QStringLiteral("总装.step");
    first.quantity = 3;
    first.sizeText = QStringLiteral("10 × 20 × 30");
    first.note = QStringLiteral("去毛刺");
    ExportZone zone = Zone(QStringLiteral("车"), {first, Item(QStringLiteral("x"), sources + QStringLiteral("/small"))});
    zone.process = QStringLiteral("车削");
    zone.material = QStringLiteral("6061");

    qint64 done = 0;
    qint64 total = 0;
    const std::atomic<bool> cancelRequested{false};
    const ExportResult result = ExportZones(
        target, {zone, Zone(QStringLiteral("铣"), {Item(QStringLiteral("y"), sources + QStringLiteral("/small"))})},
        QDate(2026, 3, 5), cancelRequested, [&](const ExportProgress& progress) {
            done = progress.doneBytes;
            total = progress.totalBytes;
        });

    Expect(!result.cancelled && result.stepFileCount == 3, "导出结果的状态或文件数不对");
    Expect(total == large.size() + 2 * small.size() && done == total, "进度的字节数不对");
    ExpectEqual(result.folders.join(QLatin1Char('\n')),
                QDir::toNativeSeparators(QDir(target).absoluteFilePath(QStringLiteral("车"))) + QLatin1Char('\n')
                    + QDir::toNativeSeparators(QDir(target).absoluteFilePath(QStringLiteral("铣"))),
                "返回的文件夹不对");

    const QString folder = target + QStringLiteral("/车/");
    Expect(Entries(folder)
               == QStringList({QStringLiteral("x (2).step"), QStringLiteral("x.step"), QStringLiteral("车 - BOM 表.xlsx")}),
           "文件夹里的文件不对");
    Expect(ReadAll(folder + QStringLiteral("x.step")) == large
               && ReadAll(folder + QStringLiteral("x (2).step")) == small
               && ReadAll(target + QStringLiteral("/铣/y.step")) == small,
           "导出文件的内容和源文件不同");
    Expect(QFile::exists(target + QStringLiteral("/铣/铣 - BOM 表.xlsx")), "第二个加工区没有 BOM 表");

    ExpectEqual(BomCells(folder + QStringLiteral("车 - BOM 表.xlsx")),
                QStringLiteral("A1|1|inlineStr|加工区\nB1||inlineStr|车\n"
                               "A2|1|inlineStr|工艺\nB2||inlineStr|车削\n"
                               "A3|1|inlineStr|材料\nB3||inlineStr|6061\n"
                               "A4|1|inlineStr|导出日期\nB4||inlineStr|2026-03-05\n"
                               "A6|1|inlineStr|序号\nB6|1|inlineStr|零件名称\nC6|1|inlineStr|STEP 文件名\n"
                               "D6|1|inlineStr|来源\nE6|1|inlineStr|数量\nF6|1|inlineStr|工艺\n"
                               "G6|1|inlineStr|材料\nH6|1|inlineStr|外形尺寸（mm）\nI6|1|inlineStr|备注\n"
                               "A7|||1\nB7||inlineStr|x\nC7||inlineStr|x.step\nD7||inlineStr|总装.step\nE7|||3\n"
                               "F7||inlineStr|车削\nG7||inlineStr|6061\nH7||inlineStr|10 × 20 × 30\nI7||inlineStr|去毛刺\n"
                               "A8|||2\nB8||inlineStr|x\nC8||inlineStr|x (2).step\nE8|||1\n"
                               "F8||inlineStr|车削\nG8||inlineStr|6061"),
                "BOM 表内容不对");
}

void CheckMissingSources()
{
    const QString sources = FreshDir("missing-source");
    const QString target = FreshDir("missing-target");
    const QString present = sources + QStringLiteral("/present");
    const QString gone = sources + QStringLiteral("/gone");
    WriteBytes(present, "data");

    ExportItem mismatched = Item(QStringLiteral("d"), QString()); // 装配体里没有拆出来的零件
    mismatched.origin = QStringLiteral("总装.step");
    mismatched.skipReason = ExportSkipReason::PartNotFound;

    const ExportResult result =
        Export(target, {Zone(QStringLiteral("甲"), {Item(QStringLiteral("a"), present), Item(QStringLiteral("b"), gone),
                                                   Item(QStringLiteral("c"), present)}),
                        Zone(QStringLiteral("乙"), {mismatched})});

    QStringList skipped;
    for (const SkippedExportItem& item : result.skippedItems) {
        skipped.append(QStringLiteral("%1|%2|%3|%4").arg(item.zoneName, item.name, item.origin).arg(int(item.reason)));
    }
    ExpectEqual(skipped.join(QLatin1Char('\n')), QStringLiteral("甲|b||0\n乙|d|总装.step|1"), "跳过的项或原因不对");
    ExpectEqual(result.emptyZones.join(QLatin1Char('\n')), QStringLiteral("乙"), "空加工区不对");
    Expect(Entries(target) == QStringList{QStringLiteral("甲")}, "没有可导出零件的加工区建了文件夹");

    QStringList rows;
    const QStringList cells = BomCells(target + QStringLiteral("/甲/甲 - BOM 表.xlsx")).split(QLatin1Char('\n'));
    for (const QString& cell : cells) {
        if (cell.startsWith(QLatin1String("A7|")) || cell.startsWith(QLatin1String("B7|"))
            || cell.startsWith(QLatin1String("A8|")) || cell.startsWith(QLatin1String("B8|"))
            || cell.startsWith(QLatin1String("A9|"))) {
            rows.append(cell);
        }
    }
    ExpectEqual(rows.join(QLatin1Char('\n')),
                QStringLiteral("A7|||1\nB7||inlineStr|a\nA8|||2\nB8||inlineStr|c"), "跳过后的行或序号不对");
}

void CheckExistingFolderUntouched()
{
    const QString sources = FreshDir("existing-source");
    const QString target = FreshDir("existing-target");
    const QString source = sources + QStringLiteral("/part");
    WriteBytes(source, "data");
    Expect(QDir(target).mkdir(QStringLiteral("旧")), "无法准备已有文件夹");
    WriteBytes(target + QStringLiteral("/旧/原有.txt"), "keep");

    bool failed = false;
    try {
        Export(target, {Zone(QStringLiteral("新"), {Item(QStringLiteral("a"), source)}),
                        Zone(QStringLiteral("旧"), {Item(QStringLiteral("b"), source)})});
    } catch (const std::runtime_error& error) {
        failed = QString::fromUtf8(error.what()).startsWith(QStringLiteral("文件夹已经存在："));
    }
    Expect(failed, "往已有的文件夹导出没有报错");
    Expect(Entries(target) == QStringList{QStringLiteral("旧")}, "失败后这次建的文件夹没有清掉");
    Expect(Entries(target + QStringLiteral("/旧")) == QStringList{QStringLiteral("原有.txt")}
               && ReadAll(target + QStringLiteral("/旧/原有.txt")) == "keep",
           "已有的文件夹被改动了");
}

void CheckCancel()
{
    const QString sources = FreshDir("cancel-source");
    const QString base = FreshDir("cancel-target");
    const QString target = base + QStringLiteral("/notyet/deeper");
    const QString small = sources + QStringLiteral("/small");
    const QString large = sources + QStringLiteral("/large");
    WriteBytes(small, "data");
    WriteBytes(large, Pattern(3 * 1024 * 1024));

    std::atomic<bool> cancelRequested{false};
    const ExportResult result = ExportZones(
        target,
        {Zone(QStringLiteral("先"), {Item(QStringLiteral("a"), small)}),
         Zone(QStringLiteral("后"), {Item(QStringLiteral("b"), large)})},
        QDate(2026, 3, 5), cancelRequested, [&](const ExportProgress& progress) {
            if (progress.currentFile == QLatin1String("b.step")) {
                cancelRequested = true;
            }
        });

    Expect(result.cancelled && result.folders.isEmpty() && result.stepFileCount == 0, "取消的返回值不对");
    Expect(QDir(base).exists() && Entries(base).isEmpty(), "取消后留下了这次建的文件夹或目标目录");
}

void CheckExportFilesKeepsExisting()
{
    const QString sources = FreshDir("files-source");
    const QString target = FreshDir("files-target");
    const QString source = sources + QStringLiteral("/part");
    WriteBytes(source, "new");
    WriteBytes(target + QStringLiteral("/a.step"), "old");

    const std::atomic<bool> cancelRequested{false};
    ExportFilesTo(target, {Item(QStringLiteral("a"), source)}, cancelRequested, [](const ExportProgress&) {});

    Expect(ReadAll(target + QStringLiteral("/a.step")) == "old", "已有的同名文件被改动了");
    Expect(Entries(target) == QStringList({QStringLiteral("a (2).step"), QStringLiteral("a.step")})
               && ReadAll(target + QStringLiteral("/a (2).step")) == "new",
           "重名的文件没有存成“a (2).step”");
}

void CheckExportOneFileCancel()
{
    const QString sources = FreshDir("one-source");
    const QString target = FreshDir("one-target");
    const QString source = sources + QStringLiteral("/part");
    const QString existing = target + QStringLiteral("/a.step");
    WriteBytes(source, "new");
    WriteBytes(existing, "old");

    const std::atomic<bool> cancelRequested{true};
    const ExportResult result = ExportOneFile(existing, source, cancelRequested, [](const ExportProgress&) {});

    Expect(result.cancelled, "取消的返回值不对");
    Expect(ReadAll(existing) == "old", "取消后原来的目标文件被改动了");
    Expect(Entries(target) == QStringList{QStringLiteral("a.step")}, "取消后留下了临时文件");
}

void CheckReadOnlySource()
{
    const QString sources = FreshDir("readonly-source");
    const QString target = FreshDir("readonly-target");
    const QString source = sources + QStringLiteral("/part");
    WriteBytes(source, "data");
    Expect(QFile::setPermissions(source, QFileDevice::ReadOwner | QFileDevice::ReadUser)
               && !QFileInfo(source).isWritable(),
           "无法把源文件设成只读");

    Export(target, {Zone(QStringLiteral("区"), {Item(QStringLiteral("a"), source)})});
    const bool writable = QFileInfo(target + QStringLiteral("/区/a.step")).isWritable();
    QFile::setPermissions(source, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    Expect(writable, "导出的副本是只读的");
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    const QStringList arguments = application.arguments();
    if (arguments.size() != 2) {
        std::fprintf(stderr, "用法：check_machining_export <工作目录>\n");
        return 2;
    }
    g_workDir = arguments.at(1);

    try {
        Expect(QDir(g_workDir).removeRecursively() && QDir().mkpath(g_workDir), "无法清空工作目录");
        CheckSafeFileNames();
        CheckLongFileNames();
        CheckUniqueNames();
        CheckXlsxContent();
        CheckFolderPlan();
        CheckExport();
        CheckMissingSources();
        CheckExistingFolderUntouched();
        CheckCancel();
        CheckExportFilesKeepsExisting();
        CheckExportOneFileCancel();
        CheckReadOnlySource();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "检查失败：%s\n", error.what());
        return 1;
    }
    std::printf("检查通过\n");
    return 0;
}
