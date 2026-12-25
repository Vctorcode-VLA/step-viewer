// 当前打开的 STEP 文件：在后台线程里读入，把状态、进度和数量提供给界面。
// 读入期间旧模型照常显示，成功后才替换；取消或失败时旧模型不变。
#pragma once

#include <memory>

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include "app/parse_stats.h"
#include "core/model_loader.h"
#include "library/library_paths.h"

class StepDocument : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("由 main.cpp 创建")
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(QString errorText READ errorText NOTIFY changed)
    // 以下是当前显示的模型的，与正在打开的文件无关
    Q_PROPERTY(bool hasModel READ hasModel NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
    Q_PROPERTY(qint64 partCount READ partCount NOTIFY changed)
    Q_PROPERTY(qint64 instanceCount READ instanceCount NOTIFY changed)
    Q_PROPERTY(qint64 triangleCount READ triangleCount NOTIFY changed)
    Q_PROPERTY(qint64 facesWithoutMesh READ facesWithoutMesh NOTIFY changed)
    Q_PROPERTY(qint64 failedPartCount READ failedPartCount NOTIFY changed)
    // 以下只在 Loading 时有意义。进度变化频繁，用单独的信号，免得其他绑定跟着重算
    Q_PROPERTY(QString loadingFileName READ loadingFileName NOTIFY changed)
    Q_PROPERTY(QString loadingStep READ loadingStep NOTIFY progressChanged)
    Q_PROPERTY(double loadingProgress READ loadingProgress NOTIFY progressChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY progressChanged)

public:
    // Ready：有模型，且没有在读入；上一次打开失败时可能同时带有 errorText。
    // Error：没有模型，errorText 是原因。
    enum State { Idle, Loading, Ready, Error };
    Q_ENUM(State)

    // 读入结果的缓存放在 paths 指定的位置；useCache 为 false 时既不读也不写。
    // 每次读入的经过都告诉 stats，它要比本对象存在得久
    StepDocument(const LibraryPaths& paths, bool useCache, ParseStats& stats, QObject* parent = nullptr);

    // 只接受本机文件。displayName 非空时，显示的文件名和类型检查都用它：文件库里的文件在磁盘上以哈希命名。
    // 正在加载时（包括正在取消时）忽略。打不开时已经打开的模型保持不变，只设置 errorText。
    Q_INVOKABLE void open(const QUrl& url, const QString& displayName = {});
    // 请求停止读入。后台线程结束后才离开 Loading，回到有模型时的 Ready 或没有模型时的 Idle。
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clearError();
    // 关闭当前模型并清除错误，回到 Idle。正在加载时忽略
    Q_INVOKABLE void close();

    State state() const { return m_state; }
    QString errorText() const { return m_errorText; }
    bool hasModel() const { return m_model != nullptr; }
    QString fileName() const { return m_fileName; }
    qint64 partCount() const { return m_model ? qint64(m_model->parts.size()) : 0; }
    qint64 instanceCount() const { return m_instanceCount; }
    qint64 triangleCount() const { return m_triangleCount; }
    qint64 facesWithoutMesh() const { return m_model ? qint64(m_model->facesWithoutMesh) : 0; }
    qint64 failedPartCount() const { return m_model ? qint64(m_model->failedParts.size()) : 0; }
    QString loadingFileName() const { return m_loadingFileName; }
    QString loadingStep() const { return m_loadingStep; }
    double loadingProgress() const { return m_loadingProgress; } // 0 到 1；负数表示没有细分进度
    bool cancelling() const;

    // 当前显示的模型，Loading 时是旧模型；没有时为空
    std::shared_ptr<const LoadedModel> model() const { return m_model; }

signals:
    void changed();
    void progressChanged();
    void modelChanged(); // 只在模型真正被替换或关闭时发出：视图收到后会重置视角

private:
    struct LoadJob;

    void rejectFile(const QString& reason);
    void showProgress(ParseStep step, double progress);
    void finishLoading(LoadJob& job);

    const LibraryPaths m_paths;
    const bool m_useCache;
    ParseStats& m_stats;
    State m_state = Idle;
    QString m_errorText;
    std::shared_ptr<const LoadedModel> m_model;
    QString m_fileName;
    qint64 m_instanceCount = 0;
    qint64 m_triangleCount = 0; // 零件的三角形数乘以实例数，即实际绘制的数量

    std::shared_ptr<LoadJob> m_job; // 只在 Loading 时非空
    QString m_loadingFileName;
    QString m_loadingStep;
    double m_loadingProgress = -1.0;
};
