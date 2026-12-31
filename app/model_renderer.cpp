#include "app/model_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>

#include "app/part_palette.h"

namespace {

// 与 shaders 目录里各着色器的 std140 uniform 块一致
struct CameraUniforms {
    float viewProjection[16];
    float view[16];
    float clipPlane[4];
};
struct InstanceUniforms {
    float model[16]; // 列主序
    float color[4]; // a 是面色的权重
    float highlight[4];
    float capColor[4]; // a 不用
};
static_assert(sizeof(CameraUniforms) == 144 && sizeof(InstanceUniforms) == 112);

constexpr std::size_t kCapRectangleBytes = 4 * 3 * sizeof(float);
// 实例包围盒外扩的量占它对角线的比例。零件包围盒按精确几何求得，网格可能略微超出；
// 判断是否被切开时宁可多算，少算会漏掉截面
constexpr double kBoundsMarginRatio = 1e-3;
constexpr double kCapMarginRatio = 0.1; // 截面矩形四周留的边占模型包围盒对角线的比例
constexpr double kScissorMargin = 2.0; // 像素
constexpr float kTransparentOpacity = 0.3f; // 透明的零件每一层表面的不透明度

const QString kPartVertexShader = QStringLiteral(":/shaders/model.vert.qsb");
const QString kModelFragmentShader = QStringLiteral(":/shaders/model.frag.qsb");

const QColor kTransparent(0, 0, 0, 0); // 背景由界面画在视图下面

QShader LoadShader(const QString& name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? QShader::fromSerialized(file.readAll()) : QShader();
}

// PartBuffers::vertices 的布局
QRhiVertexInputLayout PartVertexLayout()
{
    QRhiVertexInputLayout layout;
    layout.setBindings({{3 * sizeof(float)}, {3 * sizeof(float)}, {sizeof(ColorBytes)}});
    layout.setAttributes({
        {0, 0, QRhiVertexInputAttribute::Float3, 0},
        {1, 1, QRhiVertexInputAttribute::Float3, 0},
        {2, 2, QRhiVertexInputAttribute::UNormByte4, 0},
    });
    return layout;
}

// 按混合常量的比例盖在已有的画面上，常量的四个分量都要设成不透明度。
// 着色器输出的 alpha 是 1，算出的正好是预乘 alpha 的颜色，与视图项的合成方式一致。
// 用 ConstantColor 的理由同 m_occludedTintPipeline
QRhiGraphicsPipeline::TargetBlend TransparentBlend()
{
    QRhiGraphicsPipeline::TargetBlend blend;
    blend.enable = true;
    blend.srcColor = QRhiGraphicsPipeline::ConstantColor;
    blend.dstColor = QRhiGraphicsPipeline::OneMinusConstantColor;
    blend.srcAlpha = QRhiGraphicsPipeline::ConstantColor;
    blend.dstAlpha = QRhiGraphicsPipeline::OneMinusConstantColor;
    return blend;
}

void SetTransparentBlendConstants(QRhiCommandBuffer* cb)
{
    cb->setBlendConstants(QColor::fromRgbF(kTransparentOpacity, kTransparentOpacity, kTransparentOpacity,
                                           kTransparentOpacity));
}

// 没有高亮的
InstanceUniforms MakeInstanceUniforms(const ModelPart& part, std::size_t partIndex, std::size_t instance,
                                      const std::array<double, 3>& sceneOrigin,
                                      const ColorBytes& dominantFaceColor, bool useFileColors)
{
    const std::array<double, 12>& toWorld = part.instances[instance];
    InstanceUniforms uniforms = {};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            uniforms.model[column * 4 + row] = float(toWorld[row * 4 + column]);
        }
        // 先用 double 减去原点再转 float
        uniforms.model[12 + row] = float(toWorld[row * 4 + 3] - sceneOrigin[row]);
    }
    uniforms.model[15] = 1.0f;

    std::memcpy(uniforms.color, PartPaletteColor(partIndex), 3 * sizeof(float));
    if (useFileColors) {
        if (!part.instanceColors.empty() && part.instanceColors[instance][3] != 0) {
            for (int channel = 0; channel < 3; ++channel) {
                uniforms.color[channel] = float(part.instanceColors[instance][channel]) / 255.0f;
            }
        }
        uniforms.color[3] = 1.0f;
    }
    const std::array<float, 3> capColor =
        InstanceSwatchColor(part, partIndex, instance, dominantFaceColor, useFileColors);
    std::copy(capColor.begin(), capColor.end(), uniforms.capColor);
    return uniforms;
}

void SetHighlight(InstanceUniforms& uniforms, const QColor& color, float strength)
{
    uniforms.highlight[0] = color.redF();
    uniforms.highlight[1] = color.greenF();
    uniforms.highlight[2] = color.blueF();
    uniforms.highlight[3] = strength;
}

