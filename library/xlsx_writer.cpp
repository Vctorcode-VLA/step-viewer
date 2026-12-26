#include "library/xlsx_writer.h"

#include <array>
#include <cstdint>
#include <stdexcept>

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>

namespace {

// 工作簿内容：先拼出各部件的 XML，再按“存储”方式打成 zip

const char* const kXmlDeclaration = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";

struct ZipPart {
    QByteArray name;
    QByteArray data;
};

// 去掉 XML 1.0 不允许的字符并转义
QString Escape(const QString& text)
{
    QString result;
    result.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar character = text.at(i);
        const ushort code = character.unicode();
        if (character.isHighSurrogate()) {
            if (i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
                result += character;
                result += text.at(++i);
            }
            continue;
        }
        if (character.isLowSurrogate() || code == 0xFFFE || code == 0xFFFF
            || (code < 0x20 && code != '\t' && code != '\n' && code != '\r')) {
            continue;
        }
        if (code == '&') {
            result += QLatin1String("&amp;");
        } else if (code == '<') {
            result += QLatin1String("&lt;");
        } else if (code == '>') {
            result += QLatin1String("&gt;");
        } else if (code == '"') {
            result += QLatin1String("&quot;");
        } else if (code == '\r') {
            // 原样写的回车会被 XML 解析器并成换行
            result += QLatin1String("&#13;");
        } else {
            result += character;
        }
    }
    return result;
}

QByteArray XmlPart(const QString& body)
{
    return QByteArray(kXmlDeclaration) + body.toUtf8();
}

QString SheetName(const QString& name)
{
    const QString forbidden = QStringLiteral("[]:*?/\\");
    QString result = name;
    for (QChar& character : result) {
        if (forbidden.contains(character)) {
            character = QLatin1Char('_');
        }
    }
    result.truncate(31);
    // 截断后末尾可能又露出单引号，所以放在截断之后去
    while (result.startsWith(QLatin1Char('\''))) {
        result.remove(0, 1);
    }
    while (result.endsWith(QLatin1Char('\''))) {
        result.chop(1);
    }
    return result.isEmpty() ? QStringLiteral("Sheet1") : result;
}

// 0 起的列号变成 A、B……Z、AA、AB……
QString ColumnName(qsizetype column)
{
    QString name;
    for (qsizetype rest = column + 1; rest > 0; rest = (rest - 1) / 26) {
        name.prepend(QChar(char16_t(u'A' + (rest - 1) % 26)));
    }
    return name;
}

