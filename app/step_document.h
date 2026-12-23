// 当前打开的 STEP 文件：在后台线程里读入，把状态和数量提供给界面。
// 加载中不得销毁：后台线程结束时要回调本对象。main.cpp 在加载中退出时直接结束进程，不析构它。
#pragma once

#include <memory>

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include "core/model_loader.h"

class StepDocument : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("由 main.cpp 创建")
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(QString errorText READ errorText NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
    Q_PROPERTY(qint64 partCount READ partCount NOTIFY changed)
    Q_PROPERTY(qint64 instanceCount READ instanceCount NOTIFY changed)
    Q_PROPERTY(qint64 triangleCount READ triangleCount NOTIFY changed)
    Q_PROPERTY(qint64 facesWithoutMesh READ facesWithoutMesh NOTIFY changed)
    Q_PROPERTY(qint64 failedPartCount READ failedPartCount NOTIFY changed)

public:
    enum State { Idle, Loading, Ready, Error };
    Q_ENUM(State)

    explicit StepDocument(QObject* parent = nullptr);

    // 本机文件或安卓的 content:// 地址。正在加载时忽略。
    // 地址不可用或扩展名不对时，已经打开的模型保持不变，只设置 errorText。
    Q_INVOKABLE void open(const QUrl& url);
    Q_INVOKABLE void clearError();

    State state() const { return m_state; }
    QString errorText() const { return m_errorText; }
    QString fileName() const { return m_fileName; }
    qint64 partCount() const { return m_model ? qint64(m_model->parts.size()) : 0; }
    qint64 instanceCount() const { return m_instanceCount; }
    qint64 triangleCount() const { return m_triangleCount; }
    qint64 facesWithoutMesh() const { return m_model ? qint64(m_model->facesWithoutMesh) : 0; }
    qint64 failedPartCount() const { return m_model ? qint64(m_model->failedParts.size()) : 0; }

    std::shared_ptr<const LoadedModel> model() const { return m_model; } // 只在 Ready 时非空

signals:
    void changed();
    void modelChanged();

private:
    void rejectFile(const QString& reason);
    void finishLoading(std::shared_ptr<const LoadedModel> model, const QString& errorText);

    State m_state = Idle;
    QString m_errorText;
    QString m_fileName;
    std::shared_ptr<const LoadedModel> m_model;
    qint64 m_instanceCount = 0;
    qint64 m_triangleCount = 0; // 零件的三角形数乘以实例数，即实际绘制的数量
};