// 第 corner 个角点（0 到 7），minimum 和 maximum 是包围盒的两端
QVector3D BoxCorner(const std::array<float, 3>& minimum, const std::array<float, 3>& maximum, int corner)
{
    return {(corner & 1 ? maximum : minimum)[0], (corner & 2 ? maximum : minimum)[1],
            (corner & 4 ? maximum : minimum)[2]};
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
        releasePipelines();
        m_bindings.reset();
        m_cameraBuffer.reset();
        m_capRectangle.reset();
        releaseModelBuffers();
        m_rhi = rhi();
        m_modelNeedsUpload = true;
    }
    if (m_sampleCount != renderTarget()->sampleCount()) {
        m_sampleCount = renderTarget()->sampleCount();
        releasePipelines();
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
    m_sectionPlane = viewport->sectionPlane();
    if (m_sectionPlane) { // 世界坐标换成场景坐标
        for (int axis = 0; axis < 3; ++axis) {
            m_sectionPlane->offset += m_sectionPlane->normal[axis] * m_sceneOrigin[axis];
        }
    }
    std::shared_ptr<const InstanceDisplay> display = viewport->instanceDisplay();
    if (display && display->model != m_model) {
        display.reset(); // 模型刚换，装配树还没跟上
    }
    if (m_display != display || m_highlightColor != viewport->highlightColor()
        || m_useFileColors != viewport->useFileColors() || m_isMeasuring != viewport->isMeasuring()) {
        m_display = std::move(display);
        m_hasTransparent = m_display
                           && std::any_of(m_display->flags.begin(), m_display->flags.end(),
                                          [](std::uint8_t flags) { return flags & InstanceTransparent; });
        m_highlightColor = viewport->highlightColor();
        m_useFileColors = viewport->useFileColors();
        m_isMeasuring = viewport->isMeasuring();
        m_instancesNeedWrite = true;
    }
    m_occludedHighlightOpacity = float(viewport->occludedHighlightOpacity());
    std::vector<FaceHighlight> faceHighlights = viewport->faceHighlights();
    if (m_faceHighlights != faceHighlights) {
        m_faceHighlights = std::move(faceHighlights);
        m_highlightsNeedWrite = true;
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
    if (!m_parts.empty() && !m_surfacePipeline && !createPipelines()) {
        updates->release();
        updates = m_rhi->nextResourceUpdateBatch();
        releaseModelBuffers();
    }

    if (m_instancesNeedWrite && !m_parts.empty()) {
        writeInstances(updates);
        m_highlightsNeedWrite = true; // 槽位被清掉了；底色和强调色也可能变了
    }
    m_instancesNeedWrite = false;
    if (m_highlightsNeedWrite && !m_parts.empty()) {
        writeFaceHighlights(updates);
    }
    m_highlightsNeedWrite = false;
    const bool hasCaps = m_sectionPlane && isSectionFacingViewer();
    if (!m_parts.empty()) {
        const QMatrix4x4 view = m_camera.viewMatrix();
        const QMatrix4x4 viewProjection =
            m_rhi->clipSpaceCorrMatrix() * m_camera.projectionMatrix() * view;
        CameraUniforms uniforms = {};
        std::memcpy(uniforms.viewProjection, viewProjection.constData(), sizeof(uniforms.viewProjection));
        std::memcpy(uniforms.view, view.constData(), sizeof(uniforms.view));
        uniforms.clipPlane[3] = 1.0f; // 没有剖切时恒为保留
        if (m_sectionPlane) {
            for (int axis = 0; axis < 3; ++axis) {
                uniforms.clipPlane[axis] = float(m_sectionPlane->normal[axis]);
            }
            uniforms.clipPlane[3] = float(m_sectionPlane->offset);
        }
        updates->updateDynamicBuffer(m_cameraBuffer.get(), 0, sizeof(uniforms), &uniforms);
        if (hasCaps) {
            writeCapRectangle(updates);
        }
    }
    const bool hasOccludedHighlights =
        !m_parts.empty() && needsOccludedHighlights() && createOccludedHighlightPipelines();
    const bool drawsTransparent = !m_parts.empty() && m_hasTransparent && createTransparentPipelines();

    cb->beginPass(renderTarget(), kTransparent, {1.0f, 0}, updates);
    if (!m_parts.empty()) {
        drawSurfaces(cb, false);
        if (hasCaps) {
            drawCaps(cb, false);
        }
        if (drawsTransparent) {
            drawSurfaces(cb, true);
            if (hasCaps) {
                drawCaps(cb, true);
            }
        }
        if (hasOccludedHighlights) {
            drawOccludedHighlights(cb, hasCaps);
        }
        if (!m_faceHighlights.empty()) {
            drawFaceHighlights(cb);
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
    if (!m_capRectangle) {
        m_capRectangle = createBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, kCapRectangleBytes);
    }
    m_instanceBuffer = createBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer,
                                    (instanceCount + kMaxFaceHighlights) * m_instanceStride);
    if (!m_cameraBuffer || !m_capRectangle || !m_instanceBuffer) {
        reportError(outOfMemory);
        return false;
    }

    std::uint32_t nextInstance = 0;
    m_parts.reserve(m_model->parts.size());
    m_instanceBounds.reserve(instanceCount);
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
        buffers.dominantFaceColor = DominantFaceColor(part);
        buffers.meshIsClosed = part.meshIsClosed;
        for (const std::array<double, 12>& toWorld : part.instances) {
            m_instanceBounds.push_back(makeSceneBounds(part.bbox, toWorld));
        }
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

bool ModelRenderer::createPipelines()
{
    const QRhiVertexInputLayout partLayout = PartVertexLayout();

    m_surfacePipeline = createPipeline(kPartVertexShader, kModelFragmentShader, partLayout);
    m_surfacePipeline->setDepthTest(true);
    m_surfacePipeline->setDepthWrite(true);

    m_parityPipeline = createPipeline(kPartVertexShader, kModelFragmentShader, partLayout);
    QRhiGraphicsPipeline::TargetBlend noColor;
    noColor.colorWrite = {};
    m_parityPipeline->setTargetBlends({noColor});
    QRhiGraphicsPipeline::StencilOpState invert;
    invert.compareOp = QRhiGraphicsPipeline::Always;
    invert.passOp = QRhiGraphicsPipeline::Invert;
    m_parityPipeline->setStencilTest(true);
    m_parityPipeline->setStencilFront(invert);
    m_parityPipeline->setStencilBack(invert);

    m_capPipeline = createCapPipeline();

    // 与画表面时着色器和矩阵都相同，算出的深度也就相同：恰好落在看得见的表面上，不会闪烁。
    // 透明的零件不写深度，挡不住它：变色的面不经混合，直接盖在它前面的透明层上
    m_highlightPipeline = createPipeline(kPartVertexShader, kModelFragmentShader, partLayout);
    m_highlightPipeline->setDepthTest(true);
    m_highlightPipeline->setDepthWrite(false);
    m_highlightPipeline->setDepthOp(QRhiGraphicsPipeline::LessOrEqual);

    if (!m_surfacePipeline->create() || !m_parityPipeline->create() || !m_capPipeline->create()
        || !m_highlightPipeline->create()) {
        releasePipelines();
        reportError(QStringLiteral("创建图形管线失败，无法显示模型"));
        return false;
    }
    return true;
}

std::unique_ptr<QRhiGraphicsPipeline> ModelRenderer::createCapPipeline() const
{
    QRhiVertexInputLayout rectangleLayout;
    rectangleLayout.setBindings({{3 * sizeof(float)}});
    rectangleLayout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}});
    std::unique_ptr<QRhiGraphicsPipeline> pipeline =
        createPipeline(QStringLiteral(":/shaders/cap.vert.qsb"), kModelFragmentShader, rectangleLayout);
    pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    pipeline->setFlags(QRhiGraphicsPipeline::UsesStencilRef | QRhiGraphicsPipeline::UsesScissor);
    pipeline->setDepthTest(true);
    pipeline->setDepthWrite(true);
    // 互相干涉的零件截面深度相同，先画的留下，与点选返回第一个一致
    pipeline->setDepthOp(QRhiGraphicsPipeline::Less);
    QRhiGraphicsPipeline::StencilOpState nonZero;
    nonZero.compareOp = QRhiGraphicsPipeline::NotEqual;
    nonZero.passOp = QRhiGraphicsPipeline::StencilZero;
    nonZero.depthFailOp = QRhiGraphicsPipeline::StencilZero; // 被挡住的地方也要清，后面的实例还要用
    pipeline->setStencilTest(true);
    pipeline->setStencilFront(nonZero);
    pipeline->setStencilBack(nonZero);
    return pipeline;
}

