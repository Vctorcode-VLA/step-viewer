#include "app/app_settings.h"

#include <QDir>
#include <QGuiApplication>
#include <QJSEngine>
#include <QStandardPaths>
#include <QStringList>
#include <QStyleHints>
#include <QUrl>

#include "app/window_caption.h"

namespace {

AppSettings* g_instance = nullptr;

// 各项的第一个是默认值
const QStringList kThemes = {QStringLiteral("system"), QStringLiteral("light"), QStringLiteral("dark")};
const QStringList kAccents = {QStringLiteral("blue"),   QStringLiteral("teal"), QStringLiteral("amber"),
                              QStringLiteral("violet"), QStringLiteral("rose"), QStringLiteral("graphite")};
const QStringList kViewModes = {QStringLiteral("grid"), QStringLiteral("list")};
const QStringList kSortKeys = {QStringLiteral("name"), QStringLiteral("time"), QStringLiteral("size")};

QString DataDirectoryKey()
{
    return QStringLiteral("dataDirectory");
}

QString SettingsFile(const QString& dataDirOption)
{
    const QString directory = dataDirOption.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        : dataDirOption;
    return QDir(directory).absoluteFilePath(QStringLiteral("settings.ini"));
}

QString CleanAbsolutePath(const QString& path)
{
    return QDir::cleanPath(QDir(path).absolutePath());
}

// 文件夹对话框给出的是 file: 地址，也接受普通路径；空字符串保持为空
QString DirectoryPath(const QString& directory)
{
    const QUrl url(directory);
    const QString path = url.isLocalFile() ? url.toLocalFile() : directory;
    return path.isEmpty() ? path : CleanAbsolutePath(path);
}

// 会建立目录，以此判断那个位置能不能用
QString DefaultDataDirectory()
{
#ifdef Q_OS_WIN
    const QString preferred = QStringLiteral("D:/StepViewerData");
    if (QDir().mkpath(preferred)) {
        return preferred;
    }
#endif
    // 用子目录，不与以前放在这一层的模型缓存混在一起
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/data");
}

// settings.ini 可能被手工改过
QString StoredChoice(const QSettings& settings, const QString& key, const QStringList& choices)
{
    const QString value = settings.value(key).toString();
    return choices.contains(value) ? value : choices.first();
}

} // namespace

AppSettings::AppSettings(const QString& dataDirOption, bool usePhoneLayout, QObject* parent)
    : QObject(parent), m_settings(SettingsFile(dataDirOption), QSettings::IniFormat), m_phoneLayout(usePhoneLayout)
{
    Q_ASSERT(!g_instance);
    g_instance = this;

    m_theme = StoredChoice(m_settings, QStringLiteral("theme"), kThemes);
    m_accent = StoredChoice(m_settings, QStringLiteral("accent"), kAccents);
    m_viewMode = StoredChoice(m_settings, QStringLiteral("viewMode"), kViewModes);
    m_sortKey = StoredChoice(m_settings, QStringLiteral("sortKey"), kSortKeys);
    m_sortDescending = m_settings.value(QStringLiteral("sortDescending"), false).toBool();
    m_assemblyPanelVisible = m_settings.value(QStringLiteral("assemblyPanelVisible"), true).toBool();
    m_machiningPanelVisible = m_settings.value(QStringLiteral("machiningPanelVisible"), true).toBool();
    m_exportDirectory = m_settings.value(QStringLiteral("exportDirectory")).toString();
    m_fileColorsShown = m_settings.value(QStringLiteral("fileColorsShown"), true).toBool();

    const QString storedDirectory = m_settings.value(DataDirectoryKey()).toString();
    m_dataDirectory = !dataDirOption.isEmpty() ? CleanAbsolutePath(dataDirOption)
        : !storedDirectory.isEmpty()           ? storedDirectory
                                               : DefaultDataDirectory();
    // 立即记下来，以后不再重新选择位置，免得文件库“换了地方”
    if (m_dataDirectory != storedDirectory) {
        save(DataDirectoryKey(), m_dataDirectory);
    }
    m_nextDataDirectory = m_dataDirectory;

    applyTheme();
}

