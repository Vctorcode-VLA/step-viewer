#include "app/model_renderer.h"

#include <cstring>
#include <limits>
#include <utility>

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>

#include "app/part_palette.h"

namespace {

// 与 shaders/model.vert 里的 std140 uniform 块一致
struct CameraUniforms {
    float viewProjection[16];
    float view[16];
};
struct InstanceUniforms {
    float model[16]; // 列主序
    float color[4]; // a 是面色的权重
    float highlight[4];
};
static_assert(sizeof(CameraUniforms) == 128 && sizeof(InstanceUniforms) == 96);

const QColor kTransparent(0, 0, 0, 0); // 背景由界面画在视图下面

QShader LoadShader(const QString& name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? QShader::fromSerialized(file.readAll()) : QShader();
}

InstanceUniforms MakeInstanceUniforms(const std::array<double, 12>& toWorld,
                                      const std::array<double, 3>& sceneOrigin)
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
    return uniforms;
}

// 每个顶点 4 个字节：它所在的面自己的颜色，没有时全为 0
QByteArray VertexColors(const ModelPart& part)
{
    QByteArray colors(qsizetype(part.mesh.positions.size() / 3 * sizeof(ColorBytes)), '\0');
    char* bytes = colors.data();
    for (std::size_t face = 0; face < part.faceColors.size(); ++face) {
        const ColorBytes& color = part.faceColors[face];
        if (color[3] == 0) {
            continue;
        }
        const MeshFaceRange& range = part.mesh.faces[face];
        const std::size_t begin = std::size_t{3} * range.firstTriangle;
        const std::size_t end = begin + std::size_t{3} * range.triangleCount;
        for (std::size_t i = begin; i < end; ++i) { // 顶点不跨面共享，不会互相覆盖
            std::memcpy(bytes + part.mesh.indices[i] * sizeof(ColorBytes), color.data(), sizeof(ColorBytes));
        }
    }
    return colors;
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
    std::shared_ptr<const InstanceDisplay> display = viewport->instanceDisplay();
    if (display && display->model != m_model) {
        display.reset(); // 模型刚换，装配树还没跟上
    }
    if (m_display != display || m_highlightColor != viewport->highlightColor()
        || m_useFileColors != viewport->useFileColors()) {
        m_display = std::move(display);
        m_highlightColor = viewport->highlightColor();
        m_useFileColors = viewport->useFileColors();
        m_instancesNeedWrite = true;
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

    if (m_instancesNeedWrite && !m_parts.empty()) {
        writeInstances(updates);
    }
    m_instancesNeedWrite = false;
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
                {part.vertices.get(), part.colorOffset},
            };
            cb->setVertexInput(0, 3, inputs, part.indices.get(), 0, QRhiCommandBuffer::IndexUInt32);
            for (std::uint32_t i = 0; i < part.instanceCount; ++i) {
                if (isHidden(part.firstInstance + i)) {
                    continue;
                }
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

    std::uint32_t nextInstance = 0;
    m_parts.reserve(m_model->parts.size());
    for (const ModelPart& part : m_model->parts) {
        const QByteArray positions = BytesWithoutCopy(part.mesh.positions);
        const QByteArray normals = BytesWithoutCopy(part.mesh.normals);
        const QByteArray indices = BytesWithoutCopy(part.mesh.indices);
        const QByteArray colors = VertexColors(part); // 自己持有数据，由更新批次保留到用完

        PartBuffers buffers;
        buffers.vertices = createBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer,
                                        std::size_t(positions.size()) + std::size_t(normals.size())
                                            + std::size_t(colors.size()));
        buffers.indices =
            createBuffer(QRhiBuffer::Immutable, QRhiBuffer::IndexBuffer, std::size_t(indices.size()));
        if (!buffers.vertices || !buffers.indices) {
            reportError(outOfMemory);
            return false;
        }
        buffers.normalOffset = std::uint32_t(positions.size());
        buffers.colorOffset = buffers.normalOffset + std::uint32_t(normals.size());
        buffers.indexCount = std::uint32_t(part.mesh.indices.size());
        buffers.firstInstance = nextInstance;
        buffers.instanceCount = std::uint32_t(part.instances.size());
        updates->uploadStaticBuffer(buffers.vertices.get(), 0, positions);
        updates->uploadStaticBuffer(buffers.vertices.get(), buffers.normalOffset, normals);
        updates->uploadStaticBuffer(buffers.vertices.get(), buffers.colorOffset, colors);
        updates->uploadStaticBuffer(buffers.indices.get(), 0, indices);
        nextInstance += buffers.instanceCount;
        m_parts.push_back(std::move(buffers));
    }
    m_instancesNeedWrite = true;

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
    layout.setBindings({{3 * sizeof(float)}, {3 * sizeof(float)}, {sizeof(ColorBytes)}});
    layout.setAttributes({
        {0, 0, QRhiVertexInputAttribute::Float3, 0},
        {1, 1, QRhiVertexInputAttribute::Float3, 0},
        {2, 2, QRhiVertexInputAttribute::UNormByte4, 0},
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

void ModelRenderer::writeInstances(QRhiResourceUpdateBatch* updates)
{
    QByteArray data(qsizetype(m_instanceBuffer->size()), '\0');
    std::size_t index = 0;
    for (std::size_t partIndex = 0; partIndex < m_model->parts.size(); ++partIndex) {
        const ModelPart& part = m_model->parts[partIndex];
        for (std::size_t i = 0; i < part.instances.size(); ++i, ++index) {
            InstanceUniforms uniforms = MakeInstanceUniforms(part.instances[i], m_sceneOrigin);
            std::memcpy(uniforms.color, PartPaletteColor(partIndex), 3 * sizeof(float));
            if (m_useFileColors) {
                if (!part.instanceColors.empty() && part.instanceColors[i][3] != 0) {
                    for (int channel = 0; channel < 3; ++channel) {
                        uniforms.color[channel] = float(part.instanceColors[i][channel]) / 255.0f;
                    }
                }
                uniforms.color[3] = 1.0f;
            }
            if (m_display && (m_display->flags[index] & InstanceSelected)) {
                uniforms.highlight[0] = m_highlightColor.redF();
                uniforms.highlight[1] = m_highlightColor.greenF();
                uniforms.highlight[2] = m_highlightColor.blueF();
                uniforms.highlight[3] = 1.0f;
            }
            std::memcpy(data.data() + index * m_instanceStride, &uniforms, sizeof(uniforms));
        }
    }
    updates->updateDynamicBuffer(m_instanceBuffer.get(), 0, data);
}

bool ModelRenderer::isHidden(std::uint32_t instance) const
{
    return m_display && (m_display->flags[instance] & InstanceHidden);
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
