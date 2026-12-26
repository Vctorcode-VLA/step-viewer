// 应用设置，保存在 settings.ini 里，改动立即写入。由 main.cpp 创建唯一的实例，QML 里是单例 AppSettings。
#pragma once

#include <QColor>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

class AppSettings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // 不在列出的取值之内的赋值会被忽略
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged) // system、light、dark
    // blue、teal、amber、violet、rose、graphite
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY accentChanged)
    Q_PROPERTY(QString viewMode READ viewMode WRITE setViewMode NOTIFY viewModeChanged) // grid、list
    Q_PROPERTY(QString sortKey READ sortKey WRITE setSortKey NOTIFY sortChanged) // name、time、size
    Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending NOTIFY sortChanged)
    Q_PROPERTY(bool assemblyPanelVisible READ assemblyPanelVisible WRITE setAssemblyPanelVisible NOTIFY
                   assemblyPanelVisibleChanged)
    Q_PROPERTY(bool machiningPanelVisible READ machiningPanelVisible WRITE setMachiningPanelVisible NOTIFY
                   machiningPanelVisibleChanged)
    // 上次导出到的文件夹，空字符串表示还没有导出过。可以赋路径或 file: 地址
    Q_PROPERTY(QString exportDirectory READ exportDirectory WRITE setExportDirectory NOTIFY exportDirectoryChanged)
    // 按文件里的颜色显示；为 false 时按零件区分
    Q_PROPERTY(bool fileColorsShown READ fileColorsShown WRITE setFileColorsShown NOTIFY fileColorsShownChanged)
    // 本次运行实际使用的数据目录
    Q_PROPERTY(QString dataDirectory READ dataDirectory CONSTANT)
    // 重启后使用的数据目录。可以赋路径或 file: 地址；空字符串表示默认位置，重启时再确定
    Q_PROPERTY(QString nextDataDirectory READ nextDataDirectory WRITE setNextDataDirectory NOTIFY
                   nextDataDirectoryChanged)
    // 用手机布局。安卓上恒为 true，电脑上只有自检选项 --phone-layout 会打开
    Q_PROPERTY(bool phoneLayout READ phoneLayout CONSTANT)

public:
    // dataDirOption 是命令行 --data-dir 的值：非空时数据和设置都放在那里，忽略设置里保存的数据目录。
    // 参数不能都有默认值：类可以默认构造时，QML 会自己建一个实例，不调用 create()。
    explicit AppSettings(const QString& dataDirOption, bool usePhoneLayout, QObject* parent = nullptr);
    ~AppSettings() override;

    static AppSettings* create(QQmlEngine* engine, QJSEngine* scriptEngine);

    QString theme() const { return m_theme; }
    void setTheme(const QString& theme);
    QString accent() const { return m_accent; }
    void setAccent(const QString& accent);
    QString viewMode() const { return m_viewMode; }
    void setViewMode(const QString& viewMode);
    QString sortKey() const { return m_sortKey; }
    void setSortKey(const QString& sortKey);
    bool sortDescending() const { return m_sortDescending; }
    void setSortDescending(bool descending);
    bool assemblyPanelVisible() const { return m_assemblyPanelVisible; }
    void setAssemblyPanelVisible(bool visible);
    bool machiningPanelVisible() const { return m_machiningPanelVisible; }
    void setMachiningPanelVisible(bool visible);
    QString exportDirectory() const { return m_exportDirectory; }
    void setExportDirectory(const QString& directory);
    bool fileColorsShown() const { return m_fileColorsShown; }
    void setFileColorsShown(bool shown);
    QString dataDirectory() const { return m_dataDirectory; }
    QString nextDataDirectory() const { return m_nextDataDirectory; }
    void setNextDataDirectory(const QString& directory);
    bool phoneLayout() const { return m_phoneLayout; }

    Q_INVOKABLE void setWindowCaptionColor(QWindow* window, const QColor& color);

signals:
    void themeChanged();
    void accentChanged();
    void viewModeChanged();
    void sortChanged();
    void assemblyPanelVisibleChanged();
    void machiningPanelVisibleChanged();
    void exportDirectoryChanged();
    void fileColorsShownChanged();
    void nextDataDirectoryChanged();

private:
    void applyTheme() const;
    void save(const QString& key, const QVariant& value);

    QSettings m_settings;
    QString m_theme;
    QString m_accent;
    QString m_viewMode;
    QString m_sortKey;
    bool m_sortDescending = false;
    bool m_assemblyPanelVisible = true;
    bool m_machiningPanelVisible = true;
    QString m_exportDirectory;
    bool m_fileColorsShown = true;
    QString m_dataDirectory;
    QString m_nextDataDirectory;
    const bool m_phoneLayout;
};
