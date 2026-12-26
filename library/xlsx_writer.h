// 写只有一张工作表的 xlsx

#pragma once

#include <QList>
#include <QString>

struct XlsxCell {
    QString text; // 文字单元格的内容
    bool isNumber = false;
    double number = 0; // isNumber 时写这个
    bool bold = false;
    static XlsxCell Text(const QString& text, bool bold = false);
    static XlsxCell Number(double value);
};

struct XlsxSheet {
    QString name;               // 工作表名
    QList<double> columnWidths; // 各列宽度（字符数），可以比列数少
    QList<QList<XlsxCell>> rows; // 空的一行就是空行
};

// 写一个只有一张工作表的 xlsx。出错时抛 std::runtime_error，what() 是可以直接显示的中文原因
void WriteXlsx(const QString& path, const XlsxSheet& sheet);
