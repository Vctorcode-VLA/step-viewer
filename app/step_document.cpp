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
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QThread>

#include "app/power_throttling.h"
#include "core/model_cache.h"

namespace {

// OpenCASCADE 处理嵌套很深的形状时递归较深，安卓的默认线程栈只有 1 MB
constexpr uint kLoaderStackBytes = 64 * 1024 * 1024;
constexpr qint64 kFileBlockBytes = 1024 * 1024;
constexpr qint64 kProgressIntervalMs = 80;
constexpr double kUnknownProgress = -1.0;

std::filesystem::path ToPath(const QString& file)
{
    return std::filesystem::path(file.toStdU16String());
}

ParseStep StepOf(LoadStage stage)
{
    switch (stage) {
    case LoadStage::ReadFile:
        return ParseStep::ReadFile;
    case LoadStage::Transfer:
        return ParseStep::Transfer;
    case LoadStage::ProcessParts:
        break;
    }
    return ParseStep::ProcessParts;
}

QString StepText(ParseStep step)
{
    switch (step) {
    case ParseStep::CheckFile:
        return QStringLiteral("正在核对文件");
    case ParseStep::ReadFile:
        return QStringLiteral("正在读取文件");
    case ParseStep::Transfer:
        return QStringLiteral("正在转换几何");
    case ParseStep::ProcessParts:
    case ParseStep::WriteCache: // 时间短，读入时不单独说明，只在“上次解析”里分开计时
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
// 换步骤、在有进度和不确定之间切换时总是送出，否则界面会停在上一步。顺便记下各步的用时。
class ProgressReporter {
public:
    using Send = std::function<void(ParseStep step, double progress)>;

    explicit ProgressReporter(Send send) : m_send(std::move(send)) { m_stepTimes.fill(-1); }

    void report(ParseStep step, double progress)
    {
        if (step != m_step) {
            closeStep();
        }
        const bool isSameKind = step == m_step && (progress < 0.0) == (m_progress < 0.0);
        if (isSameKind && m_sinceSent.isValid() && m_sinceSent.elapsed() < kProgressIntervalMs) {
            return;
        }
        m_step = step;
        m_progress = progress;
        m_sinceSent.start();
        m_send(step, progress);
    }

    // 全部做完后调用
    ParseStepTimes finish()
    {
        closeStep();
        return m_stepTimes;
    }

private:
    // 记下到现在为止的这一步的用时，从现在起算下一步
    void closeStep()
    {
        if (m_step) {
            m_stepTimes[std::size_t(*m_step)] = m_sinceStep.elapsed();
        }
        m_sinceStep.start();
    }

    Send m_send;
    std::optional<ParseStep> m_step;
    QElapsedTimer m_sinceStep;
    ParseStepTimes m_stepTimes;
    double m_progress = kUnknownProgress;
    QElapsedTimer m_sinceSent;
};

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
        progress.report(ParseStep::CheckFile, size > 0 ? qMin(double(done) / double(size), 1.0) : 1.0);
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

std::shared_ptr<const LoadedModel> LoadFile(const QString& file, const LibraryPaths& paths,
                                            bool useCache, ProgressReporter& progress,
                                            const std::atomic<bool>& cancelRequested,
                                            std::atomic<unsigned>& usedThreads)
{
    const auto stamp = FileStamp(file);
    std::filesystem::path cacheFile;
    if (useCache) {
        const QByteArray hash = HashFileContents(file, progress, cancelRequested);
        progress.report(ParseStep::CheckFile, kUnknownProgress); // 读缓存没有细分进度
        cacheFile = ToPath(paths.modelCacheFile(QString::fromLatin1(hash.toHex())));
        if (std::optional<LoadedModel> cached = ReadModelCache(cacheFile)) {
            return CheckedModel(std::move(*cached));
        }
    }

    LoadOptions options;
    options.cancelRequested = &cancelRequested;
    options.usedThreads = &usedThreads;
    options.onProgress = [&progress](LoadStage stage, double fraction) {
        // 字节读完后还要建立实体，大文件要几秒，这一段没有进度
        const bool isBuildingEntities = stage == LoadStage::ReadFile && fraction >= 1.0;
        progress.report(StepOf(stage), isBuildingEntities ? kUnknownProgress : fraction);
    };
    const std::shared_ptr<const LoadedModel> model = CheckedModel(LoadStepModel(ToPath(file), options));
    ThrowIfCancelled(cancelRequested);

    // 读入期间文件被改写时，结果与开始时算的哈希对不上，不能存
    if (useCache && FileStamp(file) == stamp) {
        progress.report(ParseStep::WriteCache, kUnknownProgress);
        try {
            WriteModelCache(*model, cacheFile);
        } catch (const std::exception& error) {
            // 模型已经读好，存不下来（例如磁盘已满）只是下次还要重新解析
            qWarning("模型缓存没有写成：%s", error.what());
        } catch (...) {
            qWarning("模型缓存没有写成");
        }
    }
    return model;
}

} // namespace

// 一次读入。由界面线程和后台线程共同持有，谁先结束都不会留下悬空指针。
struct StepDocument::LoadJob {
    std::atomic<bool> cancelRequested{false}; // 只由界面线程置位
    // 后台线程写，界面线程随时读。单独分配：ParseStats 也持有它，不能因此留住整个模型
    const std::shared_ptr<std::atomic<unsigned>> usedThreads = std::make_shared<std::atomic<unsigned>>(0u);
    // 以下由后台线程写，线程结束后界面线程才读
    std::shared_ptr<const LoadedModel> model;
    QString errorText;
    ParseStepTimes stepTimes = {-1, -1, -1, -1, -1}; // 只在读入成功时有意义
};

StepDocument::StepDocument(const LibraryPaths& paths, bool useCache, ParseStats& stats, QObject* parent)
    : QObject(parent), m_paths(paths), m_useCache(useCache), m_stats(stats)
{
    // 上次在读入过程中退出或被系统结束时会留下没有写完的缓存
    RemoveStaleCacheTempFiles(ToPath(m_paths.modelCacheDir));
}

bool StepDocument::cancelling() const
{
    return m_job && m_job->cancelRequested;
}

void StepDocument::open(const QUrl& url, const QString& displayName)
{
    if (m_state == Loading) {
        return;
    }
    if (!url.isLocalFile()) {
        rejectFile(QStringLiteral("只能打开本机上的文件"));
        return;
    }
    const QString source = url.toLocalFile();
    const QString name = displayName.isEmpty() ? QFileInfo(source).fileName() : displayName;
    const QString suffix = QFileInfo(name).suffix().toLower();
    if (suffix != QLatin1String("step") && suffix != QLatin1String("stp")) {
        rejectFile(QStringLiteral("“%1”不是 STEP 文件（.step 或 .stp）").arg(name));
        return;
    }

    const auto job = std::make_shared<LoadJob>();
    m_job = job;
    m_errorText.clear();
    m_loadingFileName = name;
    m_loadingStep = StepText(m_useCache ? ParseStep::CheckFile : ParseStep::ReadFile);
    m_loadingProgress = kUnknownProgress;
    m_state = Loading;
    m_stats.loadStarted(QFileInfo(source).size(), job->usedThreads);
    emit progressChanged();
    emit changed();

    // 投递给应用对象，在界面线程里才判断本对象是否还在：后台线程里判断后仍可能被销毁
    const ProgressReporter::Send sendProgress = [document = QPointer<StepDocument>(this)](
                                                    ParseStep step, double progress) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [document, step, progress] {
                if (document) {
                    document->showProgress(step, progress);
                }
            },
            Qt::QueuedConnection);
    };
    QThread* worker = QThread::create([job, source, paths = m_paths, useCache = m_useCache, sendProgress] {
        const PowerThrottlingDisabler fullSpeed;
        ProgressReporter progress(sendProgress);
        try {
            job->model = LoadFile(source, paths, useCache, progress, job->cancelRequested, *job->usedThreads);
            job->stepTimes = progress.finish();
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

void StepDocument::close()
{
    if (m_state == Loading) {
        return;
    }
    const bool hadModel = hasModel();
    m_model.reset();
    m_fileName.clear();
    m_instanceCount = 0;
    m_triangleCount = 0;
    m_errorText.clear();
    m_state = Idle;
    if (hadModel) {
        emit modelChanged();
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

void StepDocument::showProgress(ParseStep step, double progress)
{
    if (cancelling()) {
        return; // 取消前已经排队的进度，不能盖掉“正在取消”
    }
    m_loadingStep = StepText(step);
    m_loadingProgress = progress;
    m_stats.stepChanged(step, progress);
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
        m_stats.loadDone(job.stepTimes, partCount(), m_instanceCount, m_triangleCount);
    } else if (isCancelled) {
        m_stats.loadCancelled();
    } else {
        m_stats.loadFailed(job.errorText);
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
