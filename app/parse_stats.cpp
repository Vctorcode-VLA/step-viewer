#include "app/parse_stats.h"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <thread>
#include <utility>

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QSysInfo>
#include <QVariantMap>

#include "app/library_list_models.h"
#include "app/process_memory.h"

namespace {

// 每次采样都写文件：应用被系统关掉时，留下的就是最多半秒之前的数字。文件不到 1 KB
constexpr int kSampleIntervalMs = 500;

struct StepName {
    const char* key;   // 记录文件里的写法
    const char* label; // 界面上的写法
};
constexpr std::array<StepName, kParseStepCount> kStepNames = {{{"checkFile", "校验文件"},
                                                              {"readFile", "读文件"},
                                                              {"transfer", "转换成几何"},
                                                              {"processParts", "处理零件"},
                                                              {"writeCache", "写缓存"}}};

// 记录文件里的写法，以 Outcome 为序号
constexpr std::array<const char*, 5> kOutcomeKeys = {"", "running", "done", "cancelled", "failed"};

QString StepLabel(ParseStep step)
{
    return QString::fromUtf8(kStepNames[std::size_t(step)].label);
}

QString DurationText(qint64 milliseconds)
{
    if (milliseconds < 0) {
        return QStringLiteral("—"); // 没有做这一步，例如 --no-cache 时的校验和写缓存
    }
    if (milliseconds < 1000) {
        return QStringLiteral("不到 1 秒");
    }
    const qint64 seconds = (milliseconds + 500) / 1000;
    return seconds < 60 ? QStringLiteral("%1 秒").arg(seconds)
                        : QStringLiteral("%1 分 %2 秒").arg(seconds / 60).arg(seconds % 60);
}

// 记录文件可能被改坏，进度不在 0 到 1 之间时也不能算出离谱的数
int ProgressPercent(double progress)
{
    return int(std::clamp(progress, 0.0, 1.0) * 100.0);
}

QString MemoryText(qint64 bytes)
{
    return bytes > 0 ? FormatSize(bytes) : QStringLiteral("—");
}

std::filesystem::path ToPath(const QString& file)
{
    return std::filesystem::path(file.toStdU16String());
}

} // namespace

ParseStats::ParseStats(const LibraryPaths& paths, bool enabled, QObject* parent)
    : QObject(parent), m_enabled(enabled),
      m_file(QDir(paths.dataRoot).filePath(QStringLiteral("last_parse_stats.json"))),
      m_totalMemoryBytes(enabled ? TotalPhysicalMemoryBytes() : 0)
{
    m_sampleTimer.setInterval(kSampleIntervalMs);
    connect(&m_sampleTimer, &QTimer::timeout, this, [this] {
        sample();
        writeRecord();
    });
    if (m_enabled) {
        readRecord();
    }
}

void ParseStats::loadStarted(qint64 fileBytes, std::shared_ptr<const std::atomic<unsigned>> usedThreads)
{
    if (!m_enabled) {
        return;
    }
    m_loadTime.start();
    m_loadingFileBytes = fileBytes;
    m_usedThreads = std::move(usedThreads);
}

void ParseStats::stepChanged(ParseStep step, double progress)
{
    if (!m_enabled || step == ParseStep::CheckFile) {
        return;
    }
    const bool isFirst = !isParsing();
    if (isFirst) {
        m_record = Record();
        m_record.outcome = Running;
        m_record.startedAt = QDateTime::currentDateTime().addMSecs(-m_loadTime.elapsed());
        m_record.fileBytes = m_loadingFileBytes;
        m_failureReason.clear();
    }
    m_record.step = step;
    m_record.stepProgress = progress;
    if (isFirst) {
        sample();
        writeRecord();
        m_sampleTimer.start();
    }
}

void ParseStats::loadDone(const ParseStepTimes& stepTimes, qint64 parts, qint64 instances, qint64 triangles)
{
    if (!isParsing()) {
        return;
    }
    m_record.stepTimes = stepTimes;
    m_record.parts = parts;
    m_record.instances = instances;
    m_record.triangles = triangles;
    finish(Done);
}

void ParseStats::loadCancelled()
{
    if (isParsing()) {
        finish(Cancelled);
    }
}

void ParseStats::loadFailed(const QString& reason)
{
    if (isParsing()) {
        m_failureReason = reason;
        finish(Failed);
    }
}

void ParseStats::sample()
{
    m_record.elapsedMs = m_loadTime.elapsed();
    m_record.memoryBytes = CurrentProcessMemoryBytes();
    m_record.peakMemoryBytes = std::max(m_record.peakMemoryBytes, m_record.memoryBytes);
    m_record.threads = int(m_usedThreads->load());
}