bool ModelRenderer::createTransparentPipelines()
{
    if (m_transparentSurfacePipeline || m_transparentPipelinesFailed) {
        return !m_transparentPipelinesFailed;
    }
    // 两条都不写深度：透明的零件之间、同一个零件的前后几层之间互不遮挡，按绘制的先后叠加
    m_transparentSurfacePipeline =
        createPipeline(kPartVertexShader, kModelFragmentShader, PartVertexLayout());
    m_transparentSurfacePipeline->setFlags(QRhiGraphicsPipeline::UsesBlendConstants);
    m_transparentSurfacePipeline->setTargetBlends({TransparentBlend()});
    m_transparentSurfacePipeline->setDepthTest(true);
    m_transparentSurfacePipeline->setDepthWrite(false);

    m_transparentCapPipeline = createCapPipeline();
    m_transparentCapPipeline->setFlags(m_transparentCapPipeline->flags()
                                       | QRhiGraphicsPipeline::UsesBlendConstants);
    m_transparentCapPipeline->setTargetBlends({TransparentBlend()});
    m_transparentCapPipeline->setDepthWrite(false);

    if (!m_transparentSurfacePipeline->create() || !m_transparentCapPipeline->create()) {
        m_transparentSurfacePipeline.reset();
        m_transparentCapPipeline.reset();
        m_transparentPipelinesFailed = true;
    }
    return !m_transparentPipelinesFailed;
}

