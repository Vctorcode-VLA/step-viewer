#include "app/external_file_opener.h"

#include <QDesktopServices>

#include "app/file_library.h"

namespace {

QString ContentScheme()
{
    return QStringLiteral("content");
}

QString FileScheme()
{
    return QStringLiteral("file");
}

} // namespace

ExternalFileOpener::ExternalFileOpener(FileLibrary& library) : m_library(library) {}

ExternalFileOpener::~ExternalFileOpener()
{
    if (m_isHandlingSystemUrls) {
        QDesktopServices::unsetUrlHandler(ContentScheme());
        QDesktopServices::unsetUrlHandler(FileScheme());
    }
}

void ExternalFileOpener::handleSystemUrls()
{
    QDesktopServices::setUrlHandler(ContentScheme(), this, "open");
    QDesktopServices::setUrlHandler(FileScheme(), this, "open");
    m_isHandlingSystemUrls = true;
}

void ExternalFileOpener::open(const QUrl& url)
{
    // QDesktopServices 在调用 openUrl 的线程里直接调用处理者，不一定是界面线程
    QMetaObject::invokeMethod(this, [this, url] { m_library.importAndOpen(url); });
}
