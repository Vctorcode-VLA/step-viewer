// 别的应用交来的文件（安卓的“用其他应用打开”）：导入文件库并要求显示。只在界面线程里创建和销毁
#pragma once

#include <QObject>
#include <QUrl>

class FileLibrary;

class ExternalFileOpener : public QObject {
    Q_OBJECT

public:
    // library 要比本对象存在得久
    explicit ExternalFileOpener(FileLibrary& library);
    ~ExternalFileOpener() override;

    // 让 QDesktopServices 把 content 和 file 地址交给本对象，销毁时注销。
    // 安卓上 Qt 用 openUrl 转交系统发来的“打开”请求；两种地址都要接，否则它会让系统再去打开一次
    void handleSystemUrls();

public slots:
    void open(const QUrl& url);

private:
    FileLibrary& m_library;
    bool m_isHandlingSystemUrls = false;
};