bool ModelRenderer::createOccludedHighlightPipelines()
{
    if (m_occludedMarkPipeline || m_occludedPipelinesFailed) {
        return !m_occludedPipelinesFailed;
    }
    const QRhiVertexInputLayout layout = PartVertexLayout();

    // 深度的比较方式和理由同 m_highlightPipeline
    m_occludedMarkPipeline = createPipeline(kPartVertexShader, kModelFragmentShader, layout);
    m_occludedMarkPipeline->setFlags(QRhiGraphicsPipeline::UsesStencilRef);
    QRhiGraphicsPipeline::TargetBlend noColor;
    noColor.colorWrite = {};
    m_occludedMarkPipeline->setTargetBlends({noColor});
    m_occludedMarkPipeline->setDepthTest(true);
    m_occludedMarkPipeline->setDepthWrite(false);
    m_occludedMarkPipeline->setDepthOp(QRhiGraphicsPipeline::LessOrEqual);
    QRhiGraphicsPipeline::StencilOpState mark;
    mark.compareOp = QRhiGraphicsPipeline::Always;
    mark.passOp = QRhiGraphicsPipeline::Replace;
    m_occludedMarkPipeline->setStencilTest(true);
    m_occludedMarkPipeline->setStencilFront(mark);
    m_occludedMarkPipeline->setStencilBack(mark);

    QRhiVertexInputLayout rectangleLayout;
    rectangleLayout.setBindings({{3 * sizeof(float)}});
    rectangleLayout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}});
    m_occludedCapPipeline =
        createPipeline(QStringLiteral(":/shaders/cap.vert.qsb"), kModelFragmentShader, rectangleLayout);
    m_occludedCapPipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    m_occludedCapPipeline->setFlags(QRhiGraphicsPipeline::UsesStencilRef
                                    | QRhiGraphicsPipeline::UsesScissor);
    m_occludedCapPipeline->setTargetBlends({noColor});
    // 与画截面时算出的深度相同，截面看得见的地方恰好相等
    m_occludedCapPipeline->setDepthTest(true);
    m_occludedCapPipeline->setDepthWrite(false);
    m_occludedCapPipeline->setDepthOp(QRhiGraphicsPipeline::LessOrEqual);
    // 只看最高位：m_parityPipeline 取反之后，这个实例的截面范围内最高位是 1。
    // 截面被别的东西挡住时再取反一次，回到原来的 0 或 1
    QRhiGraphicsPipeline::StencilOpState markCap;
    markCap.compareOp = QRhiGraphicsPipeline::Equal;
    markCap.failOp = QRhiGraphicsPipeline::Keep;
    markCap.depthFailOp = QRhiGraphicsPipeline::Invert;
    markCap.passOp = QRhiGraphicsPipeline::Replace;
    m_occludedCapPipeline->setStencilTest(true);
    m_occludedCapPipeline->setStencilFront(markCap);
    m_occludedCapPipeline->setStencilBack(markCap);
    m_occludedCapPipeline->setStencilReadMask(0x80);

    m_occludedTintPipeline =
        createPipeline(kPartVertexShader, QStringLiteral(":/shaders/tint.frag.qsb"), layout);
    m_occludedTintPipeline->setFlags(QRhiGraphicsPipeline::UsesStencilRef
                                     | QRhiGraphicsPipeline::UsesBlendConstants);
    // 用 ConstantColor：Direct3D 11 没有 ConstantAlpha 这个因子
    QRhiGraphicsPipeline::TargetBlend tint;
    tint.enable = true;
    tint.srcColor = QRhiGraphicsPipeline::ConstantColor;
    tint.dstColor = QRhiGraphicsPipeline::OneMinusConstantColor;
    tint.colorWrite = QRhiGraphicsPipeline::R | QRhiGraphicsPipeline::G | QRhiGraphicsPipeline::B;
    m_occludedTintPipeline->setTargetBlends({tint});
    m_occludedTintPipeline->setDepthTest(false);
    m_occludedTintPipeline->setDepthWrite(false);
    // 染过的像素变成非 0，前后几层重叠的地方不会越染越深。参考值是 0，所以用 Invert 而不是 Replace
    QRhiGraphicsPipeline::StencilOpState onlyOnce;
    onlyOnce.compareOp = QRhiGraphicsPipeline::Equal;
    onlyOnce.passOp = QRhiGraphicsPipeline::Invert;
    m_occludedTintPipeline->setStencilTest(true);
    m_occludedTintPipeline->setStencilFront(onlyOnce);
    m_occludedTintPipeline->setStencilBack(onlyOnce);

    if (!m_occludedMarkPipeline->create() || !m_occludedCapPipeline->create()
        || !m_occludedTintPipeline->create()) {
        m_occludedMarkPipeline.reset();
        m_occludedCapPipeline.reset();
        m_occludedTintPipeline.reset();
        m_occludedPipelinesFailed = true;
    }
    return !m_occludedPipelinesFailed;
}

