#include "app/step_document.h"

#include <exception>
#include <filesystem>
#include <new>
#include <stdexcept>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QThread>

namespace {

// OpenCASCADE 处理嵌套很深的形状时递归较深，安卓的默认线程栈只有 1 MB
constexpr uint kLoaderStackBytes = 64 * 1024 * 1024;

// 放在缓存目录：系统备份和换机迁移都不包含它
QString ImportCopyPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/import.step");
}

// content:// 地址只能经系统接口读取，OpenCASCADE 需要真实路径，所以先复制到应用私有的缓存目录
void CopyToPrivateFile(const QString& contentUrl, const QString& target)
{
    QFile source(contentUrl);
    if (!source.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("无法读取这个文件：" + source.errorString().toStdString());
    }
    QDir().mkpath(QFileInfo(target).path());
    QFile copy(target);
    if (!copy.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        throw std::runtime_error("无法写入应用目录：" + copy.errorString().toStdString());
    }
    QByteArray block(1024 * 1024, Qt::Uninitialized);
    for (;;) {
        const qint64 count = source.read(block.data(), block.size());
        if (count < 0) {
            throw std::runtime_error("读取时出错：" + source.errorString().toStdString());
        }
        if (count == 0) {
            break;
        }
        if (copy.write(block.constData(), count) != count) {
            throw std::runtime_error("复制文件时出错，可能是存储空间不足：" + copy.errorString().toStdString());
        }
    }
    if (!copy.flush()) {
        throw std::runtime_error("复制文件时出错，可能是存储空间不足：" + copy.errorString().toStdString());
    }
}

std::shared_ptr<const LoadedModel> LoadFile(const QString& file)
{
    auto model = std::make_shared<const LoadedModel>(
        LoadStepModel(std::filesystem::path(file.toStdU16String())));
    if (model->parts.empty()) {
        throw std::runtime_error("文件中没有可以显示的零件");
    }
    return model;
}

std::shared_ptr<const LoadedModel> LoadContentUrl(const QString& contentUrl)
{
    const QString copy = ImportCopyPath();
    const auto removeCopy = qScopeGuard([&copy] { QFile::remove(copy); });
    CopyToPrivateFile(contentUrl, copy);
    return LoadFile(copy);
}

} // namespace

StepDocument::StepDocument(QObject* parent) : QObject(parent)
{
    // 上次在读入过程中被系统结束时会留下副本
    QFile::remove(ImportCopyPath());
}

void StepDocument::open(const QUrl& url)
{
    if (m_state == Loading) {
        return;
    }
    const bool isContentUrl = url.scheme() == QLatin1String("content");
    if (!isContentUrl && !url.isLocalFile()) {
        rejectFile(QStringLiteral("只能打开本机上的文件"));
        return;
    }
    // 系统按地址的原文核对读取授权，content 地址里的编码字符不能解码
    const QString source = isContentUrl ? url.toString(QUrl::FullyEncoded) : url.toLocalFile();
    const QFileInfo info(source);
    const QString name = info.fileName(); // content 地址由 Qt 查询显示名
    // 取不到显示名时无从判断类型，直接尝试读取
    if (!name.isEmpty()) {
        const QString suffix = QFileInfo(name).suffix().toLower();
        if (suffix != QLatin1String("step") && suffix != QLatin1String("stp")) {
            rejectFile(QStringLiteral("“%1”不是 STEP 文件（.step 或 .stp）").arg(name));
            return;
        }
    }

    // 先放掉旧模型，读新文件时不同时占两份内存
    m_model.reset();
    m_instanceCount = 0;
    m_triangleCount = 0;
    m_errorText.clear();
    m_fileName = name.isEmpty() ? QStringLiteral("已导入文件") : name;
    m_state = Loading;
    emit modelChanged();
    emit changed();

    QThread* worker = QThread::create([this, source, isContentUrl] {
        std::shared_ptr<const LoadedModel> model;
        QString errorText;
        try {
            model = isContentUrl ? LoadContentUrl(source) : LoadFile(source);
        } catch (const std::bad_alloc&) {
            errorText = QStringLiteral("内存不足");
        } catch (const std::exception& error) {
            errorText = QString::fromUtf8(error.what());
        } catch (...) {
            errorText = QStringLiteral("发生未知错误");
        }
        QMetaObject::invokeMethod(
            this,
            [this, model = std::move(model), errorText] { finishLoading(model, errorText); },
            Qt::QueuedConnection);
    });
    worker->setStackSize(kLoaderStackBytes);
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void StepDocument::clearError()
{
    m_errorText.clear();
    if (m_state == Error) {
        m_state = Idle;
        m_fileName.clear();
    }
    emit changed();
}

void StepDocument::rejectFile(const QString& reason)
{
    m_errorText = reason;
    if (!m_model) {
        m_state = Error;
        m_fileName.clear();
    }
    emit changed();
}

void StepDocument::finishLoading(std::shared_ptr<const LoadedModel> model, const QString& errorText)
{
    m_model = std::move(model);
    m_errorText = errorText.isEmpty()
        ? QString()
        : QStringLiteral("无法打开“%1”：%2").arg(m_fileName, errorText);
    m_state = m_model ? Ready : Error;
    if (m_model) {
        for (const ModelPart& part : m_model->parts) {
            m_instanceCount += qint64(part.instances.size());
            m_triangleCount += qint64(part.mesh.indices.size() / 3 * part.instances.size());
        }
    }
    emit modelChanged();
    emit changed();
}