void ParseStats::finish(Outcome outcome)
{
    sample();
    m_sampleTimer.stop();
    m_record.outcome = outcome;
    if (outcome == Done) {
        // 总用时取后台线程记的各步之和，不用界面线程的时钟：安卓上应用在后台或熄屏时界面线程是停着的，
        // 读完后要等回到前台才走到这里，那段等待不该算进去
        m_record.elapsedMs = 0;
        for (const qint64 stepTime : m_record.stepTimes) {
            m_record.elapsedMs += std::max<qint64>(stepTime, 0);
        }
    }
    writeRecord();
    emit changed();
}

void ParseStats::readRecord()
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly)) {
        return; // 还没有解析过
    }
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    const auto outcome = std::find(kOutcomeKeys.begin() + 1, kOutcomeKeys.end(),
                                   json[QStringLiteral("outcome")].toString().toStdString());
    if (outcome == kOutcomeKeys.end()) {
        return; // 文件损坏，当作没有记录
    }
    m_record.outcome = Outcome(outcome - kOutcomeKeys.begin());
    m_record.startedAt = QDateTime::fromString(json[QStringLiteral("startedAt")].toString(), Qt::ISODate);
    m_record.fileBytes = json[QStringLiteral("fileBytes")].toInteger();
    m_record.elapsedMs = json[QStringLiteral("elapsedMs")].toInteger();
    const QString step = json[QStringLiteral("step")].toString();
    const QJsonObject stepTimes = json[QStringLiteral("stepTimesMs")].toObject();
    for (std::size_t index = 0; index < kParseStepCount; ++index) {
        const QString key = QString::fromLatin1(kStepNames[index].key);
        if (step == key) {
            m_record.step = ParseStep(index);
        }
        m_record.stepTimes[index] = stepTimes[key].toInteger(-1);
    }
    m_record.stepProgress = json[QStringLiteral("stepProgress")].toDouble(-1.0);
    m_record.memoryBytes = json[QStringLiteral("memoryBytes")].toInteger();
    m_record.peakMemoryBytes = json[QStringLiteral("peakMemoryBytes")].toInteger();
    m_record.threads = json[QStringLiteral("threads")].toInt();
    m_record.parts = json[QStringLiteral("parts")].toInteger();
    m_record.instances = json[QStringLiteral("instances")].toInteger();
    m_record.triangles = json[QStringLiteral("triangles")].toInteger();
}

void ParseStats::writeRecord() const
{
    QJsonObject json{{QStringLiteral("outcome"), QString::fromLatin1(kOutcomeKeys[m_record.outcome])},
                     {QStringLiteral("startedAt"), m_record.startedAt.toString(Qt::ISODate)},
                     {QStringLiteral("fileBytes"), m_record.fileBytes},
                     {QStringLiteral("elapsedMs"), m_record.elapsedMs},
                     {QStringLiteral("step"), QString::fromLatin1(kStepNames[std::size_t(m_record.step)].key)},
                     {QStringLiteral("stepProgress"), m_record.stepProgress},
                     {QStringLiteral("memoryBytes"), m_record.memoryBytes},
                     {QStringLiteral("peakMemoryBytes"), m_record.peakMemoryBytes},
                     {QStringLiteral("threads"), m_record.threads}};
    if (m_record.outcome == Done) {
        QJsonObject stepTimes;
        for (std::size_t index = 0; index < kParseStepCount; ++index) {
            stepTimes.insert(QString::fromLatin1(kStepNames[index].key), m_record.stepTimes[index]);
        }
        json.insert(QStringLiteral("stepTimesMs"), stepTimes);
        json.insert(QStringLiteral("parts"), m_record.parts);
        json.insert(QStringLiteral("instances"), m_record.instances);
        json.insert(QStringLiteral("triangles"), m_record.triangles);
    }

    // 先写临时文件再改名，进程在任何时候被结束都留下一份完整的记录。
    // 不用 QSaveFile：它会等数据真正落盘，写缓存时磁盘正忙，会卡住界面；这里只防进程被结束，不防断电
    const QString tempFile = m_file + QStringLiteral(".tmp");
    QFile file(tempFile);
    const QByteArray contents = QJsonDocument(json).toJson();
    bool isWritten = file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size() && file.flush();
    file.close();
    if (isWritten) {
        std::error_code error;
        std::filesystem::rename(ToPath(tempFile), ToPath(m_file), error);
        isWritten = !error;
    }
    if (!isWritten) {
        qWarning("解析统计没有写成"); // 只影响统计，解析照常进行
    }
}

QString ParseStats::summary() const
{
    switch (m_record.outcome) {
    case NoRecord:
        break;
    case Running:
        return QStringLiteral("没有完成");
    case Done:
        return DurationText(m_record.elapsedMs);
    case Cancelled:
        return QStringLiteral("已取消");
    case Failed:
        return QStringLiteral("失败");
    }
    return {};
}

