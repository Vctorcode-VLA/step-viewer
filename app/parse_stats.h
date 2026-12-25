// “上次解析”的统计：最近一次真正读 STEP（没有命中缓存）的各步用时和内存。只在手机布局下启用。
// 解析期间定时把“进行中”的记录写到数据目录，这样应用被系统关掉后，下次启动还能看到停在哪一步、占了多少内存。
// 记录里只有数字和步骤名，没有文件名、路径和零件名。只在界面线程使用。
#pragma once

#include <array>
#include <atomic>
#include <memory>

#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include "library/library_paths.h"

enum class ParseStep { CheckFile, ReadFile, Transfer, ProcessParts, WriteCache };
constexpr std::size_t kParseStepCount = 5;
using ParseStepTimes = std::array<qint64, kParseStepCount>; // 毫秒，以 ParseStep 为序号；-1 表示没有做这一步

class ParseStats : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("由 main.cpp 创建")
    Q_PROPERTY(Outcome outcome READ outcome NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed) // 标题右边的总用时或结果
    Q_PROPERTY(QString note READ note NOTIFY changed)       // 说明文字，可能为空
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)  // 各行的 name、value 和 isStep（缩进的小行）

public:
    // 设置页在解析期间看不到，所以界面上的 Running 都是启动时从磁盘读到的：上次在解析中途被关掉了
    enum Outcome { NoRecord, Running, Done, Cancelled, Failed };
    Q_ENUM(Outcome)

    // enabled 为 false 时什么都不做，也不读写文件
    ParseStats(const LibraryPaths& paths, bool enabled, QObject* parent = nullptr);

    // 以下由 StepDocument 调用。loadStarted 后还不知道会不会命中缓存，
    // 等 stepChanged 报告开始读 STEP 才算一次解析，在那之前不动上次的记录。
    // usedThreads 是实际的处理线程数，还不知道时为 0，由后台线程写入。
    void loadStarted(qint64 fileBytes, std::shared_ptr<const std::atomic<unsigned>> usedThreads);
    void stepChanged(ParseStep step, double progress); // progress 为负数表示没有细分进度
    // 每次读入结束时调用其中一个。从缓存打开的不算解析，不改动记录
    void loadDone(const ParseStepTimes& stepTimes, qint64 parts, qint64 instances, qint64 triangles);
    void loadCancelled();
    void loadFailed(const QString& reason);

    Outcome outcome() const { return m_record.outcome; }
    QString summary() const;
    QString note() const;
    QVariantList rows() const;

    Q_INVOKABLE void copyToClipboard() const;

signals:
    void changed();

private:
    struct Record {
        Outcome outcome = NoRecord;
        QDateTime startedAt;
        qint64 fileBytes = 0;
        qint64 elapsedMs = 0;
        ParseStep step = ParseStep::ReadFile; // 最后所在的步骤和它的进度
        double stepProgress = -1.0;
        qint64 memoryBytes = 0; // 最后一次采到的
        qint64 peakMemoryBytes = 0;
        int threads = 0; // 0 表示还不知道
        // 以下只在 Done 时有意义
        ParseStepTimes stepTimes = {-1, -1, -1, -1, -1};
        qint64 parts = 0;
        qint64 instances = 0;
        qint64 triangles = 0;
    };

    bool isParsing() const { return m_sampleTimer.isActive(); }
    void sample();
    void finish(Outcome outcome);
    void readRecord();
    void writeRecord() const;
    QString copyText() const;

    const bool m_enabled;
    const QString m_file;
    const qint64 m_totalMemoryBytes;
    Record m_record;
    QString m_failureReason; // 不写进文件：记录里只放数字和步骤名

    // 以下只在读入期间使用
    QTimer m_sampleTimer; // 从开始读 STEP 运行到这次读入结束
    QElapsedTimer m_loadTime;
    qint64 m_loadingFileBytes = 0;
    std::shared_ptr<const std::atomic<unsigned>> m_usedThreads;
};
