// 三维视图的绘制部分，在渲染线程里运行。界面数据只在 synchronize() 里取。
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <QColor>
#include <QPointer>
#include <QQuickRhiItem>
#include <QString>
#include <rhi/qrhi.h>

#include "app/assembly_state.h"
#include "app/measure_tool.h"
#include "app/model_viewport_item.h"
#include "app/viewport_camera.h"
#include "core/model_loader.h"
#include "core/model_picking.h"

class ModelRenderer : public QQuickRhiItemRenderer {
protected:
    void initialize(QRhiCommandBuffer* cb) override;
    void synchronize(QQuickRhiItem* item) override;
    void render(QRhiCommandBuffer* cb) override;

private:
    struct PartBuffers {
        std::unique_ptr<QRhiBuffer> vertices; // 依次是全部位置、全部法向、全部面色
        std::unique_ptr<QRhiBuffer> indices;
        std::uint32_t normalOffset = 0;
        std::uint32_t colorOffset = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t firstInstance = 0;
        std::uint32_t instanceCount = 0;
        ColorBytes dominantFaceColor = {}; // DominantFaceColor() 的结果
        bool meshIsClosed = false;
    };
    struct SceneBounds { // 场景坐标，已经外扩了一点
        std::array<float, 3> minimum = {};
        std::array<float, 3> maximum = {};
    };
    enum class SectionSide { Kept, Crossing, Removed };

    std::unique_ptr<QRhiBuffer> createBuffer(QRhiBuffer::Type type, QRhiBuffer::UsageFlags usage,
                                             std::size_t size);
    // 以下两个失败时返回 false，原因由 reportError 记录
    bool uploadModel(QRhiResourceUpdateBatch* updates);
    bool createPipelines();
    bool createOccludedHighlightPipelines(); // 失败时返回 false，模型照常显示，不报错
    bool createTransparentPipelines(); // 同上。失败后 isTransparent() 恒为 false，透明的零件当作不透明画
    std::unique_ptr<QRhiGraphicsPipeline> createCapPipeline() const; // 不透明的截面；调用者可以改了设置再 create()
    std::unique_ptr<QRhiGraphicsPipeline> createPipeline(const QString& vertexShader,
                                                         const QString& fragmentShader,
                                                         const QRhiVertexInputLayout& layout) const;
    void writeInstances(QRhiResourceUpdateBatch* updates); // 整个重写 m_instanceBuffer，末尾的高亮槽位清零
    void writeFaceHighlights(QRhiResourceUpdateBatch* updates) const; // 写 m_instanceBuffer 末尾的槽位
    void writeCapRectangle(QRhiResourceUpdateBatch* updates) const; // 剖切打开时才能调用
    SceneBounds makeSceneBounds(const std::array<double, 6>& bbox,
                                const std::array<double, 12>& toWorld) const;
    bool isHidden(std::uint32_t instance) const;
    bool isTransparent(std::uint32_t instance) const; // 要按透明画
    SectionSide sectionSide(std::uint32_t instance) const;
    bool isDrawn(std::uint32_t instance) const; // 没有隐藏，也没有整个被切掉
    bool needsOccludedHighlights() const;
    bool isSectionFacingViewer() const;
    void setPartInput(QRhiCommandBuffer* cb, const PartBuffers& part) const;
    void setInstance(QRhiCommandBuffer* cb, std::uint32_t instance) const;
    // 以下两个只画不透明的或只画透明的实例。透明的要在不透明的表面和截面都画完之后画
    void drawSurfaces(QRhiCommandBuffer* cb, bool transparent) const;
    void drawCaps(QRhiCommandBuffer* cb, bool transparent) const; // 每个被切开的实例的截面
    // 选中的实例被别的零件挡住的部分染一层淡的强调色。要在表面和截面都画完、模板全为 0 时调用，之后模板不再是 0。
    // hasCaps 表示这一帧画了截面：选中的实例自己看得见的截面也不染
    void drawOccludedHighlights(QRhiCommandBuffer* cb, bool hasCaps) const;
    void markSelectedCaps(QRhiCommandBuffer* cb) const; // 选中的实例看得见的截面，模板标成非 0
    void drawSelectedInstances(QRhiCommandBuffer* cb) const; // 用当前的管线
    void drawFaceHighlights(QRhiCommandBuffer* cb) const;
    // 实例在屏幕上的范围，四周多留一点；完全在视图外时宽或高为 0
    QRhiScissor screenBounds(std::uint32_t instance, const QMatrix4x4& viewProjection) const;
    void releaseModelBuffers();
    void releasePipelines();
    void reportError(const QString& error) const; // 空字符串表示恢复正常
    void reportModelDisplayed() const;

