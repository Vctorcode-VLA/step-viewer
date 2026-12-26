// 界面用的加工区：把 MachiningStore 里的加工区和登记整理成列表模型，在后台线程里导出文件夹和 BOM 表。
// 只在界面线程里使用。文件库不可用时列表为空，写操作一律失败。
#pragma once

#include <atomic>
#include <functional>
#include <memory>

#include <QAbstractItemModel>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include "app/library_list_models.h"
#include "library/machining_export.h"
#include "library/machining_store.h"

class AppSettings;
class FileLibrary;
struct FileRecord;
class QThread;
class StepDocument;

// 加工区列表的一行：加工区的标题行，或展开时跟在它后面的一个零件
struct MachiningRow {
    enum Role {
        IsZoneRole = Qt::UserRole + 1,
        ZoneIdRole,
        IsLastInZoneRole,
        NameRole,
        // 标题行
        ProcessRole,
        MaterialRole,
        ExpandedRole,
        KindCountRole,
        PieceCountRole,
        // 零件行
        ItemIdRole,
        OriginRole,
        QuantityRole,
        NoteRole,
        ThumbnailUrlRole,
        IsPartRole,
    };

    qint64 key = 0; // 标题行是负的加工区 id，零件行是登记的 id
    qint64 zoneId = 0;
    bool isLastInZone = false; // 这个加工区当前显示的最后一行
    QString name;              // 零件行：文件库里的文件名，或装配体零件的名称

    QString process;
    QString material;
    bool expanded = false;
    int kindCount = 0;
    int pieceCount = 0;

    QString origin; // 装配体零件所属的文件名，整个文件时为空
    int quantity = 0;
    QString note;
    QUrl thumbnailUrl;
    bool isPart = false;

