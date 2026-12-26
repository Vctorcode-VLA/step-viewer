#include "library/export_names.h"

namespace {

// 名称太长时路径容易超出 Windows 的限制
constexpr qsizetype kMaxNameLength = 120;

void ChopTrailingSpacesAndDots(QString& name)
{
    while (name.endsWith(QLatin1Char(' ')) || name.endsWith(QLatin1Char('.'))) {
        name.chop(1);
    }
}

void LimitLength(QString& name)
{
    if (name.size() <= kMaxNameLength) {
        return;
    }
    name.truncate(kMaxNameLength);
    // 不把一个代理对从中间切开
    if (name.back().isHighSurrogate()) {
        name.chop(1);
    }
    ChopTrailingSpacesAndDots(name);
}

// Windows 的设备名，带扩展名也不能用
bool IsReservedName(const QString& name)
{
    const QString stem = name.section(QLatin1Char('.'), 0, 0).toUpper();
    if (stem == QLatin1String("CON") || stem == QLatin1String("PRN") || stem == QLatin1String("AUX")
        || stem == QLatin1String("NUL")) {
        return true;
    }
    return stem.size() == 4 && (stem.startsWith(QLatin1String("COM")) || stem.startsWith(QLatin1String("LPT")))
        && stem.at(3) >= QLatin1Char('1') && stem.at(3) <= QLatin1Char('9');
}

} // namespace

QString SafeFileName(const QString& name)
{
    const QString forbidden = QStringLiteral("<>:\"/\\|?*");
    QString result = name;
    for (QChar& character : result) {
        if (character.unicode() < 0x20 || forbidden.contains(character)) {
            character = QLatin1Char('_');
        }
    }
    while (result.startsWith(QLatin1Char(' '))) {
        result.remove(0, 1);
    }
    ChopTrailingSpacesAndDots(result);
    LimitLength(result);
    if (result.isEmpty()) {
        return QStringLiteral("未命名");
    }
    if (IsReservedName(result)) {
        result.prepend(QLatin1Char('_'));
        LimitLength(result);
    }
    return result;
}

void UniqueNames::reserve(const QString& fileName)
{
    m_used.insert(fileName.toLower());
}

QString UniqueNames::take(const QString& base, const QString& extension)
{
    QString candidate = base + extension;
    for (int number = 2; m_used.contains(candidate.toLower()); ++number) {
        candidate = base + QStringLiteral(" (%1)").arg(number) + extension;
    }
    m_used.insert(candidate.toLower());
    return candidate;
}