std::unique_ptr<QRhiGraphicsPipeline> ModelRenderer::createPipeline(const QString& vertexShader,
                                                                    const QString& fragmentShader,
                                                                    const QRhiVertexInputLayout& layout) const
{
    std::unique_ptr<QRhiGraphicsPipeline> pipeline(m_rhi->newGraphicsPipeline());
    pipeline->setShaderStages({
        {QRhiShaderStage::Vertex, LoadShader(vertexShader)},
        {QRhiShaderStage::Fragment, LoadShader(fragmentShader)},
    });
    pipeline->setVertexInputLayout(layout);
    pipeline->setCullMode(QRhiGraphicsPipeline::None); // 曲面片可能只有背面朝向观察者
    pipeline->setSampleCount(m_sampleCount);
    pipeline->setShaderResourceBindings(m_bindings.get());
    pipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    return pipeline;
}

void ModelRenderer::writeInstances(QRhiResourceUpdateBatch* updates)
{
    QByteArray data(qsizetype(m_instanceBuffer->size()), '\0');
    std::size_t index = 0;
    for (std::size_t partIndex = 0; partIndex < m_model->parts.size(); ++partIndex) {
        const ModelPart& part = m_model->parts[partIndex];
        for (std::size_t i = 0; i < part.instances.size(); ++i, ++index) {
            InstanceUniforms uniforms = MakeInstanceUniforms(
                part, partIndex, i, m_sceneOrigin, m_parts[partIndex].dominantFaceColor, m_useFileColors);
            if (!m_isMeasuring && m_display && (m_display->flags[index] & InstanceSelected)) {
                SetHighlight(uniforms, m_highlightColor, 1.0f);
            }
            std::memcpy(data.data() + index * m_instanceStride, &uniforms, sizeof(uniforms));
        }
    }
    updates->updateDynamicBuffer(m_instanceBuffer.get(), 0, data);
}

void ModelRenderer::writeFaceHighlights(QRhiResourceUpdateBatch* updates) const
{
    std::uint32_t slot = std::uint32_t(m_instanceBounds.size()); // 接在全部实例之后
    for (const FaceHighlight& highlight : m_faceHighlights) {
        InstanceUniforms uniforms =
            MakeInstanceUniforms(m_model->parts[highlight.part], highlight.part, highlight.instance,
                                 m_sceneOrigin, m_parts[highlight.part].dominantFaceColor, m_useFileColors);
        SetHighlight(uniforms, m_highlightColor, highlight.strength);
        updates->updateDynamicBuffer(m_instanceBuffer.get(), slot * m_instanceStride, sizeof(uniforms),
                                     &uniforms);
        ++slot;
    }
}

bool ModelRenderer::isHidden(std::uint32_t instance) const
{
    return m_display && (m_display->flags[instance] & InstanceHidden);
}

bool ModelRenderer::isTransparent(std::uint32_t instance) const
{
    // 有透明的实例而管线还是空的，说明创建失败了
    return m_transparentSurfacePipeline && m_display && (m_display->flags[instance] & InstanceTransparent);
}

ModelRenderer::SceneBounds ModelRenderer::makeSceneBounds(const std::array<double, 6>& bbox,
                                                          const std::array<double, 12>& toWorld) const
{
    // 与逐个变换 8 个角点再取最小、最大的结果相同
    std::array<double, 3> center;
    std::array<double, 3> halfExtent;
    for (int row = 0; row < 3; ++row) {
        const double* m = &toWorld[row * 4];
        center[row] = m[3] - m_sceneOrigin[row];
        halfExtent[row] = 0.0;
        for (int axis = 0; axis < 3; ++axis) {
            center[row] += m[axis] * (bbox[axis] + bbox[axis + 3]) * 0.5;
            halfExtent[row] += std::abs(m[axis]) * (bbox[axis + 3] - bbox[axis]) * 0.5;
        }
    }
    const double margin =
        2.0 * std::hypot(halfExtent[0], halfExtent[1], halfExtent[2]) * kBoundsMarginRatio;
    SceneBounds bounds;
    for (int axis = 0; axis < 3; ++axis) {
        bounds.minimum[axis] = float(center[axis] - halfExtent[axis] - margin);
        bounds.maximum[axis] = float(center[axis] + halfExtent[axis] + margin);
    }
    return bounds;
}

