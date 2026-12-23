#include "app/model_renderer.h"

#include <cstring>
#include <limits>
#include <utility>

#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QFile>

namespace {

// 与 shaders/model.vert 里的 std140 uniform 块一致
struct CameraUniforms {
    float viewProjection[16];
    float view[16];
};
struct InstanceUniforms {
    float model[16]; // 列主序
    float color[4];
};
static_assert(sizeof(CameraUniforms) == 128 && sizeof(InstanceUniforms) == 80);

const QColor kTransparent(0, 0, 0, 0); // 背景由界面画在视图下面

// 第一版不读 STEP 里的颜色，按零件序号循环取色
constexpr float kPartColors[][3] = {
    {0.36f, 0.56f, 0.78f}, {0.90f, 0.60f, 0.34f}, {0.45f, 0.70f, 0.47f}, {0.80f, 0.42f, 0.42f},
    {0.60f, 0.52f, 0.76f}, {0.86f, 0.76f, 0.40f}, {0.38f, 0.70f, 0.72f}, {0.83f, 0.55f, 0.70f},
    {0.62f, 0.52f, 0.42f}, {0.60f, 0.66f, 0.72f},
};

QShader LoadShader(const QString& name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? QShader::fromSerialized(file.readAll()) : QShader();
}

InstanceUniforms MakeInstanceUniforms(const std::array<double, 12>& toWorld,
                                      const std::array<double, 3>& sceneOrigin, std::size_t partIndex)
{
    InstanceUniforms uniforms = {};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            uniforms.model[column * 4 + row] = float(toWorld[row * 4 + column]);
        }
        // 先用 double 减去原点再转 float
        uniforms.model[12 + row] = float(toWorld[row * 4 + 3] - sceneOrigin[row]);
    }
    uniforms.model[15] = 1.0f;
    const float* color = kPartColors[partIndex % std::size(kPartColors)];
    std::memcpy(uniforms.color, color, 3 * sizeof(float));
    uniforms.color[3] = 1.0f;
    return uniforms;
}

// 不复制，数据要保持到这一帧结束；QRhi 在一帧之内就把它写进图形缓冲
template <typename T>
QByteArray BytesWithoutCopy(const std::vector<T>& values)
{
    return QByteArray::fromRawData(reinterpret_cast<const char*>(values.data()),
                                   qsizetype(values.size() * sizeof(T)));
}

} // namespace

void ModelRenderer::initialize(QRhiCommandBuffer*)
{
    if (m_rhi != rhi()) {
        // 图形设备换了，旧设备上的资源全部作废
        m_pipeline.reset();
        m_bindings.reset();
        m_cameraBuffer.reset();
        releaseModelBuffers();
        m_rhi = rhi();
        m_modelNeedsUpload = true;
    }
    if (m_sampleCount != renderTarget()->sampleCount()) {
        m_sampleCount = renderTarget()->sampleCount();
        m_pipeline.reset();
    }
}

void ModelRenderer::synchronize(QQuickRhiItem* item)
{
    auto* viewport = static_cast<ModelViewportItem*>(item);
    m_viewport = viewport;
    m_camera = viewport->camera();
    if (m_model != viewport->model()) {
        m_model = viewport->model();
        m_sceneOrigin = viewport->sceneOrigin();
        m_modelNeedsUpload = true;
    }
}

