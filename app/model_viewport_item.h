// 三维视图：持有相机，处理鼠标、滚轮和触摸，提供键盘操作要用的方法。
// 电脑端的操作方式与 SolidWorks 的默认设置一致。绘制由 ModelRenderer 在渲染线程里完成。
// 背景是透明的，由界面在它下面画。不要给它加可见的子项：存缩略图时会一起抓进去。
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <QColor>
#include <QList>
#include <QPointer>
#include <QQuickItemGrabResult>
#include <QQuickRhiItem>
#include <QSharedPointer>
#include <QString>
#include <QTimer>
#include <QVector3D>

#include "app/assembly_tree.h"
#include "app/measure_tool.h"
#include "app/part_axes.h"
#include "app/step_document.h"
#include "app/touch_gesture.h"
#include "app/viewport_camera.h"
#include "core/model_picking.h"

class ModelViewportItem : public QQuickRhiItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(StepDocument* document READ document WRITE setDocument NOTIFY documentChanged)
    // 选中、隐藏的状态从这里取，点选的结果也交给它。要与视图用同一个 document
    Q_PROPERTY(AssemblyTree* assembly READ assembly WRITE setAssembly NOTIFY assemblyChanged)
    // 测量打开时，左键单击和悬停的对象交给它，不再选零件。要与视图用同一个 document
    Q_PROPERTY(MeasureTool* measure READ measure WRITE setMeasure NOTIFY measureChanged)
    Q_PROPERTY(QColor highlightColor READ highlightColor WRITE setHighlightColor NOTIFY highlightColorChanged) // 选中零件和测量对象的颜色
    // 选中的零件被别的零件挡住的部分，透过去显出这么浓的 highlightColor；0 表示不显示（手机上不设）
    Q_PROPERTY(qreal occludedHighlightOpacity READ occludedHighlightOpacity WRITE setOccludedHighlightOpacity
                   NOTIFY occludedHighlightOpacityChanged)
    // 按文件里的颜色显示；为 false 时按零件区分，一律用调色板
    Q_PROPERTY(bool useFileColors READ useFileColors WRITE setUseFileColors NOTIFY useFileColorsChanged)
    // 手机布局用：鼠标左键当作一根手指，并且不处理悬停。触摸本身不受它影响，总是按同一套规则处理
    Q_PROPERTY(bool touchInput READ touchInput WRITE setTouchInput NOTIFY touchInputChanged)
    // 剖切：用一个垂直于坐标轴的平面切开模型。三个方向各自记住位置和是否反向，换模型时全部复原
    Q_PROPERTY(bool sectionEnabled READ sectionEnabled WRITE setSectionEnabled NOTIFY sectionChanged)
    Q_PROPERTY(SectionAxis sectionAxis READ sectionAxis WRITE setSectionAxis NOTIFY sectionChanged)
    // 剖切面在当前方向上的世界坐标。写入时夹到 [sectionMinimum, sectionMaximum]；NaN 忽略
    Q_PROPERTY(double sectionPosition READ sectionPosition WRITE setSectionPosition NOTIFY sectionChanged)
    // 不反向时保留坐标小于剖切面的一侧
    Q_PROPERTY(bool sectionFlipped READ sectionFlipped WRITE setSectionFlipped NOTIFY sectionChanged)
    // 模型包围盒在当前方向上的两端；没有模型时都是 0
    Q_PROPERTY(double sectionMinimum READ sectionMinimum NOTIFY sectionChanged)
    Q_PROPERTY(double sectionMaximum READ sectionMaximum NOTIFY sectionChanged)
    // 只选中一个零件实例、它没有隐藏也没有被剖切整个切掉时，它自身坐标系的原点和三根轴在屏幕上的样子，由界面画出来
    Q_PROPERTY(bool hasSelectionAxes READ hasSelectionAxes NOTIFY selectionAxesChanged)
    // 原点在视图里的位置（像素），可能在视图外
    Q_PROPERTY(QPointF selectionAxesOrigin READ selectionAxesOrigin NOTIFY selectionAxesChanged)
    // X、Y、Z 各一个，固定 3 个：x、y 是单位轴向在屏幕上的分量（向右、向下为正），z 是朝向观察者的分量
    Q_PROPERTY(QList<QVector3D> selectionAxesDirections READ selectionAxesDirections NOTIFY selectionAxesChanged)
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
    enum SectionAxis { SectionX, SectionY, SectionZ };
    Q_ENUM(SectionAxis)

    explicit ModelViewportItem(QQuickItem* parent = nullptr);

    StepDocument* document() const { return m_document; }
    void setDocument(StepDocument* document);
    AssemblyTree* assembly() const { return m_assembly; }
    void setAssembly(AssemblyTree* assembly);
    MeasureTool* measure() const { return m_measure; }
    void setMeasure(MeasureTool* measure);
    QColor highlightColor() const { return m_highlightColor; }
    void setHighlightColor(const QColor& color);
    qreal occludedHighlightOpacity() const { return m_occludedHighlightOpacity; }
    void setOccludedHighlightOpacity(qreal opacity); // 夹到 [0, 1]
    bool useFileColors() const { return m_useFileColors; }
    void setUseFileColors(bool use);
    bool touchInput() const { return m_touchInput; }
    void setTouchInput(bool touchInput);
    bool sectionEnabled() const { return m_sectionEnabled; }
    void setSectionEnabled(bool enabled);
    SectionAxis sectionAxis() const { return m_sectionAxis; }
    void setSectionAxis(SectionAxis axis);
    double sectionPosition() const { return m_sectionPositions[m_sectionAxis]; }
    void setSectionPosition(double position);
    bool sectionFlipped() const { return m_sectionFlips[m_sectionAxis]; }
    void setSectionFlipped(bool flipped);
    double sectionMinimum() const { return m_model ? m_model->bbox[m_sectionAxis] : 0.0; }
    double sectionMaximum() const { return m_model ? m_model->bbox[m_sectionAxis + 3] : 0.0; }
    bool hasSelectionAxes() const { return m_selectionAxes.has_value(); }
    QPointF selectionAxesOrigin() const { return m_selectionAxesOrigin; }
    QList<QVector3D> selectionAxesDirections() const { return m_selectionAxesDirections; }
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
    bool isMeasuring() const { return m_measure && m_measure->active(); }
    std::vector<FaceHighlight> faceHighlights() const
    {
        return m_measure ? m_measure->faceHighlights(m_model) : std::vector<FaceHighlight>();
    }
    // 实际使用的剖切面，世界坐标；剖切关着或没有模型时为空。绘制和点选都用它，不要再加偏移：
    // 它比 sectionPosition 向保留的一侧挪了一点，与显示位置重合的平面因此一律算被切掉，不会出斑点
    std::optional<ClipPlane> sectionPlane() const;
    // 场景坐标 = 世界坐标 - 场景原点。原点取模型中心，远离世界原点的模型转成 float 后仍有足够精度
    const std::array<double, 3>& sceneOrigin() const { return m_sceneOrigin; }