void ModelRenderer::writeCapRectangle(QRhiResourceUpdateBatch* updates) const
{
    // 大小覆盖整个模型，不缩到单个实例：截面轮廓外侧一个像素内可能留着非零的模板值，矩形也要盖住它们，
    // 否则清不掉，会被后面的实例画上别的颜色。每个实例实际画多大由裁剪矩形限制
    const std::array<double, 6>& bbox = m_model->bbox;
    std::array<double, 3> halfExtent;
    for (int axis = 0; axis < 3; ++axis) {
        halfExtent[axis] = (bbox[axis + 3] - bbox[axis]) * 0.5;
    }
    const double margin =
        2.0 * std::hypot(halfExtent[0], halfExtent[1], halfExtent[2]) * kCapMarginRatio;
    // 法向总是沿某个坐标轴。场景坐标的原点就是模型包围盒的中心
    int normalAxis = 0;
    while (normalAxis < 2 && m_sectionPlane->normal[normalAxis] == 0.0) {
        ++normalAxis;
    }
    const int u = (normalAxis + 1) % 3;
    const int v = (normalAxis + 2) % 3;
    std::array<float, 12> vertices;
    static_assert(sizeof(vertices) == kCapRectangleBytes);
    for (int corner = 0; corner < 4; ++corner) { // 三角形带的顺序
        float* vertex = &vertices[corner * 3];
        vertex[normalAxis] = float(-m_sectionPlane->offset / m_sectionPlane->normal[normalAxis]);
        vertex[u] = float((corner & 1 ? 1.0 : -1.0) * (halfExtent[u] + margin));
        vertex[v] = float((corner & 2 ? 1.0 : -1.0) * (halfExtent[v] + margin));
    }
    updates->updateDynamicBuffer(m_capRectangle.get(), 0, kCapRectangleBytes, vertices.data());
}

ModelRenderer::SectionSide ModelRenderer::sectionSide(std::uint32_t instance) const
{
    if (!m_sectionPlane) {
        return SectionSide::Kept;
    }
    const SceneBounds& bounds = m_instanceBounds[instance];
    double lowest = m_sectionPlane->offset;
    double highest = m_sectionPlane->offset;
    for (int axis = 0; axis < 3; ++axis) {
        const double a = m_sectionPlane->normal[axis] * bounds.minimum[axis];
        const double b = m_sectionPlane->normal[axis] * bounds.maximum[axis];
        lowest += std::min(a, b);
        highest += std::max(a, b);
    }
    return highest < 0.0 ? SectionSide::Removed : lowest > 0.0 ? SectionSide::Kept : SectionSide::Crossing;
}

bool ModelRenderer::isDrawn(std::uint32_t instance) const
{
    return !isHidden(instance) && sectionSide(instance) != SectionSide::Removed;
}

bool ModelRenderer::needsOccludedHighlights() const
{
    if (m_occludedHighlightOpacity <= 0.0f || m_isMeasuring || !m_display) {
        return false;
    }
    // 画出来的零件全都选中，或者一个都没选中时，没有什么可透的
    bool hasSelected = false;
    bool hasUnselected = false;
    for (std::uint32_t instance = 0; instance < m_instanceBounds.size(); ++instance) {
        if (isDrawn(instance)) {
            (m_display->flags[instance] & InstanceSelected ? hasSelected : hasUnselected) = true;
            if (hasSelected && hasUnselected) {
                return true;
            }
        }
    }
    return false;
}

bool ModelRenderer::isSectionFacingViewer() const
{
    // 从切掉的一侧看过去才看得到截面。正交投影，从保留的一侧看时，截面一定被零件自己留下的表面挡住。
    // 透明的零件挡不住，从保留的一侧透过它看，切口是空的；为它单独画截面不值得
    const QMatrix4x4 view = m_camera.viewMatrix();
    double alongView = 0.0; // 视线方向（观察坐标系的 -Z）与保留一侧的法向的点积
    for (int axis = 0; axis < 3; ++axis) {
        alongView -= double(view(2, axis)) * m_sectionPlane->normal[axis];
    }
    return alongView > 0.0;
}

void ModelRenderer::setPartInput(QRhiCommandBuffer* cb, const PartBuffers& part) const
{
    const QRhiCommandBuffer::VertexInput inputs[] = {
        {part.vertices.get(), 0},
        {part.vertices.get(), part.normalOffset},
        {part.vertices.get(), part.colorOffset},
    };
    cb->setVertexInput(0, 3, inputs, part.indices.get(), 0, QRhiCommandBuffer::IndexUInt32);
}