void ModelRenderer::render(QRhiCommandBuffer* cb)
{
    QRhiResourceUpdateBatch* updates = m_rhi->nextResourceUpdateBatch();
    const bool isNewModel = m_modelNeedsUpload;
    if (m_modelNeedsUpload) {
        m_modelNeedsUpload = false;
        releaseModelBuffers();
        reportError(QString());
        if (m_model && !uploadModel(updates)) {
            // 这一批里可能已有写入刚创建的缓冲的操作，必须连同缓冲一起丢弃
            updates->release();
            updates = m_rhi->nextResourceUpdateBatch();
            releaseModelBuffers();
        }
    }
    if (!m_parts.empty() && !m_pipeline && !createPipeline()) {
        updates->release();
        updates = m_rhi->nextResourceUpdateBatch();
        releaseModelBuffers();
    }

    if (!m_parts.empty()) {
        const QMatrix4x4 view = m_camera.viewMatrix();
        const QMatrix4x4 viewProjection =
            m_rhi->clipSpaceCorrMatrix() * m_camera.projectionMatrix() * view;
        CameraUniforms uniforms;
        std::memcpy(uniforms.viewProjection, viewProjection.constData(), sizeof(uniforms.viewProjection));
        std::memcpy(uniforms.view, view.constData(), sizeof(uniforms.view));
        updates->updateDynamicBuffer(m_cameraBuffer.get(), 0, sizeof(uniforms), &uniforms);
    }

    cb->beginPass(renderTarget(), kTransparent, {1.0f, 0}, updates);
    if (!m_parts.empty()) {
        const QSize size = renderTarget()->pixelSize();
        cb->setGraphicsPipeline(m_pipeline.get());
        cb->setViewport(QRhiViewport(0, 0, float(size.width()), float(size.height())));
        for (const PartBuffers& part : m_parts) {
            const QRhiCommandBuffer::VertexInput inputs[] = {
                {part.vertices.get(), 0},
                {part.vertices.get(), part.normalOffset},
            };
            cb->setVertexInput(0, 2, inputs, part.indices.get(), 0, QRhiCommandBuffer::IndexUInt32);
            for (std::uint32_t i = 0; i < part.instanceCount; ++i) {
                const QRhiCommandBuffer::DynamicOffset offset(1, (part.firstInstance + i) * m_instanceStride);
                cb->setShaderResources(m_bindings.get(), 1, &offset);
                cb->drawIndexed(part.indexCount);
            }
        }
    }
    cb->endPass();
    if (isNewModel && !m_parts.empty()) {
        reportModelDisplayed();
    }
}

std::unique_ptr<QRhiBuffer> ModelRenderer::createBuffer(QRhiBuffer::Type type,
                                                        QRhiBuffer::UsageFlags usage, std::size_t size)
{
    if (size > std::numeric_limits<quint32>::max()) {
        return nullptr;
    }
    std::unique_ptr<QRhiBuffer> buffer(m_rhi->newBuffer(type, usage, quint32(size)));
    return buffer->create() ? std::move(buffer) : nullptr;
}

bool ModelRenderer::uploadModel(QRhiResourceUpdateBatch* updates)
{
    if (!m_rhi->isFeatureSupported(QRhi::ElementIndexUint)) {
        reportError(QStringLiteral("这台设备的图形接口不支持 32 位索引，无法显示模型"));
        return false;
    }
    const QString outOfMemory = QStringLiteral("显存不足，无法显示这个模型");

    m_instanceStride = std::uint32_t(m_rhi->ubufAligned(int(sizeof(InstanceUniforms))));
    std::size_t instanceCount = 0;
    for (const ModelPart& part : m_model->parts) {
        instanceCount += part.instances.size();
    }
    if (instanceCount == 0) {
        return true;
    }
    if (!m_cameraBuffer) {
        m_cameraBuffer =
            createBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(CameraUniforms));
    }
    m_instanceBuffer = createBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer,
                                    instanceCount * m_instanceStride);
    if (!m_cameraBuffer || !m_instanceBuffer) {
        reportError(outOfMemory);
        return false;
    }

    QByteArray instanceData(qsizetype(instanceCount * m_instanceStride), '\0');
    std::uint32_t nextInstance = 0;
    m_parts.reserve(m_model->parts.size());
    for (std::size_t partIndex = 0; partIndex < m_model->parts.size(); ++partIndex) {
        const ModelPart& part = m_model->parts[partIndex];
        const QByteArray positions = BytesWithoutCopy(part.mesh.positions);
        const QByteArray normals = BytesWithoutCopy(part.mesh.normals);
        const QByteArray indices = BytesWithoutCopy(part.mesh.indices);

        PartBuffers buffers;
        buffers.vertices = createBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer,
                                        std::size_t(positions.size()) + std::size_t(normals.size()));
        buffers.indices =
            createBuffer(QRhiBuffer::Immutable, QRhiBuffer::IndexBuffer, std::size_t(indices.size()));
        if (!buffers.vertices || !buffers.indices) {
            reportError(outOfMemory);
            return false;
        }
        buffers.normalOffset = std::uint32_t(positions.size());
        buffers.indexCount = std::uint32_t(part.mesh.indices.size());
        buffers.firstInstance = nextInstance;
        buffers.instanceCount = std::uint32_t(part.instances.size());
        updates->uploadStaticBuffer(buffers.vertices.get(), 0, positions);
        updates->uploadStaticBuffer(buffers.vertices.get(), buffers.normalOffset, normals);
        updates->uploadStaticBuffer(buffers.indices.get(), 0, indices);
        m_parts.push_back(std::move(buffers));

        for (const std::array<double, 12>& toWorld : part.instances) {
            const InstanceUniforms uniforms = MakeInstanceUniforms(toWorld, m_sceneOrigin, partIndex);
            std::memcpy(instanceData.data() + std::size_t(nextInstance) * m_instanceStride, &uniforms,
                        sizeof(uniforms));
            ++nextInstance;
        }
    }
    updates->updateDynamicBuffer(m_instanceBuffer.get(), 0, instanceData);

    // 绑定的布局始终相同，换模型时管线可以继续用
    if (!m_bindings) {
        m_bindings.reset(m_rhi->newShaderResourceBindings());
    }
    m_bindings->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage,
                                                 m_cameraBuffer.get()),
        QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(
            1, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage,
            m_instanceBuffer.get(), sizeof(InstanceUniforms)),
    });
    if (!m_bindings->create()) {
        reportError(outOfMemory);
        return false;
    }
    return true;
}