    QRhi* m_rhi = nullptr;
    int m_sampleCount = 0;

    QPointer<ModelViewportItem> m_viewport; // 渲染线程里不能解引用
    ViewportCamera m_camera;
    std::shared_ptr<const LoadedModel> m_model; // 图形设备重建后要用它重新上传
    std::array<double, 3> m_sceneOrigin = {};
    bool m_modelNeedsUpload = false;
    std::shared_ptr<const InstanceDisplay> m_display; // 只存 m_model 的；为空时全部可见、没有选中、都不透明
    bool m_hasTransparent = false; // m_display 里有透明的实例
    QColor m_highlightColor;
    bool m_useFileColors = true;
    bool m_isMeasuring = false; // 测量时不画选中零件的高亮
    float m_occludedHighlightOpacity = 0.0f; // 0 表示不画被挡住的部分
    std::vector<FaceHighlight> m_faceHighlights; // 只存 m_model 的，最多 kMaxFaceHighlights 个
    bool m_instancesNeedWrite = false;
    bool m_highlightsNeedWrite = false;
    std::optional<ClipPlane> m_sectionPlane; // 场景坐标；剖切关着时为空

    std::vector<PartBuffers> m_parts;
    std::vector<SceneBounds> m_instanceBounds; // 与 InstanceDisplay::flags 同序
    std::unique_ptr<QRhiBuffer> m_cameraBuffer;
    std::unique_ptr<QRhiBuffer> m_instanceBuffer; // 全部实例，之后是 kMaxFaceHighlights 个面高亮的槽位
    std::uint32_t m_instanceStride = 0;
    std::unique_ptr<QRhiShaderResourceBindings> m_bindings;
    std::unique_ptr<QRhiBuffer> m_capRectangle; // 剖切面上的矩形，4 个顶点，场景坐标
    // 四条一起创建、一起作废
    std::unique_ptr<QRhiGraphicsPipeline> m_surfacePipeline;
    std::unique_ptr<QRhiGraphicsPipeline> m_parityPipeline; // 只写模板：视线穿过表面的次数是奇数还是偶数
    std::unique_ptr<QRhiGraphicsPipeline> m_capPipeline;    // 在模板不为 0 的地方画截面，并把模板清回 0
    std::unique_ptr<QRhiGraphicsPipeline> m_highlightPipeline; // 在已画好的表面上重画要变色的面
    // 这三条第一次用到时才创建，与上面四条一起作废
    std::unique_ptr<QRhiGraphicsPipeline> m_occludedMarkPipeline; // 只写模板：选中的实例自己看得见的地方记 1
    std::unique_ptr<QRhiGraphicsPipeline> m_occludedCapPipeline; // 只写模板：选中的实例看得见的截面记 0x81
    std::unique_ptr<QRhiGraphicsPipeline> m_occludedTintPipeline; // 在模板为 0 的地方染色，每个像素只染一次
    bool m_occludedPipelinesFailed = false; // 创建失败过，不再每帧重试
    // 这两条第一次出现透明的零件时才创建，也与最上面四条一起作废
    std::unique_ptr<QRhiGraphicsPipeline> m_transparentSurfacePipeline;
    std::unique_ptr<QRhiGraphicsPipeline> m_transparentCapPipeline; // 用法同 m_capPipeline，也把模板清回 0
    bool m_transparentPipelinesFailed = false;
};