void ModelRenderer::setInstance(QRhiCommandBuffer* cb, std::uint32_t instance) const
{
    const QRhiCommandBuffer::DynamicOffset offset(1, instance * m_instanceStride);
    cb->setShaderResources(m_bindings.get(), 1, &offset);
}

void ModelRenderer::drawSurfaces(QRhiCommandBuffer* cb, bool transparent) const
{
    const QSize size = renderTarget()->pixelSize();
    cb->setGraphicsPipeline(transparent ? m_transparentSurfacePipeline.get() : m_surfacePipeline.get());
    cb->setViewport(QRhiViewport(0, 0, float(size.width()), float(size.height())));
    if (transparent) {
        SetTransparentBlendConstants(cb);
    }
    for (const PartBuffers& part : m_parts) {
        setPartInput(cb, part);
        for (std::uint32_t i = 0; i < part.instanceCount; ++i) {
            const std::uint32_t instance = part.firstInstance + i;
            if (!isDrawn(instance) || isTransparent(instance) != transparent) {
                continue;
            }
            setInstance(cb, instance);
            cb->drawIndexed(part.indexCount);
        }
    }
}

void ModelRenderer::drawCaps(QRhiCommandBuffer* cb, bool transparent) const
{
    const QSize size = renderTarget()->pixelSize();
    const QRhiViewport viewport(0, 0, float(size.width()), float(size.height()));
    const QMatrix4x4 viewProjection = m_camera.projectionMatrix() * m_camera.viewMatrix();
    const QRhiCommandBuffer::VertexInput rectangle(m_capRectangle.get(), 0);
    for (const PartBuffers& part : m_parts) {
        if (!part.meshIsClosed) {
            continue; // 奇偶只对封闭的网格成立
        }
        for (std::uint32_t i = 0; i < part.instanceCount; ++i) {
            const std::uint32_t instance = part.firstInstance + i;
            if (isHidden(instance) || isTransparent(instance) != transparent
                || sectionSide(instance) != SectionSide::Crossing) {
                continue;
            }
            const QRhiScissor scissor = screenBounds(instance, viewProjection);
            if (scissor.scissor()[2] == 0 || scissor.scissor()[3] == 0) {
                continue;
            }
            // 换管线后视口、裁剪矩形、模板参考值和混合常量是否保留没有保证，每次都重设
            cb->setGraphicsPipeline(m_parityPipeline.get());
            cb->setViewport(viewport);
            setPartInput(cb, part);
            setInstance(cb, instance);
            cb->drawIndexed(part.indexCount);

            cb->setGraphicsPipeline(transparent ? m_transparentCapPipeline.get() : m_capPipeline.get());
            cb->setViewport(viewport);
            cb->setScissor(scissor);
            cb->setStencilRef(0);
            if (transparent) {
                SetTransparentBlendConstants(cb);
            }
            cb->setVertexInput(0, 1, &rectangle);
            setInstance(cb, instance);
            cb->draw(4);
        }
    }
}

void ModelRenderer::drawOccludedHighlights(QRhiCommandBuffer* cb, bool hasCaps) const
{
    const QSize size = renderTarget()->pixelSize();
    const QRhiViewport viewport(0, 0, float(size.width()), float(size.height()));
    // 先标记完全部选中的实例再染色：选中的零件互相遮挡时不染
    cb->setGraphicsPipeline(m_occludedMarkPipeline.get());
    cb->setViewport(viewport);
    cb->setStencilRef(1);
    drawSelectedInstances(cb);
    if (hasCaps) {
        markSelectedCaps(cb);
    }

    cb->setGraphicsPipeline(m_occludedTintPipeline.get());
    cb->setViewport(viewport);
    cb->setStencilRef(0);
    const float opacity = m_occludedHighlightOpacity;
    cb->setBlendConstants(QColor::fromRgbF(opacity, opacity, opacity, opacity));
    drawSelectedInstances(cb);
}

