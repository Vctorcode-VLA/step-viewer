// 三维视图的绘制部分，在渲染线程里运行。界面数据只在 synchronize() 里取。
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <QColor>
#include <QPointer>
#include <QQuickRhiItem>
#include <QString>
#include <rhi/qrhi.h>

#include "app/assembly_state.h"
#include "app/model_viewport_item.h"
#include "app/viewport_camera.h"
#include "core/model_loader.h"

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
    };

    std::unique_ptr<QRhiBuffer> createBuffer(QRhiBuffer::Type type, QRhiBuffer::UsageFlags usage,
                                             std::size_t size);
    // 以下两个失败时返回 false，原因由 reportError 记录
    bool uploadModel(QRhiResourceUpdateBatch* updates);
    bool createPipeline();
    void writeInstances(QRhiResourceUpdateBatch* updates); // 整个重写 m_instanceBuffer
    bool isHidden(std::uint32_t instance) const;
    void releaseModelBuffers();
    void reportError(const QString& error) const; // 空字符串表示恢复正常
    void reportModelDisplayed() const;

    QRhi* m_rhi = nullptr;
    int m_sampleCount = 0;

    QPointer<ModelViewportItem> m_viewport; // 渲染线程里不能解引用
    ViewportCamera m_camera;
    std::shared_ptr<const LoadedModel> m_model; // 图形设备重建后要用它重新上传
    std::array<double, 3> m_sceneOrigin = {};
    bool m_modelNeedsUpload = false;
    std::shared_ptr<const InstanceDisplay> m_display; // 只存 m_model 的；为空时全部可见、没有选中
    QColor m_highlightColor;
    bool m_useFileColors = true;
    bool m_instancesNeedWrite = false;

    std::vector<PartBuffers> m_parts;
    std::unique_ptr<QRhiBuffer> m_cameraBuffer;
    std::unique_ptr<QRhiBuffer> m_instanceBuffer;
    std::uint32_t m_instanceStride = 0;
    std::unique_ptr<QRhiShaderResourceBindings> m_bindings;
    std::unique_ptr<QRhiGraphicsPipeline> m_pipeline;
};