AppSettings::~AppSettings()
{
    g_instance = nullptr;
}

AppSettings* AppSettings::create(QQmlEngine*, QJSEngine*)
{
    // 实例归 main.cpp 所有，否则引擎析构时会删掉它
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

void AppSettings::setTheme(const QString& theme)
{
    if (m_theme == theme || !kThemes.contains(theme)) {
        return;
    }
    m_theme = theme;
    save(QStringLiteral("theme"), theme);
    applyTheme();
    emit themeChanged();
}

void AppSettings::setAccent(const QString& accent)
{
    if (m_accent == accent || !kAccents.contains(accent)) {
        return;
    }
    m_accent = accent;
    save(QStringLiteral("accent"), accent);
    emit accentChanged();
}

void AppSettings::setViewMode(const QString& viewMode)
{
    if (m_viewMode == viewMode || !kViewModes.contains(viewMode)) {
        return;
    }
    m_viewMode = viewMode;
    save(QStringLiteral("viewMode"), viewMode);
    emit viewModeChanged();
}

void AppSettings::setSortKey(const QString& sortKey)
{
    if (m_sortKey == sortKey || !kSortKeys.contains(sortKey)) {
        return;
    }
    m_sortKey = sortKey;
    save(QStringLiteral("sortKey"), sortKey);
    emit sortChanged();
}

void AppSettings::setSortDescending(bool descending)
{
    if (m_sortDescending == descending) {
        return;
    }
    m_sortDescending = descending;
    save(QStringLiteral("sortDescending"), descending);
    emit sortChanged();
}

void AppSettings::setAssemblyPanelVisible(bool visible)
{
    if (m_assemblyPanelVisible == visible) {
        return;
    }
    m_assemblyPanelVisible = visible;
    save(QStringLiteral("assemblyPanelVisible"), visible);
    emit assemblyPanelVisibleChanged();
}

void AppSettings::setMachiningPanelVisible(bool visible)
{
    if (m_machiningPanelVisible == visible) {
        return;
    }
    m_machiningPanelVisible = visible;
    save(QStringLiteral("machiningPanelVisible"), visible);
    emit machiningPanelVisibleChanged();
}

void AppSettings::setExportDirectory(const QString& directory)
{
    const QString path = DirectoryPath(directory);
    if (m_exportDirectory == path) {
        return;
    }
    m_exportDirectory = path;
    save(QStringLiteral("exportDirectory"), path);
    emit exportDirectoryChanged();
}

void AppSettings::setFileColorsShown(bool shown)
{
    if (m_fileColorsShown == shown) {
        return;
    }
    m_fileColorsShown = shown;
    save(QStringLiteral("fileColorsShown"), shown);
    emit fileColorsShownChanged();
}

void AppSettings::setNextDataDirectory(const QString& directory)
{
    const QString path = DirectoryPath(directory);
    if (m_nextDataDirectory == path) {
        return;
    }
    m_nextDataDirectory = path;
    save(DataDirectoryKey(), path);
    emit nextDataDirectoryChanged();
}

void AppSettings::setWindowCaptionColor(QWindow* window, const QColor& color)
{
    if (window) {
        SetWindowCaptionColor(window->winId(), color);
    }
}

void AppSettings::applyTheme() const
{
    // Unknown 表示跟随系统
    QGuiApplication::styleHints()->setColorScheme(m_theme == QLatin1String("light") ? Qt::ColorScheme::Light
                                                  : m_theme == QLatin1String("dark") ? Qt::ColorScheme::Dark
                                                                                     : Qt::ColorScheme::Unknown);
}

void AppSettings::save(const QString& key, const QVariant& value)
{
    m_settings.setValue(key, value);
    m_settings.sync(); // 读入中退出时直接结束进程，不能等析构时再写
}
