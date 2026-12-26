// 加工区的存储：加工区、区里登记的文件和零件、工艺和材料的候选清单。
// 与 LibraryStore 共用一个数据库连接，由它持有；只在界面线程里使用。
// 出错时抛 std::runtime_error，what() 是可以直接显示的中文原因。
#pragma once

#include <array>

#include <QList>
#include <QString>

class LibraryDatabase;

constexpr int kMaxMachiningQuantity = 9999;

struct MachiningZoneRecord {
    qint64 id = 0;
    QString name;
    QString process;  // 选定时的文字，之后改候选清单不影响它
    QString material; // 同上
};

struct MachiningItemRecord {
    qint64 id = 0;
    qint64 zoneId = 0;
    qint64 fileId = 0;
    int partIndex = -1;             // -1 = 整个文件；否则是打开这个文件时 LoadedModel::parts 里的序号
    QString partName;               // 以下三项是装配体零件登记时的样子，导出时用来核对；整个文件时为空和 0
    std::array<double, 3> size{};   // 零件自身坐标系包围盒的三个边长，毫米
    int faceCount = 0;
    int quantity = 1;
    QString note;
};

enum class MachiningOptionKind { Process = 0, Material = 1 };

struct MachiningOptionRecord {
    qint64 id = 0;
    MachiningOptionKind kind = MachiningOptionKind::Process;
    QString name;
};

// 要登记的一种装配体零件
struct MachiningPart {
    int partIndex = 0;
    QString name;
    std::array<double, 3> size{};
    int faceCount = 0;
};

class MachiningStore {
public:
    // 表不存在时补上（数据库版本号不变）；候选清单的表是这次新建的，就放进自带的工艺和材料
    explicit MachiningStore(LibraryDatabase& database);

    // 以下三个都按 id 从小到大，也就是建立的先后
    QList<MachiningZoneRecord> zones() const;
    QList<MachiningItemRecord> items() const; // 全部加工区的
    QList<MachiningOptionRecord> options() const;

    // 名称去掉首尾空格后不能为空、不超过 60 个字符，不能与别的加工区重名（不分大小写）。
    // 工艺和材料可以为空
    qint64 createZone(const QString& name, const QString& process, const QString& material);
    void updateZone(qint64 id, const QString& name, const QString& process, const QString& material);
    void deleteZone(qint64 id); // 区里的登记一并删除

    // 已经在这个加工区里的不重复登记，原来的数量和备注不变。返回新登记的条数
    int addFiles(qint64 zoneId, const QList<qint64>& fileIds);
    // 零件已经在里面时，把名称、尺寸和面数更新成这次的：导出时与登记对不上的零件，重新放入一次就能对上
    int addParts(qint64 zoneId, qint64 fileId, const QList<MachiningPart>& parts);
    void setQuantity(qint64 itemId, int quantity); // 1 到 kMaxMachiningQuantity
    void setNote(qint64 itemId, const QString& note); // 去掉首尾空格，换行换成空格，不超过 200 个字符
    void removeItem(qint64 itemId);

    // 候选清单：同一类里不能重名（不分大小写），名称不能为空、不超过 40 个字符
    qint64 addOption(MachiningOptionKind kind, const QString& name);
    void renameOption(qint64 id, const QString& name);
    void deleteOption(qint64 id);

    // 这个文件（包括它里面的零件）在几个加工区里有登记。删除文件时登记由外键一并去掉
    int zoneCountOfFile(qint64 fileId) const;

private:
    LibraryDatabase& m_database;
};