bool ModelRenderer::createPipeline()
{
    std::unique_ptr<QRhiGraphicsPipeline> pipeline(m_rhi->newGraphicsPipeline());
    pipeline->setShaderStages({
        {QRhiShaderStage::Vertex, LoadShader(QStringLiteral(":/shaders/model.vert.qsb"))},
        {QRhiShaderStage::Fragment, LoadShader(QStringLiteral(":/shaders/model.frag.qsb"))},
    });
    QRhiVertexInputLayout layout;
    layout.setBindings({{3 * sizeof(float)}, {3 * sizeof(float)}});
    layout.setAttributes({
        {0, 0, QRhiVertexInputAttribute::Float3, 0},
        {1, 1, QRhiVertexInputAttribute::Float3, 0},
    });
    pipeline->setVertexInputLayout(layout);
    pipeline->setDepthTest(true);
    pipeline->setDepthWrite(true);
    pipeline->setCullMode(QRhiGraphicsPipeline::None); // 曲面片可能只有背面朝向观察者
    pipeline->setSampleCount(m_sampleCount);
    pipeline->setShaderResourceBindings(m_bindings.get());
    pipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    if (!pipeline->create()) {
        reportError(QStringLiteral("创建图形管线失败，无法显示模型"));
        return false;
    }
    m_pipeline = std::move(pipeline);
    return true;
}

void ModelRenderer::releaseModelBuffers()
{
    m_parts.clear();
    m_instanceBuffer.reset();
}

void ModelRenderer::reportError(const QString& error) const
{
    // 不能等下一次 synchronize()：画面静止时它不会被调用，用户就看不到错误。
    // 此时界面线程可能正在销毁视图，所以投递给一定还在的应用对象，到界面线程里再检查视图是否还在
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [viewport = m_viewport, error] {
            if (viewport) {
                viewport->setRenderError(error);
            }
        },
        Qt::QueuedConnection);
}

void ModelRenderer::reportModelDisplayed() const
{
    // 投递方式同 reportError。轮到处理时视图可能已经换了模型，那就不算数
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [viewport = m_viewport, displayed = std::weak_ptr<const LoadedModel>(m_model)] {
            const std::shared_ptr<const LoadedModel> model = displayed.lock();
            if (viewport && model && viewport->model() == model) {
                emit viewport->modelDisplayed();
            }
        },
        Qt::QueuedConnection);
}