signals:
    void documentChanged();
    void assemblyChanged();
    void measureChanged();
    void highlightColorChanged();
    void occludedHighlightOpacityChanged();
    void useFileColorsChanged();
    void touchInputChanged();
    void sectionChanged();
    void selectionAxesChanged();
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
    void mouseUngrabEvent() override;
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void touchEvent(QTouchEvent* event) override;
    void touchUngrabEvent() override;

private:
    void showDocumentModel();
    void showCamera(); // m_camera 或模型变化后调用：重画，并把相机交给 m_measure
    void updateSelectionAxes();  // 选中、隐藏、剖切或模型变化后重新决定画谁的坐标系
    void projectSelectionAxes(); // 按当前相机算出屏幕上的原点和方向并通知
    void scheduleHoverUpdate(); // 光标下的对象可能变了；没有在测量时什么也不做
    void updateHover();
    void setCursorInView(bool isInside);
    enum class PickGroup { Hidden, Opaque, Transparent, Visible }; // Visible 是 Opaque 和 Transparent 合在一起
    // 屏幕上这一点最近的零件实例，只在这一组里找
    std::optional<PickHit> pickInGroup(const QPointF& position, PickGroup group) const;
    // 同上，只在隐藏的或只在可见的里找。可见的里穿过透明的选后面不透明的，没有不透明的才选透明的
    std::optional<PickHit> pickAt(const QPointF& position, bool amongHidden) const;
    // 屏幕上这一点的测量对象，只在可见的里找，同样穿过透明的。snapScale 是吸附到顶点和边的距离的倍数
    std::optional<EntityHit> pickEntityAt(const QPointF& position, double snapScale = 1.0) const;
    ViewRay worldRayThrough(const QPointF& position) const;
    // 点选的候选条件：只要这一组的。没有模型、装配树还没跟上、或者要透明的而一个都没有时为空
    std::function<bool(std::size_t part, std::size_t instance)> pickCandidates(PickGroup group) const;

    // 触摸，以及 touchInput 时当作手指的鼠标左键
    void updateGesture(const std::vector<TouchPoint>& points);
    void updateMouseFinger(const QPointF& position);
    void cancelMouseFinger(); // 左键没有当作手指按着时什么也不做
    void applyTouchStep(const TouchStep& step);
    void tapAt(const QPointF& position);
    void selectByLongPress(); // m_longPressTimer 到点

    QPointer<StepDocument> m_document;
    std::shared_ptr<const LoadedModel> m_model;
    std::array<double, 3> m_sceneOrigin = {};
    ViewportCamera m_camera;
    QString m_renderError;
    QList<QSharedPointer<QQuickItemGrabResult>> m_pendingGrabs; // 还没抓完的，抓完之前不能销毁

    QPointer<AssemblyTree> m_assembly;
    QPointer<MeasureTool> m_measure;
    QTimer m_hoverTimer; // 间隔为 0：一轮事件里的多次变化合并成一次点选
    QColor m_highlightColor;
    qreal m_occludedHighlightOpacity = 0.0;
    bool m_useFileColors = true;

    bool m_sectionEnabled = false;
    SectionAxis m_sectionAxis = SectionX;
    std::array<double, 3> m_sectionPositions = {}; // 按 SectionAxis 取
    std::array<bool, 3> m_sectionFlips = {};

    std::optional<PartAxes> m_selectionAxes; // 世界坐标；为空时不画
    QPointF m_selectionAxesOrigin;
    QList<QVector3D> m_selectionAxesDirections = QList<QVector3D>(3);

    QPointF m_cursorPosition;
    bool m_cursorInView = false;
    QPointF m_pressPosition;
    Qt::MouseButton m_clickButton = Qt::NoButton; // 按下后可能构成单击的键
    QPointF m_lastMousePosition; // 中键拖动的上一个位置

    bool m_touchInput = false;
    TouchGesture m_gesture;
    QPointF m_touchPressPosition; // 可能是点一下或长按的那次按压，按下的位置
    QTimer m_longPressTimer;
    bool m_isMouseFingerDown = false; // 左键正当作手指按着；手势被取消后，左键还按着也是 false
};
