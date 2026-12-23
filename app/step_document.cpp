#include "app/step_document.h"

#include <atomic>
#include <exception>
#include <filesystem>
#include <functional>
#include <new>
#include <optional>
#include <stdexcept>
#include <utility>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QThread>

#include "app/power_throttling.h"
#include "core/model_cache.h"

namespace {

// OpenCASCADE 处理嵌套很深的形状时递归较深，安卓的默认线程栈只有 1 MB
constexpr uint kLoaderStackBytes = 64 * 1024 * 1024;
constexpr qint64 kFileBlockBytes = 1024 * 1024;
constexpr qint64 kProgressIntervalMs = 80;
constexpr double kUnknownProgress = -1.0;

// 放在缓存目录：系统备份和换机迁移都不包含它
QString ImportCopyPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/import.step");
}

QString ModelCacheDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/models");
}

std::filesystem::path ToPath(const QString& file)
{
    return std::filesystem::path(file.toStdU16String());
}

QString CheckingStep()
{
    return QStringLiteral("正在核对文件");
}

QString StepText(LoadStage stage)
{
    switch (stage) {
    case LoadStage::ReadFile:
        return QStringLiteral("正在读取文件");
    case LoadStage::Transfer:
        return QStringLiteral("正在转换几何");
    case LoadStage::ProcessParts:
        return QStringLiteral("正在生成网格");
    }
    return {};
}

void ThrowIfCancelled(const std::atomic<bool>& cancelRequested)
{
    if (cancelRequested) {
        throw LoadCancelled();
    }
}

// 内核每处理一个面就可能报一次进度，在后台线程里先限频，再送到界面线程。
// 换步骤、在有进度和不确定之间切换时总是送出，否则界面会停在上一步。
class ProgressReporter {
public:
    using Send = std::function<void(const QString& step, double progress)>;

    explicit ProgressReporter(Send send) : m_send(std::move(send)) {}

    void report(const QString& step, double progress)
    {
        const bool isSameKind = step == m_step && (progress < 0.0) == (m_progress < 0.0);
        if (isSameKind && m_sinceSent.isValid() && m_sinceSent.elapsed() < kProgressIntervalMs) {
            return;
        }
        m_step = step;
        m_progress = progress;
        m_sinceSent.start();
        m_send(step, progress);
    }

private:
    Send m_send;
    QString m_step;
    double m_progress = kUnknownProgress;
    QElapsedTimer m_sinceSent;
};

// content:// 地址只能经系统接口读取，OpenCASCADE 需要真实路径，所以先复制到应用私有的缓存目录
void CopyToPrivateFile(const QString& contentUrl, const QString& target,
                       const std::atomic<bool>& cancelRequested)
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
    QByteArray block(kFileBlockBytes, Qt::Uninitialized);
    for (;;) {
        ThrowIfCancelled(cancelRequested);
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

QByteArray HashFileContents(const QString& path, ProgressReporter& progress,
                            const std::atomic<bool>& cancelRequested)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("无法读取这个文件：" + file.errorString().toStdString());
    }
    const qint64 size = file.size();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray block(kFileBlockBytes, Qt::Uninitialized);
    qint64 done = 0;
    for (;;) {
        ThrowIfCancelled(cancelRequested);
        const qint64 count = file.read(block.data(), block.size());
        if (count < 0) {
            throw std::runtime_error("读取时出错：" + file.errorString().toStdString());
        }
        if (count == 0) {
            break;
        }
        hash.addData(QByteArrayView(block.constData(), count));
        done += count;
        progress.report(CheckingStep(), size > 0 ? qMin(double(done) / double(size), 1.0) : 1.0);
    }
    return hash.result();
}

// 文件的大小和修改时间，用来发现读入期间文件被改写
std::pair<qint64, QDateTime> FileStamp(const QString& path)
{
    const QFileInfo info(path);
    return {info.size(), info.lastModified()};
}

std::shared_ptr<const LoadedModel> CheckedModel(LoadedModel&& model)
{
    if (model.parts.empty()) {
        throw std::runtime_error("文件中没有可以显示的零件");
    }
    return std::make_shared<const LoadedModel>(std::move(model));
}

std::shared_ptr<const LoadedModel> LoadFile(const QString& file, bool useCache,
                                            ProgressReporter& progress,
                                            const std::atomic<bool>& cancelRequested)
{
    const auto stamp = FileStamp(file);
    std::filesystem::path cacheFile;
    if (useCache) {
        const QByteArray hash = HashFileContents(file, progress, cancelRequested);
        progress.report(CheckingStep(), kUnknownProgress); // 读缓存没有细分进度
        cacheFile = ToPath(ModelCacheDirectory() + QLatin1Char('/') + QString::fromLatin1(hash.toHex())
                           + QStringLiteral(".stepcache"));
        if (std::optional<LoadedModel> cached = ReadModelCache(cacheFile)) {
            return CheckedModel(std::move(*cached));
        }
    }

    LoadOptions options;
    options.cancelRequested = &cancelRequested;
    options.onProgress = [&progress](LoadStage stage, double fraction) {
        // 字节读完后还要建立实体，大文件要几秒，这一段没有进度
        const bool isBuildingEntities = stage == LoadStage::ReadFile && fraction >= 1.0;
        progress.report(StepText(stage), isBuildingEntities ? kUnknownProgress : fraction);
    };
    const std::shared_ptr<const LoadedModel> model = CheckedModel(LoadStepModel(ToPath(file), options));
    ThrowIfCancelled(cancelRequested);

    // 读入期间文件被改写时，结果与开始时算的哈希对不上，不能存
    if (useCache && FileStamp(file) == stamp) {
        progress.report(StepText(LoadStage::ProcessParts), kUnknownProgress);
        try {
            WriteModelCache(*model, cacheFile);
        } catch (...) {
            // 模型已经读好，存不下来（例如磁盘已满）只是下次还要重新解析
        }
    }
    return model;
}