QString SheetXml(const XlsxSheet& sheet)
{
    QString xml = QStringLiteral("<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">");
    if (!sheet.columnWidths.isEmpty()) {
        xml += QLatin1String("<cols>");
        for (qsizetype i = 0; i < sheet.columnWidths.size(); ++i) {
            xml += QStringLiteral("<col min=\"%1\" max=\"%1\" width=\"%2\" customWidth=\"1\"/>")
                       .arg(QString::number(i + 1), QString::number(sheet.columnWidths.at(i), 'g', 15));
        }
        xml += QLatin1String("</cols>");
    }
    xml += QLatin1String("<sheetData>");
    for (qsizetype row = 0; row < sheet.rows.size(); ++row) {
        xml += QStringLiteral("<row r=\"%1\">").arg(row + 1);
        const QList<XlsxCell>& cells = sheet.rows.at(row);
        for (qsizetype column = 0; column < cells.size(); ++column) {
            const XlsxCell& cell = cells.at(column);
            if (!cell.isNumber && cell.text.isEmpty()) {
                continue;
            }
            const QString reference = ColumnName(column) + QString::number(row + 1);
            const QString style = cell.bold ? QStringLiteral(" s=\"1\"") : QString();
            if (cell.isNumber) {
                xml += QStringLiteral("<c r=\"%1\"%2><v>%3</v></c>")
                           .arg(reference, style, QString::number(cell.number, 'g', 15));
            } else {
                // 文字里可能有“%1”之类，所以不用 arg 填进去
                xml += QStringLiteral("<c r=\"%1\" t=\"inlineStr\"%2><is><t xml:space=\"preserve\">")
                           .arg(reference, style);
                xml += Escape(cell.text);
                xml += QLatin1String("</t></is></c>");
            }
        }
        xml += QLatin1String("</row>");
    }
    xml += QLatin1String("</sheetData></worksheet>");
    return xml;
}

QList<ZipPart> WorkbookParts(const XlsxSheet& sheet)
{
    const QString contentTypes = QStringLiteral(
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "</Types>");
    const QString rootRelations = QStringLiteral(
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
        "Target=\"xl/workbook.xml\"/>"
        "</Relationships>");
    QString workbook = QStringLiteral(
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"");
    workbook += Escape(SheetName(sheet.name));
    workbook += QLatin1String("\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>");
    const QString workbookRelations = QStringLiteral(
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" "
        "Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" "
        "Target=\"styles.xml\"/>"
        "</Relationships>");
    // 样式 0 是普通，1 是加粗；Excel 要求前两个填充是 none 和 gray125
    const QString styles = QStringLiteral(
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"2\">"
        "<font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
        "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font>"
        "</fonts>"
        "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"2\">"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/>"
        "</cellXfs>"
        "</styleSheet>");

    return {{"[Content_Types].xml", XmlPart(contentTypes)},
            {"_rels/.rels", XmlPart(rootRelations)},
            {"xl/workbook.xml", XmlPart(workbook)},
            {"xl/_rels/workbook.xml.rels", XmlPart(workbookRelations)},
            {"xl/styles.xml", XmlPart(styles)},
            {"xl/worksheets/sheet1.xml", XmlPart(SheetXml(sheet))}};
}

std::uint32_t Crc32(const QByteArray& data)
{
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> entries{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t value = i;
            for (int bit = 0; bit < 8; ++bit) {
                value = (value & 1) ? (value >> 1) ^ 0xEDB88320u : value >> 1;
            }
            entries[i] = value;
        }
        return entries;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const char byte : data) {
        crc = table[(crc ^ static_cast<unsigned char>(byte)) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

// zip 里的整数都是小端
void Put16(QByteArray& out, std::uint32_t value)
{
    out.append(static_cast<char>(value & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
}

void Put32(QByteArray& out, std::uint32_t value)
{
    Put16(out, value & 0xFFFF);
    Put16(out, value >> 16);
}

// 只用“存储”方式，不压缩，不用 zip64
QByteArray Zip(const QList<ZipPart>& parts)
{
    const QDateTime now = QDateTime::currentDateTime();
    const std::uint32_t dosTime =
        (now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2);
    const std::uint32_t dosDate =
        ((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day();

    QByteArray entries;
    QByteArray directory;
    for (const ZipPart& part : parts) {
        const std::uint32_t offset = static_cast<std::uint32_t>(entries.size());
        // 本地文件头和中央目录共有的一段：version needed 到扩展区长度
        QByteArray common;
        Put16(common, 20);
        Put16(common, 0x0800); // 文件名是 UTF-8
        Put16(common, 0);      // 存储
        Put16(common, dosTime);
        Put16(common, dosDate);
        Put32(common, Crc32(part.data));
        Put32(common, static_cast<std::uint32_t>(part.data.size()));
        Put32(common, static_cast<std::uint32_t>(part.data.size()));
        Put16(common, static_cast<std::uint32_t>(part.name.size()));
        Put16(common, 0);

        Put32(entries, 0x04034b50);
        entries += common;
        entries += part.name;
        entries += part.data;

        Put32(directory, 0x02014b50);
        Put16(directory, 20); // version made by
        directory += common;
        Put16(directory, 0); // 注释长度
        Put16(directory, 0); // 起始磁盘号
        Put16(directory, 0); // 内部属性
        Put32(directory, 0); // 外部属性
        Put32(directory, offset);
        directory += part.name;
    }

    QByteArray zip = entries + directory;
    Put32(zip, 0x06054b50);
    Put16(zip, 0); // 本磁盘号
    Put16(zip, 0); // 中央目录所在磁盘
    Put16(zip, static_cast<std::uint32_t>(parts.size()));
    Put16(zip, static_cast<std::uint32_t>(parts.size()));
    Put32(zip, static_cast<std::uint32_t>(directory.size()));
    Put32(zip, static_cast<std::uint32_t>(entries.size()));
    Put16(zip, 0); // 注释长度
    return zip;
}

[[noreturn]] void Fail(const QString& reason)
{
    throw std::runtime_error(reason.toStdString());
}

} // namespace

XlsxCell XlsxCell::Text(const QString& text, bool bold)
{
    XlsxCell cell;
    cell.text = text;
    cell.bold = bold;
    return cell;
}

XlsxCell XlsxCell::Number(double value)
{
    XlsxCell cell;
    cell.isNumber = true;
    cell.number = value;
    return cell;
}

void WriteXlsx(const QString& path, const XlsxSheet& sheet)
{
    const QByteArray content = Zip(WorkbookParts(sheet));
    const QString shownPath = QDir::toNativeSeparators(path);

    // 直接写到目标上。先写临时文件再改名的话，杀毒或索引软件短暂打开刚写完的文件时改名会失败
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        Fail(QStringLiteral("无法写入 %1：%2").arg(shownPath, file.errorString()));
    }
    const bool written = file.write(content) == content.size() && file.flush();
    const QString writeError = file.errorString();
    file.close();
    if (!written || file.error() != QFileDevice::NoError) {
        file.remove();
        Fail(QStringLiteral("无法写入 %1：%2").arg(shownPath, writeError));
    }
}
