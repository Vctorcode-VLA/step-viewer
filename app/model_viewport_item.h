// 三维视图：持有相机，处理鼠标、滚轮和触摸，提供键盘操作要用的方法。
// 电脑端的操作方式与 SolidWorks 的默认设置一致。绘制由 ModelRenderer 在渲染线程里完成。
// 背景是透明的，由界面在它下面画。不要给它加可见的子项：存缩略图时会一起抓进去。
#pragma once

#include <array>
#include <memory>
#include <optional>

#include <QColor>
#include <QList>
#include <QPointer>
#include <QQuickItemGrabResult>
#include <QQuickRhiItem>
#include <QSharedPointer>
#include <QString>

#include "app/assembly_tree.h"
#include "app/step_document.h"
#include "app/viewport_camera.h"
#include "core/model_picking.h"

class ModelViewportItem : public QQuickRhiItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(StepDocument* document READ document WRITE setDocument NOTIFY documentChanged)
    // 选中、隐藏的状态从这里取，点选的结果也交给它。要与视图用同一个 document
    Q_PROPERTY(AssemblyTree* assembly READ assembly WRITE setAssembly NOTIFY assemblyChanged)
    Q_PROPERTY(QColor highlightColor READ highlightColor WRITE setHighlightColor NOTIFY highlightColorChanged) // 选中零件的颜色
    // 按文件里的颜色显示；为 false 时按零件区分，一律用调色板
    Q_PROPERTY(bool useFileColors READ useFileColors WRITE setUseFileColors NOTIFY useFileColorsChanged)
    Q_PROPERTY(bool cursorInView READ cursorInView NOTIFY cursorInViewChanged)
    Q_PROPERTY(QString renderError READ renderError NOTIFY renderErrorChanged)

public:
    // 与 StandardView 一一对应，供 QML 使用
    enum ViewDirection {
        FrontView = int(StandardView::Front),
        BackView = int(StandardView::Back),
        LeftView = int(StandardView::Left),
        RightView = int(StandardView::Right),
        TopView = int(StandardView::Top),
        BottomView = int(StandardView::Bottom),
        IsometricView = int(StandardView::Isometric),
    };
    Q_ENUM(ViewDirection)

    explicit ModelViewportItem(QQuickItem* parent = nullptr);

    StepDocument* document() const { return m_document; }
    void setDocument(StepDocument* document);
    AssemblyTree* assembly() const { return m_assembly; }
    void setAssembly(AssemblyTree* assembly);
    QColor highlightColor() const { return m_highlightColor; }
    void setHighlightColor(const QColor& color);
    bool useFileColors() const { return m_useFileColors; }
    void setUseFileColors(bool use);
    bool cursorInView() const { return m_cursorInView; }
    QString renderError() const { return m_renderError; } // 图形设备不能显示时的原因，正常时为空
    void setRenderError(const QString& error);

    Q_INVOKABLE void fitToView();
    Q_INVOKABLE void showStandardView(ViewDirection direction); // 切换朝向并适合窗口
    // 以下是键盘的一步，正值表示：模型正面向右转、向上转、逆时针滚转
    Q_INVOKABLE void turnView(qreal rightDegrees, qreal upDegrees, qreal rollDegrees);
    Q_INVOKABLE void panViewByStep(int right, int up); // 模型在屏幕上移动的方向和步数
    Q_INVOKABLE void zoomViewByStep(int steps); // 正数放大，以视图中心为不动点

    Q_INVOKABLE void hideUnderCursor(); // 隐藏光标下可见的零件实例，光标不在视图内或没有命中时忽略
    Q_INVOKABLE void showUnderCursor(); // 只在已隐藏的里找，显示命中的那个
    Q_INVOKABLE void zoomToSelection(); // 算选中且可见的实例充满视图，朝向不变；没有时忽略

    // 把当前画面裁到模型大小，缩小后存成透明背景的 PNG，存好后发 thumbnailSaved()。
    // 要等下一帧才能抓到；期间模型换了、抓不到或存不下时什么也不存，也不发信号
    Q_INVOKABLE void saveThumbnail(const QString& pngFile);

    // 以下供 ModelRenderer 在 synchronize() 里读取，那时界面线程是停住的
    const ViewportCamera& camera() const { return m_camera; }
    std::shared_ptr<const LoadedModel> model() const { return m_model; }
    std::shared_ptr<const InstanceDisplay> instanceDisplay() const
    {
        return m_assembly ? m_assembly->display() : nullptr;
    }
    // 场景坐标 = 世界坐标 - 场景原点。原点取模型中心，远离世界原点的模型转成 float 后仍有足够精度
    const std::array<double, 3>& sceneOrigin() const { return m_sceneOrigin; }

signals:
    void documentChanged();
    void assemblyChanged();
    void highlightColorChanged();
    void useFileColorsChanged();
    void cursorInViewChanged();
    void renderErrorChanged();
    // 右键单击。node 是光标下可见的零件实例的节点，点在空白处时为 -1。没有模型时不发
    void contextMenuRequested(const QPointF& position, int node);
    // 新模型第一次画出来。图形设备重建后同一个模型会再发一次
    void modelDisplayed();
    void thumbnailSaved(const QString& pngFile);

protected:
    QQuickRhiItemRenderer* createRenderer() override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void touchEvent(QTouchEvent* event) override;
    void touchUngrabEvent() override;

private:
    void showDocumentModel();
    void setCursorInView(bool isInside);
    // 屏幕上这一点最近的零件实例，只在隐藏的或只在可见的里找
    std::optional<PickHit> pickAt(const QPointF& position, bool amongHidden) const;

    QPointer<StepDocument> m_document;
    std::shared_ptr<const LoadedModel> m_model;
    std::array<double, 3> m_sceneOrigin = {};
    ViewportCamera m_camera;
    QString m_renderError;
    QList<QSharedPointer<QQuickItemGrabResult>> m_pendingGrabs; // 还没抓完的，抓完之前不能销毁

    QPointer<AssemblyTree> m_assembly;
    QColor m_highlightColor;
    bool m_useFileColors = true;

    QPointF m_cursorPosition;
    bool m_cursorInView = false;
    QPointF m_pressPosition;
    Qt::MouseButton m_clickButton = Qt::NoButton; // 按下后可能构成单击的键
    QPointF m_lastMousePosition; // 中键拖动的上一个位置
    // 上一个触摸事件里参与操作的手指（最多两根）；手指增减时重新取基准，避免画面跳动
    std::array<int, 2> m_touchIds = {-1, -1};
    std::array<QPointF, 2> m_touchPositions;
    // 双指操作后先抬起一根手指时，剩下的那根不应变成旋转，要等全部抬起
    bool m_touchRotationBlocked = false;
};