QString ParseStats::note() const
{
    switch (m_record.outcome) {
    case NoRecord:
        return QStringLiteral("首次打开一个文件后，这里显示各步的用时和占用的内存。");
    case Running: {
        const QString position = m_record.stepProgress < 0.0
            ? QStringLiteral("应用在“%1”时被关闭。").arg(StepLabel(m_record.step))
            : QStringLiteral("应用在“%1”进行到 %2% 时被关闭。")
                  .arg(StepLabel(m_record.step))
                  .arg(ProgressPercent(m_record.stepProgress));
        return position + QStringLiteral("不是你自己关的话，多半是内存不够。");
    }
    case Failed:
        return m_failureReason;
    case Done:
    case Cancelled:
        break;
    }
    return {};
}

QVariantList ParseStats::rows() const
{
    QVariantList rows;
    const auto add = [&rows](const QString& name, const QString& value, bool isStep = false) {
        rows.append(QVariantMap{{QStringLiteral("name"), name},
                                {QStringLiteral("value"), value},
                                {QStringLiteral("isStep"), isStep}});
    };
    if (m_record.outcome == NoRecord) {
        return rows;
    }
    add(QStringLiteral("文件大小"), FormatSize(m_record.fileBytes));
    if (m_record.outcome == Done) {
        for (std::size_t index = 0; index < kParseStepCount; ++index) {
            add(StepLabel(ParseStep(index)), DurationText(m_record.stepTimes[index]), true);
        }
    } else {
        add(QStringLiteral("已用时"), DurationText(m_record.elapsedMs));
    }
    if (m_record.outcome == Running) {
        add(QStringLiteral("关闭前的内存"), MemoryText(m_record.memoryBytes));
    } else {
        add(QStringLiteral("内存峰值"), MemoryText(m_record.peakMemoryBytes));
    }
    add(QStringLiteral("手机内存"), MemoryText(m_totalMemoryBytes));
    if (m_record.threads > 0) {
        add(QStringLiteral("处理线程"), QStringLiteral("%1 个").arg(m_record.threads));
    }
    return rows;
}

QString ParseStats::copyText() const
{
    QStringList lines;
    lines.append(QStringLiteral("STEP 查看器 %1 · 上次解析").arg(QCoreApplication::applicationVersion()));

    const bool isDone = m_record.outcome == Done;
    lines.append(QStringLiteral("结果：") + (isDone ? QStringLiteral("完成")
                                            : m_record.outcome == Running ? QStringLiteral("没有完成，应用被关闭")
                                                                          : summary()));
    if (!m_failureReason.isEmpty()) {
        lines.append(QStringLiteral("原因：") + m_failureReason);
    }
    // 从缓存打开不改写记录，有了时间才分得清贴回来的是不是刚才那一次
    lines.append(QStringLiteral("开始时间：") + m_record.startedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    if (!isDone) {
        const QString progress = m_record.stepProgress < 0.0
            ? QString()
            : QStringLiteral(" %1%").arg(ProgressPercent(m_record.stepProgress));
        lines.append(QStringLiteral("停在：") + StepLabel(m_record.step) + progress);
    }
    lines.append(QStringLiteral("文件大小：") + FormatSize(m_record.fileBytes));
    lines.append((isDone ? QStringLiteral("总用时：") : QStringLiteral("已用时：")) + DurationText(m_record.elapsedMs));
    if (isDone) {
        QStringList steps;
        for (std::size_t index = 0; index < kParseStepCount; ++index) {
            steps.append(StepLabel(ParseStep(index)) + QLatin1Char(' ') + DurationText(m_record.stepTimes[index]));
        }
        lines.append(steps.join(QStringLiteral("，")));
    }
    if (m_record.outcome == Running) {
        lines.append(QStringLiteral("关闭前的内存：") + MemoryText(m_record.memoryBytes));
    }
    lines.append(QStringLiteral("内存峰值：") + MemoryText(m_record.peakMemoryBytes));
    lines.append(QStringLiteral("手机内存：") + MemoryText(m_totalMemoryBytes));
    lines.append(QStringLiteral("处理线程：%1（处理器 %2 核）")
                     .arg(m_record.threads > 0 ? QStringLiteral("%1 个").arg(m_record.threads)
                                               : QStringLiteral("还没有开始"))
                     .arg(std::thread::hardware_concurrency()));
    if (isDone) {
        lines.append(QStringLiteral("零件 %1 种，实例 %2 个，三角形 %3 个")
                         .arg(m_record.parts)
                         .arg(m_record.instances)
                         .arg(m_record.triangles));
    }
    lines.append(QStringLiteral("系统：%1，%2").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture()));
    return lines.join(QLatin1Char('\n'));
}

void ParseStats::copyToClipboard() const
{
    QGuiApplication::clipboard()->setText(copyText());
}
