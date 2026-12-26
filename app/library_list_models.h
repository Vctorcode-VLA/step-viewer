// 文件库界面用的列表模型：把一组记录按给定的顺序提供给 QML。
// 换成新的一组记录时只通知实际的增删、移动和改动，界面的滚动位置和其余条目不受影响。
#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariant>

// Record 要有唯一的 key、operator==、value(role) 和静态的 roleNames()
template <typename Record>
class RecordListModel : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override
    {
        return parent.isValid() ? 0 : int(m_records.size());
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        const bool isValid = checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid);
        return isValid ? m_records[index.row()].value(role) : QVariant();
    }

    QHash<int, QByteArray> roleNames() const override { return Record::roleNames(); }

    void setRecords(const QList<Record>& records)
    {
        QSet<qint64> keys;
        for (const Record& record : records) {
            keys.insert(record.key);
        }
        for (int row = int(m_records.size()) - 1; row >= 0; --row) {
            if (!keys.contains(m_records[row].key)) {
                beginRemoveRows({}, row, row);
                m_records.removeAt(row);
                endRemoveRows();
            }
        }
        // 每一步之后，前 row + 1 行都与 records 一致
        for (int row = 0; row < records.size(); ++row) {
            const int current = findRow(records[row].key, row);
            if (current < 0) {
                beginInsertRows({}, row, row);
                m_records.insert(row, records[row]);
                endInsertRows();
                continue;
            }
            if (current != row) {
                beginMoveRows({}, current, current, {}, row);
                m_records.move(current, row);
                endMoveRows();
            }
            replaceRow(row, records[row]);
        }
    }

    bool contains(qint64 key) const { return findRow(key, 0) >= 0; }
    const QList<Record>& records() const { return m_records; }

    // 只更新已有的一条，不在列表里时忽略
    void updateRecord(const Record& record)
    {
        const int row = findRow(record.key, 0);
        if (row >= 0) {
            replaceRow(row, record);
        }
    }

private:
    int findRow(qint64 key, int firstRow) const
    {
        for (int row = firstRow; row < m_records.size(); ++row) {
            if (m_records[row].key == key) {
                return row;
            }
        }
        return -1;
    }

    void replaceRow(int row, const Record& record)
    {
        if (!(m_records[row] == record)) {
            m_records[row] = record;
            emit dataChanged(index(row), index(row));
        }
    }

    QList<Record> m_records;
};

// 侧栏文件夹树的一行，也用于当前位置的子文件夹
struct FolderRow {
    enum Role { FolderIdRole = Qt::UserRole + 1, NameRole, DepthRole, HasChildrenRole, ExpandedRole, FileCountRole };

    qint64 key = 0; // 文件夹 id
    QString name;
    int depth = 0; // 顶层是 0
    bool hasChildren = false;
    bool expanded = false;
    int fileCount = 0;

    bool operator==(const FolderRow& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

struct FileRow {
    enum Role {
        FileIdRole = Qt::UserRole + 1,
        NameRole,
        BaseNameRole,
        ExtensionRole,
        SizeRole,
        SizeTextRole,
        ImportedAtRole,
        DateTextRole,
        DateTimeTextRole,
        ThumbnailUrlRole,
        StateRole,
        ProgressRole,
        FolderPathRole,
    };

    qint64 key = 0; // 文件 id；还没有登记入库的是负数，各不相同
    QString name;
    qint64 size = 0;
    QDateTime importedAt; // 没有登记入库的无效
    QUrl thumbnailUrl;
    QString state;
    double progress = 0.0;
    QString folderPath;

    bool operator==(const FileRow& other) const;
    QVariant value(int role) const;
    static QHash<int, QByteArray> roleNames();
};

QString FormatSize(qint64 bytes);
// 扩展名（带点）在文件名里开始的位置，没有扩展名时是末尾
qsizetype ExtensionStart(const QString& fileName);