void ModelRenderer::markSelectedCaps(QRhiCommandBuffer* cb) const
{
    // 挑选实例和切换管线的写法同 drawCaps
    const QSize size = renderTarget()->pixelSize();
    const QRhiViewport viewport(0, 0, float(size.width()), float(size.height()));
    const QMatrix4x4 viewProjection = m_camera.projectionMatrix() * m_camera.viewMatrix();
    const QRhiCommandBuffer::VertexInput rectangle(m_capRectangle.get(), 0);
    for (const PartBuffers& part : m_parts) {
        if (!part.meshIsClosed) {
            continue;
        }
        for (std::uint32_t i = 0; i < part.instanceCount; ++i) {
            const std::uint32_t instance = part.firstInstance + i;
            if (!(m_display->flags[instance] & InstanceSelected) || isHidden(instance)
                || sectionSide(instance) != SectionSide::Crossing) {
                continue;
            }
            const QRhiScissor scissor = screenBounds(instance, viewProjection);
            if (scissor.scissor()[2] == 0 || scissor.scissor()[3] == 0) {
                continue;
            }
            cb->setGraphicsPipeline(m_parityPipeline.get());
            cb->setViewport(viewport);
            setPartInput(cb, part);
            setInstance(cb, instance);
            cb->drawIndexed(part.indexCount);

            cb->setGraphicsPipeline(m_occludedCapPipeline.get());
            cb->setViewport(viewport);
            cb->setScissor(scissor);
            // 标成 0x81：后面的实例把它取反成 0x7E 时仍不是 0，最高位又是 0，不会再被改；
            // 再取反回 0x81 时，深度相等，重写的还是 0x81
            cb->setStencilRef(0x81);
            cb->setVertexInput(0, 1, &rectangle);
            setInstance(cb, instance);
            cb->draw(4);
        }
    }
}

void ModelRenderer::drawSelectedInstances(QRhiCommandBuffer* cb) const
{
    for (const PartBuffers& part : m_parts) {
        bool isInputSet = false;
        for (std::uint32_t i = 0; i < part.instanceCount; ++i) {
            const std::uint32_t instance = part.firstInstance + i;
            if (!(m_display->flags[instance] & InstanceSelected) || !isDrawn(instance)) {
                continue;
            }
            if (!isInputSet) {
                setPartInput(cb, part);
                isInputSet = true;
            }
            setInstance(cb, instance);
            cb->drawIndexed(part.indexCount);
        }
    }
}

void ModelRenderer::drawFaceHighlights(QRhiCommandBuffer* cb) const
{
    const QSize size = renderTarget()->pixelSize();
    cb->setGraphicsPipeline(m_highlightPipeline.get());
    cb->setViewport(QRhiViewport(0, 0, float(size.width()), float(size.height())));
    std::uint32_t slot = std::uint32_t(m_instanceBounds.size());
    for (const FaceHighlight& highlight : m_faceHighlights) {
        const PartBuffers& part = m_parts[highlight.part];
        const MeshFaceRange& face = m_model->parts[highlight.part].mesh.faces[highlight.face];
        if (!isHidden(part.firstInstance + std::uint32_t(highlight.instance))) {
            setPartInput(cb, part);
            setInstance(cb, slot);
            cb->drawIndexed(face.triangleCount * 3, 1, face.firstTriangle * 3);
        }
        ++slot;
    }
}

QRhiScissor ModelRenderer::screenBounds(std::uint32_t instance, const QMatrix4x4& viewProjection) const
{
    // viewProjection 是 OpenGL 约定，Y 向上；QRhiScissor 的原点也在左下角
    const SceneBounds& bounds = m_instanceBounds[instance];
    const QSize size = renderTarget()->pixelSize();
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    double left = kInfinity;
    double right = -kInfinity;
    double bottom = kInfinity;
    double top = -kInfinity;
    for (int corner = 0; corner < 8; ++corner) {
        const QVector3D point = viewProjection.map(BoxCorner(bounds.minimum, bounds.maximum, corner));
        const double x = (double(point.x()) + 1.0) * 0.5 * size.width();
        const double y = (double(point.y()) + 1.0) * 0.5 * size.height();
        left = std::min(left, x);
        right = std::max(right, x);
        bottom = std::min(bottom, y);
        top = std::max(top, y);
    }
    // 先夹到渲染目标之内再转整数，放得很大时坐标可能超出 int 的范围
    const auto clampTo = [](double value, int limit) { return int(std::clamp(value, 0.0, double(limit))); };
    const int x0 = clampTo(std::floor(left - kScissorMargin), size.width());
    const int x1 = clampTo(std::ceil(right + kScissorMargin), size.width());
    const int y0 = clampTo(std::floor(bottom - kScissorMargin), size.height());
    const int y1 = clampTo(std::ceil(top + kScissorMargin), size.height());
    return QRhiScissor(x0, y0, x1 - x0, y1 - y0);
}

void ModelRenderer::releasePipelines()
{
    m_surfacePipeline.reset();
    m_parityPipeline.reset();
    m_capPipeline.reset();
    m_highlightPipeline.reset();
    m_occludedMarkPipeline.reset();
    m_occludedCapPipeline.reset();
    m_occludedTintPipeline.reset();
    m_occludedPipelinesFailed = false;
    m_transparentSurfacePipeline.reset();
    m_transparentCapPipeline.reset();
    m_transparentPipelinesFailed = false;
}

void ModelRenderer::releaseModelBuffers()
{
    m_parts.clear();
    m_instanceBounds.clear();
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