    bool operator==(const MachiningRow& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

class MachiningZones : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("由 main.cpp 创建")

    Q_PROPERTY(QAbstractItemModel* rows READ rows CONSTANT)
    // 按建立的先后，每项有 zoneId、name、process、material、kindCount 和 pieceCount
    Q_PROPERTY(QVariantList zones READ zones NOTIFY zonesChanged)
    Q_PROPERTY(int zoneCount READ zoneCount NOTIFY zonesChanged)
    Q_PROPERTY(int kindCount READ kindCount NOTIFY zonesChanged)   // 各加工区的合计
    Q_PROPERTY(int pieceCount READ pieceCount NOTIFY zonesChanged) // 同上
    // 候选清单，每项有 optionId 和 name
    Q_PROPERTY(QVariantList processes READ processes NOTIFY optionsChanged)
    Q_PROPERTY(QVariantList materials READ materials NOTIFY optionsChanged)

    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

    Q_PROPERTY(bool exporting READ exporting NOTIFY exportStateChanged)
    Q_PROPERTY(double exportProgress READ exportProgress NOTIFY exportStateChanged) // 0 到 1
    Q_PROPERTY(QString exportStatus READ exportStatus NOTIFY exportStateChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY exportStateChanged) // 已请求取消，还没停下

public:
    // 三个参数都要比本对象存在得久。document 用来登记零件，以及避免与读入模型同时使用内核
    MachiningZones(FileLibrary& library, AppSettings& settings, const StepDocument& document,
                   QObject* parent = nullptr);
    ~MachiningZones() override;

    QAbstractItemModel* rows() { return &m_rows; }
    QVariantList zones() const { return m_zoneList; }
    int zoneCount() const { return int(m_zoneList.size()); }
    int kindCount() const { return int(m_items.size()); }
    int pieceCount() const;
    QVariantList processes() const { return m_processes; }
    QVariantList materials() const { return m_materials; }
    QString errorText() const { return m_errorText; }
    bool exporting() const { return m_exportWorker != nullptr; }
    double exportProgress() const { return m_exportProgress; }
    QString exportStatus() const { return m_exportStatus; }
    bool cancelling() const;

    // 写操作：失败时返回 false（createZone 和 addOption 返回 0，addFiles 和 addParts 返回 -1），原因在 errorText 里
    Q_INVOKABLE qint64 createZone(const QString& name, const QString& process, const QString& material);
    Q_INVOKABLE bool updateZone(qint64 zoneId, const QString& name, const QString& process, const QString& material);
    Q_INVOKABLE bool deleteZone(qint64 zoneId);
    // 返回新登记的条数，已经在里面的不重复登记。成功后展开这个加工区
    Q_INVOKABLE int addFiles(qint64 zoneId, const QList<qint64>& fileIds);
    // 登记当前显示的模型里的零件。fileId 是它在文件库里的文件，partIndexes 是 LoadedModel::parts 的序号。
    // 其余同 addFiles
    Q_INVOKABLE int addParts(qint64 zoneId, qint64 fileId, const QList<int>& partIndexes);
    Q_INVOKABLE bool setQuantity(qint64 itemId, int quantity);
    Q_INVOKABLE bool setNote(qint64 itemId, const QString& note);
    Q_INVOKABLE bool removeItem(qint64 itemId);
    Q_INVOKABLE qint64 addOption(int kind, const QString& name); // kind：0 工艺，1 材料
    Q_INVOKABLE bool renameOption(qint64 optionId, const QString& name);
    Q_INVOKABLE bool deleteOption(qint64 optionId);

    Q_INVOKABLE void toggleExpanded(qint64 zoneId); // 只记在内存里，启动时全部展开
    Q_INVOKABLE int zoneCountOfFile(qint64 fileId); // 这个文件在几个加工区里有登记

    // 导出到 folder 时各加工区的文件夹名，只算不写。每项有 zoneId、name、folderName 和 nameTaken；
    // folder 不是本机文件夹时返回空列表
    Q_INVOKABLE QVariantList planExport(const QList<qint64>& zoneIds, const QUrl& folder) const;
    // 这几个加工区里来自装配体的零件：partCount 是种数（几个加工区里都有的算一种），assemblyNames 是所属文件的名称
    Q_INVOKABLE QVariantMap assemblyPartsIn(const QList<qint64>& zoneIds) const;
    // 以下两个在后台进行，结果由 exportFinished 给出。已有导出在进行时忽略；
    // 没能开始时不发 exportFinished，原因在 errorText 里。
    // 有装配体零件时要用内核重新读装配体：正在读入模型时不能开始，导出期间也不能开始读入模型（由 Main.qml 保证）
    Q_INVOKABLE void startExport(const QList<qint64>& zoneIds, const QUrl& folder);
    // 只有一个文件时 target 是要写的文件，已存在就覆盖；多个文件时是文件夹，不覆盖已有的文件
    Q_INVOKABLE void exportFiles(const QList<qint64>& fileIds, const QUrl& target);
    Q_INVOKABLE void cancelExport();
    Q_INVOKABLE void showInFolder(const QString& path); // 用系统的文件管理器打开这个文件夹

    Q_INVOKABLE void clearError() { setErrorText(QString()); }

    void stopExport(); // 程序结束前调用：取消正在进行的导出并等它停下，不再发 exportFinished

signals:
    void zonesChanged();
    void optionsChanged();
    void errorTextChanged();
    void exportStateChanged();
    // kind（"zones" 或 "files"）、cancelled、error（成功时为空串）、targetDir、folders、stepFileCount、
    // bomCount、skippedItems、emptyZones。skippedItems 每项有 zoneName、name、origin（装配体零件所属的文件名）
    // 和 reason："missing" 文件找不到了，"mismatch" 与登记时的对不上，"failed" 没能写出
    void exportFinished(const QVariantMap& result);

private:
    struct ExportJob;
    using ExportStatusCallback = std::function<void(double progress, const QString& status)>; // progress 为 0 到 1
    using ExportTask = std::function<ExportResult(const std::atomic<bool>&, const ExportStatusCallback&)>;

    template <typename Operation>
    bool write(Operation&& operation);
    void loadRecords(); // 出错时抛异常，原有的记录不变
    void reload();      // 重读并刷新，出错时记进 errorText
    void refreshRows();
    void setErrorText(const QString& text);

    QList<MachiningZoneRecord> zonesByIds(const QList<qint64>& zoneIds) const; // 按给定的顺序，不存在的略过
    ExportItem exportItemOf(const FileRecord& file) const;
    void runExport(const QString& kind, const QString& targetDir, ExportTask task);
    void showExportProgress(double progress, const QString& status);
    void finishExport(const ExportJob& job);

    FileLibrary& m_library;
    AppSettings& m_settings;
    const StepDocument& m_document;

    QList<MachiningZoneRecord> m_zoneRecords;
    QList<MachiningItemRecord> m_items;
    QSet<qint64> m_collapsedZones;
    RecordListModel<MachiningRow> m_rows;
    QVariantList m_zoneList;
    QVariantList m_processes;
    QVariantList m_materials;
    QString m_errorText;

    QThread* m_exportWorker = nullptr; // 一次只有一个导出
    std::shared_ptr<ExportJob> m_exportJob;
    double m_exportProgress = 0.0;
    QString m_exportStatus;
};