std::shared_ptr<const LoadedModel> LoadContentUrl(const QString& contentUrl, bool useCache,
                                                  ProgressReporter& progress,
                                                  const std::atomic<bool>& cancelRequested)
{
    const QString copy = ImportCopyPath();
    const auto removeCopy = qScopeGuard([&copy] { QFile::remove(copy); });
    CopyToPrivateFile(contentUrl, copy, cancelRequested);
    return LoadFile(copy, useCache, progress, cancelRequested);
}

} // namespace

// 一次读入。由界面线程和后台线程共同持有，谁先结束都不会留下悬空指针。
struct StepDocument::LoadJob {
    std::atomic<bool> cancelRequested{false}; // 只由界面线程置位
    // 以下由后台线程写，线程结束后界面线程才读
    std::shared_ptr<const LoadedModel> model;
    QString errorText;
};

StepDocument::StepDocument(bool useCache, QObject* parent) : QObject(parent), m_useCache(useCache)
{
    // 上次在读入过程中退出或被系统结束时会留下副本和没有写完的缓存
    QFile::remove(ImportCopyPath());
    RemoveStaleCacheTempFiles(ToPath(ModelCacheDirectory()));
}

bool StepDocument::cancelling() const
{
    return m_job && m_job->cancelRequested;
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

    const auto job = std::make_shared<LoadJob>();
    m_job = job;
    m_errorText.clear();
    m_loadingFileName = name.isEmpty() ? QStringLiteral("已导入文件") : name;
    m_loadingStep = isContentUrl || m_useCache ? CheckingStep() : StepText(LoadStage::ReadFile);
    m_loadingProgress = kUnknownProgress;
    m_state = Loading;
    emit progressChanged();
    emit changed();

    // 投递给应用对象，在界面线程里才判断本对象是否还在：后台线程里判断后仍可能被销毁
    const ProgressReporter::Send sendProgress = [document = QPointer<StepDocument>(this)](
                                                    const QString& step, double progress) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [document, step, progress] {
                if (document) {
                    document->showProgress(step, progress);
                }
            },
            Qt::QueuedConnection);
    };
    QThread* worker = QThread::create([job, source, isContentUrl, useCache = m_useCache, sendProgress] {
        const PowerThrottlingDisabler fullSpeed;
        ProgressReporter progress(sendProgress);
        try {
            job->model = isContentUrl
                ? LoadContentUrl(source, useCache, progress, job->cancelRequested)
                : LoadFile(source, useCache, progress, job->cancelRequested);
        } catch (const LoadCancelled&) {
            // 由 finishLoading 按取消标志处理
        } catch (const std::bad_alloc&) {
            job->errorText = QStringLiteral("内存不足");
        } catch (const std::exception& error) {
            job->errorText = QString::fromUtf8(error.what());
        } catch (...) {
            job->errorText = QStringLiteral("发生未知错误");
        }
    });
    worker->setStackSize(kLoaderStackBytes);
    // 等线程结束才收尾，所以不会有两次读入同时进行。以 this 为接收者，本对象先销毁时连接自动断开；
    // 与进度排在同一个事件队列里，所以在最后一次进度之后处理
    connect(worker, &QThread::finished, this, [this, job] { finishLoading(*job); });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void StepDocument::cancel()
{
    if (m_state != Loading || cancelling()) {
        return;
    }
    m_job->cancelRequested = true;
    m_loadingStep = QStringLiteral("正在取消");
    m_loadingProgress = kUnknownProgress;
    emit progressChanged();
}

void StepDocument::clearError()
{
    m_errorText.clear();
    if (m_state == Error) {
        m_state = Idle;
    }
    emit changed();
}

void StepDocument::rejectFile(const QString& reason)
{
    m_errorText = reason;
    if (!m_model) {
        m_state = Error;
    }
    emit changed();
}

void StepDocument::showProgress(const QString& step, double progress)
{
    if (cancelling()) {
        return; // 取消前已经排队的进度，不能盖掉“正在取消”
    }
    m_loadingStep = step;
    m_loadingProgress = progress;
    emit progressChanged();
}

void StepDocument::finishLoading(LoadJob& job)
{
    // 取消可能来不及生效，读入照常完成或恰好出错；界面已经显示“正在取消”，一律按取消处理
    const bool isCancelled = job.cancelRequested;
    const bool isLoaded = !isCancelled && job.model;
    if (isLoaded) {
        m_model = std::move(job.model);
        m_fileName = m_loadingFileName;
        m_instanceCount = 0;
        m_triangleCount = 0;
        for (const ModelPart& part : m_model->parts) {
            m_instanceCount += qint64(part.instances.size());
            m_triangleCount += qint64(part.mesh.indices.size() / 3 * part.instances.size());
        }
    } else if (!isCancelled) {
        m_errorText = QStringLiteral("无法打开“%1”：%2").arg(m_loadingFileName, job.errorText);
    }
    m_state = m_model ? Ready : isCancelled ? Idle : Error;
    m_job.reset();
    m_loadingFileName.clear();
    if (isLoaded) {
        emit modelChanged();
    }
    emit progressChanged();
    emit changed();
}
