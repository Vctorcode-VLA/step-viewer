// 导出用的文件名处理

#pragma once

#include <QSet>
#include <QString>

// 把名称变成 Windows 上能用的文件名或文件夹名
QString SafeFileName(const QString& name);

// 同一个文件夹里取不重复的名字，不分大小写。第二个起在扩展名前加“ (2)”“ (3)”……
class UniqueNames {
public:
    // base 不含扩展名；extension 含开头的点（如“.step”），文件夹传空串。返回最终的完整名字
    QString take(const QString& base, const QString& extension);
    // 把一个已经有人用的完整名字占掉
    void reserve(const QString& fileName);

private:
    QSet<QString> m_used; // 小写的完整名字
};
