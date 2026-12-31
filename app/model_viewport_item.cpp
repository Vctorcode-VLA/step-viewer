#include "app/model_viewport_item.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include <QGuiApplication>
#include <QHoverEvent>
#include <QImage>
#include <QLineF>
#include <QMouseEvent>
#include <QSaveFile>
#include <QStyleHints>
#include <QTouchEvent>
#include <QWheelEvent>

#include "app/model_renderer.h"

namespace {

constexpr float kZoomPerStep = 1.2f; // 滚轮一格或按一次键
constexpr float kWheelStep = 120.0f; // 普通滚轮一格的 angleDelta
constexpr float kDragPixelsPerDoubling = 150.0f; // Shift + 中键拖动这么远，放大或缩小一倍
constexpr qreal kPanStepRatio = 0.1; // 键盘平移一步占视图短边的比例
constexpr double kSectionOffsetRatio = 1e-5; // 剖切面的偏移占模型包围盒对角线一半的比例
constexpr double kVertexSnapPixels = 8.0; // 测量时光标离顶点、离边这么近就取它，否则取面
constexpr double kEdgeSnapPixels = 6.0;
constexpr double kTouchSnapScale = 2.0; // 手指比光标粗，吸附的距离放大这么多
constexpr int kMouseFingerId = -1; // 左键当作手指时的 id，与触摸点的 id（不为负）不会相同
constexpr QSize kMaxThumbnailSize(640, 400);
constexpr double kThumbnailMarginRatio = 0.04; // 模型四周留的边，占它长边的比例

// 不透明像素的包围盒，全透明时为空。图片格式要是 ARGB32_Premultiplied
QRect OpaqueBounds(const QImage& image)
{
    int left = image.width();
    int right = -1;
    int top = image.height();
    int bottom = -1;
    for (int y = 0; y < image.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(line[x]) != 0) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = y;
            }
        }
    }
    return right < 0 ? QRect() : QRect(QPoint(left, top), QPoint(right, bottom));
}

bool WriteThumbnail(const QImage& grabbed, const QString& pngFile)
{
    const QImage image = grabbed.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QRect bounds = OpaqueBounds(image);
    if (bounds.isEmpty()) {
        return false;
    }
    const int margin = int(std::ceil(std::max(bounds.width(), bounds.height()) * kThumbnailMarginRatio));
    QImage thumbnail = image.copy(bounds.adjusted(-margin, -margin, margin, margin)); // 超出的部分是透明的
    if (thumbnail.width() > kMaxThumbnailSize.width() || thumbnail.height() > kMaxThumbnailSize.height()) {
        thumbnail = thumbnail.scaled(kMaxThumbnailSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    thumbnail.setDevicePixelRatio(1.0);
    QSaveFile file(pngFile);
    return file.open(QIODevice::WriteOnly) && thumbnail.save(&file, "PNG") && file.commit();
}

} // namespace

ModelViewportItem::ModelViewportItem(QQuickItem* parent) : QQuickRhiItem(parent)
{
    setSampleCount(4);
    setAlphaBlending(true); // 背景透明，见 ModelRenderer
    // 中键操作视图，左键选择，右键开菜单
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setAcceptTouchEvents(true);
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(0);
    connect(&m_hoverTimer, &QTimer::timeout, this, &ModelViewportItem::updateHover);
    m_longPressTimer.setSingleShot(true);
    connect(&m_longPressTimer, &QTimer::timeout, this, &ModelViewportItem::selectByLongPress);
    connect(this, &ModelViewportItem::sectionChanged, this, &ModelViewportItem::scheduleHoverUpdate);
    // 换模型时 showDocumentModel() 也发 sectionChanged
    connect(this, &ModelViewportItem::sectionChanged, this, &ModelViewportItem::updateSelectionAxes);
}

void ModelViewportItem::setDocument(StepDocument* document)
{
    if (m_document == document) {
        return;
    }
    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
    }
    m_document = document;
    if (m_document) {
        connect(m_document, &StepDocument::modelChanged, this, &ModelViewportItem::showDocumentModel);
    }
    showDocumentModel();
    emit documentChanged();
}

void ModelViewportItem::setAssembly(AssemblyTree* assembly)
{
    if (m_assembly == assembly) {
        return;
    }
    if (m_assembly) {
        disconnect(m_assembly, nullptr, this, nullptr);
    }
    m_assembly = assembly;
    if (m_assembly) {
        connect(m_assembly, &AssemblyTree::displayChanged, this, &ModelViewportItem::update);
        connect(m_assembly, &AssemblyTree::displayChanged, this, &ModelViewportItem::scheduleHoverUpdate);
        // 不能只听 displayChanged：先选零件、再选只含它一个零件的子装配时，实例的标志不变，坐标系却应当消失
        connect(m_assembly, &AssemblyTree::stateChanged, this, &ModelViewportItem::updateSelectionAxes);
    }
    update();
    updateSelectionAxes();
    emit assemblyChanged();
}

void ModelViewportItem::setMeasure(MeasureTool* measure)
{
    if (m_measure == measure) {
        return;
    }
    if (m_measure) {
        disconnect(m_measure, nullptr, this, nullptr);
    }
    m_measure = measure;
    if (m_measure) {
        connect(m_measure, &MeasureTool::activeChanged, this, &ModelViewportItem::update);
        connect(m_measure, &MeasureTool::activeChanged, this, &ModelViewportItem::scheduleHoverUpdate);
        connect(m_measure, &MeasureTool::faceHighlightsChanged, this, &ModelViewportItem::update);
    }
    showCamera();
    emit measureChanged();
}

void ModelViewportItem::setHighlightColor(const QColor& color)
{
    if (m_highlightColor != color) {
        m_highlightColor = color;
        update();
        emit highlightColorChanged();
    }
}

void ModelViewportItem::setOccludedHighlightOpacity(qreal opacity)
{
    opacity = qBound(0.0, opacity, 1.0);
    if (m_occludedHighlightOpacity != opacity) {
        m_occludedHighlightOpacity = opacity;
        update();
        emit occludedHighlightOpacityChanged();
    }
}

void ModelViewportItem::setUseFileColors(bool use)
{
    if (m_useFileColors != use) {
        m_useFileColors = use;
        update();
        emit useFileColorsChanged();
    }
}

void ModelViewportItem::setTouchInput(bool touchInput)
{
    if (m_touchInput != touchInput) {
        cancelMouseFinger();
        m_touchInput = touchInput;
        scheduleHoverUpdate();
        emit touchInputChanged();
    }
}

void ModelViewportItem::setSectionEnabled(bool enabled)
{
    if (m_sectionEnabled != enabled) {
        m_sectionEnabled = enabled;
        update();
        emit sectionChanged();
    }
}

void ModelViewportItem::setSectionAxis(SectionAxis axis)
{
    if (m_sectionAxis != axis && axis >= SectionX && axis <= SectionZ) { // QML 可以传任意整数
        m_sectionAxis = axis;
        update();
        emit sectionChanged();
    }
}

void ModelViewportItem::setSectionPosition(double position)
{
    if (std::isnan(position)) {
        return;
    }
    const double clamped = std::clamp(position, sectionMinimum(), sectionMaximum());
    if (m_sectionPositions[m_sectionAxis] != clamped) {
        m_sectionPositions[m_sectionAxis] = clamped;
        update();
        emit sectionChanged();
    }
}

void ModelViewportItem::setSectionFlipped(bool flipped)
{
    if (m_sectionFlips[m_sectionAxis] != flipped) {
        m_sectionFlips[m_sectionAxis] = flipped;
        update();
        emit sectionChanged();
    }
}

std::optional<ClipPlane> ModelViewportItem::sectionPlane() const
{
    if (!m_sectionEnabled || !m_model) {
        return std::nullopt;
    }
    const std::array<double, 6>& bbox = m_model->bbox;
    const double halfDiagonal = 0.5 * std::hypot(bbox[3] - bbox[0], bbox[4] - bbox[1], bbox[5] - bbox[2]);
    const double direction = sectionFlipped() ? 1.0 : -1.0;
    ClipPlane plane;
    plane.normal[m_sectionAxis] = direction;
    plane.offset = -direction * sectionPosition() - kSectionOffsetRatio * halfDiagonal;
    return plane;
}

void ModelViewportItem::setRenderError(const QString& error)
{
    if (m_renderError != error) {
        m_renderError = error;
        emit renderErrorChanged();
    }
}

void ModelViewportItem::fitToView()
{
    m_camera.fitToView();
    showCamera();
}

void ModelViewportItem::showStandardView(ViewDirection direction)
{
    m_camera.setStandardView(StandardView(direction));
    fitToView();
}

void ModelViewportItem::turnView(qreal rightDegrees, qreal upDegrees, qreal rollDegrees)
{
    m_camera.rotateAroundScreenAxis(QVector3D(0.0f, 1.0f, 0.0f), float(rightDegrees));
    m_camera.rotateAroundScreenAxis(QVector3D(-1.0f, 0.0f, 0.0f), float(upDegrees));
    m_camera.rotateAroundScreenAxis(QVector3D(0.0f, 0.0f, 1.0f), float(rollDegrees));
    showCamera();
}

void ModelViewportItem::panViewByStep(int right, int up)
{
    const qreal step = kPanStepRatio * std::min(width(), height());
    m_camera.pan(QPointF(right * step, -up * step));
    showCamera();
}

void ModelViewportItem::zoomViewByStep(int steps)
{
    m_camera.zoomAt(m_camera.viewportCenter(), std::pow(kZoomPerStep, float(steps)));
    showCamera();
}

void ModelViewportItem::hideUnderCursor()
{
    if (!m_cursorInView) {
        return;
    }
    if (const std::optional<PickHit> hit = pickAt(m_cursorPosition, false)) {
        m_assembly->setInstanceHidden(hit->part, hit->instance, true);
    }
}

void ModelViewportItem::showUnderCursor()
{
    if (!m_cursorInView) {
        return;
    }
    if (const std::optional<PickHit> hit = pickAt(m_cursorPosition, true)) {
        m_assembly->setInstanceHidden(hit->part, hit->instance, false);
    }
}

void ModelViewportItem::zoomToSelection()
{
    const std::shared_ptr<const InstanceDisplay> display = instanceDisplay();
    if (!m_model || !display || display->model != m_model) {
        return;
    }
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    std::array<double, 3> minimum = {kInfinity, kInfinity, kInfinity};
    std::array<double, 3> maximum = {-kInfinity, -kInfinity, -kInfinity};
    std::size_t index = 0;
    for (const ModelPart& part : m_model->parts) {
        const std::array<double, 6>& b = part.bbox;
        for (const std::array<double, 12>& m : part.instances) {
            // 没有选中，或者选中但隐藏
            if ((display->flags[index++] & (InstanceHidden | InstanceSelected)) != InstanceSelected) {
                continue;
            }
            for (int corner = 0; corner < 8; ++corner) {
                const double x = b[corner & 1 ? 3 : 0];
                const double y = b[corner & 2 ? 4 : 1];
                const double z = b[corner & 4 ? 5 : 2];
                for (int axis = 0; axis < 3; ++axis) {
                    const double* row = &m[axis * 4];
                    const double value =
                        row[0] * x + row[1] * y + row[2] * z + row[3] - m_sceneOrigin[axis];
                    minimum[axis] = std::min(minimum[axis], value);
                    maximum[axis] = std::max(maximum[axis], value);
                }
            }
        }
    }
    if (minimum[0] > maximum[0]) {
        return;
    }
    m_camera.fitToBounds(QVector3D(float(minimum[0]), float(minimum[1]), float(minimum[2])),
                         QVector3D(float(maximum[0]), float(maximum[1]), float(maximum[2])));
    showCamera();
}

void ModelViewportItem::saveThumbnail(const QString& pngFile)
{
    if (!m_model) {
        return;
    }
    const QSharedPointer<QQuickItemGrabResult> grab = grabToImage();
    if (!grab) {
        return; // 没有窗口，或者大小是 0
    }
    m_pendingGrabs.append(grab);
    // 排队处理，这样在处理函数里销毁 grab 时它已经不在发信号
    connect(
        grab.get(), &QQuickItemGrabResult::ready, this,
        [this, pngFile, result = grab.get(), grabbedModel = std::weak_ptr<const LoadedModel>(m_model)] {
            const QImage image = result->image();
            m_pendingGrabs.removeIf([result](const auto& pending) { return pending.get() == result; });
            // 窗口最小化时可能很久才抓到，那时的画面可能已经是别的模型
            const std::shared_ptr<const LoadedModel> model = grabbedModel.lock();
            if (model && model == m_model && WriteThumbnail(image, pngFile)) {
                emit thumbnailSaved(pngFile);
            }
        },
        Qt::QueuedConnection);
}

void ModelViewportItem::showDocumentModel()
{
    m_model = m_document ? m_document->model() : nullptr;
    m_sectionEnabled = false;
    m_sectionAxis = SectionX;
    m_sectionPositions = {};
    m_sectionFlips = {};
    if (m_model) {
        const std::array<double, 6>& bbox = m_model->bbox;
        for (int axis = 0; axis < 3; ++axis) {
            m_sceneOrigin[axis] = (bbox[axis] + bbox[axis + 3]) * 0.5;
        }
        m_sectionPositions = m_sceneOrigin; // 包围盒的中间
        const QVector3D halfExtent(float((bbox[3] - bbox[0]) * 0.5), float((bbox[4] - bbox[1]) * 0.5),
                                   float((bbox[5] - bbox[2]) * 0.5));
        m_camera.setSceneBounds(-halfExtent, halfExtent);
        m_camera.setStandardView(StandardView::Isometric);
        m_camera.fitToView();
    }
    showCamera();
    emit sectionChanged();
}

QQuickRhiItemRenderer* ModelViewportItem::createRenderer()
{
    return new ModelRenderer;
}

void ModelViewportItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QQuickRhiItem::geometryChange(newGeometry, oldGeometry);
    m_camera.setViewportSize(newGeometry.size());
    showCamera();
}

void ModelViewportItem::showCamera()
{
    update();
    if (m_measure) {
        m_measure->setView(m_model, m_camera, m_sceneOrigin);
    }
    if (m_selectionAxes) {
        projectSelectionAxes();
    }
    scheduleHoverUpdate();
}

void ModelViewportItem::updateSelectionAxes()
{
    const bool hadAxes = m_selectionAxes.has_value();
    m_selectionAxes.reset();
    const std::shared_ptr<const InstanceDisplay> display = instanceDisplay();
    // 换模型时装配树可能还没跟上，这时它的序号不能用来取 m_model
    if (m_model && display && display->model == m_model) {
        if (const auto selected = m_assembly->onlySelectedInstance()) {
            const ModelPart& part = m_model->parts[selected->part];
            const std::array<double, 12>& m = part.instances[selected->instance];
            bool isCutAway = false;
            if (const std::optional<ClipPlane> clip = sectionPlane()) {
                isCutAway = true; // 包围盒的 8 个角点全在切掉的一侧
                for (int corner = 0; corner < 8 && isCutAway; ++corner) {
                    const double x = part.bbox[corner & 1 ? 3 : 0];
                    const double y = part.bbox[corner & 2 ? 4 : 1];
                    const double z = part.bbox[corner & 4 ? 5 : 2];
                    double side = clip->offset;
                    for (int axis = 0; axis < 3; ++axis) {
                        const double* row = &m[axis * 4];
                        side += clip->normal[axis] * (row[0] * x + row[1] * y + row[2] * z + row[3]);
                    }
                    isCutAway = side < 0.0;
                }
            }
            if (!isCutAway) {
                m_selectionAxes = PartAxesOf(m);
            }
        }
    }
    if (m_selectionAxes) {
        projectSelectionAxes();
    } else if (hadAxes) {
        emit selectionAxesChanged();
    }
}

void ModelViewportItem::projectSelectionAxes()
{
    const std::array<double, 3>& origin = m_selectionAxes->origin;
    m_selectionAxesOrigin = m_camera.project(QVector3D(float(origin[0] - m_sceneOrigin[0]),
                                                       float(origin[1] - m_sceneOrigin[1]),
                                                       float(origin[2] - m_sceneOrigin[2])));
    // 方向直接旋转到观察坐标系，不用两点投影相减：放得很大时 float 会抖
    const QMatrix4x4 view = m_camera.viewMatrix();
    for (int i = 0; i < 3; ++i) {
        const std::array<double, 3>& direction = m_selectionAxes->directions[i];
        const QVector3D inView = view.mapVector(
            QVector3D(float(direction[0]), float(direction[1]), float(direction[2])));
        m_selectionAxesDirections[i] = QVector3D(inView.x(), -inView.y(), inView.z());
    }
    emit selectionAxesChanged();
}

void ModelViewportItem::scheduleHoverUpdate()
{
    if (isMeasuring() && !m_hoverTimer.isActive()) {
        m_hoverTimer.start();
    }
}

void ModelViewportItem::updateHover()
{
    if (m_touchInput) {
        return; // 没有光标，对象只在手指按下时变亮，不能在这里冲掉它
    }
    if (!isMeasuring()) {
        return; // 排队期间关掉了
    }
    const bool isDraggingView = QGuiApplication::mouseButtons() & Qt::MiddleButton;
    const bool canHover = m_cursorInView && !isDraggingView;
    m_measure->setHover(m_model, canHover ? pickEntityAt(m_cursorPosition) : std::nullopt);
}

void ModelViewportItem::setCursorInView(bool isInside)
{
    if (m_cursorInView != isInside) {
        m_cursorInView = isInside;
        scheduleHoverUpdate();
        emit cursorInViewChanged();
    }
}

std::optional<PickHit> ModelViewportItem::pickInGroup(const QPointF& position, PickGroup group) const
{
    const auto isCandidate = pickCandidates(group);
    if (!isCandidate) {
        return std::nullopt;
    }
    const ViewRay ray = worldRayThrough(position);
    const std::optional<ClipPlane> clip = sectionPlane();
    return PickInstance(*m_model, ray.origin, ray.direction, isCandidate, clip ? &*clip : nullptr);
}

std::optional<PickHit> ModelViewportItem::pickAt(const QPointF& position, bool amongHidden) const
{
    if (amongHidden) {
        return pickInGroup(position, PickGroup::Hidden);
    }
    const std::optional<PickHit> hit = pickInGroup(position, PickGroup::Opaque);
    return hit ? hit : pickInGroup(position, PickGroup::Transparent);
}

std::optional<EntityHit> ModelViewportItem::pickEntityAt(const QPointF& position, double snapScale) const
{
    const auto isOpaque = pickCandidates(PickGroup::Opaque);
    if (!isOpaque) {
        return std::nullopt;
    }
    const ViewRay ray = worldRayThrough(position);
    const std::optional<ClipPlane> clip = sectionPlane();
    const double snapUnit = m_camera.worldPerPixel() * snapScale;
    const ClipPlane* const clipPlane = clip ? &*clip : nullptr;
    const auto pickAmong = [&](const auto& isCandidate) {
        return PickEntity(*m_model, ray.origin, ray.direction, isCandidate, clipPlane,
                          kVertexSnapPixels * snapUnit, kEdgeSnapPixels * snapUnit);
    };
    if (const std::optional<EntityHit> hit = pickAmong(isOpaque)) {
        return hit;
    }
    const auto isTransparent = pickCandidates(PickGroup::Transparent);
    // PickEntity 命中不透明零件的截面时也返回空，这时不能选到被截面挡住的透明零件
    if (!isTransparent || PickInstance(*m_model, ray.origin, ray.direction, isOpaque, clipPlane)) {
        return std::nullopt;
    }
    return pickAmong(isTransparent);
}

ViewRay ModelViewportItem::worldRayThrough(const QPointF& position) const
{
    ViewRay ray = m_camera.rayThrough(position);
    for (int axis = 0; axis < 3; ++axis) {
        ray.origin[axis] += m_sceneOrigin[axis]; // 场景坐标换回世界坐标
    }
    return ray;
}

std::function<bool(std::size_t part, std::size_t instance)>
ModelViewportItem::pickCandidates(PickGroup group) const
{
    const std::shared_ptr<const InstanceDisplay> display = instanceDisplay();
    if (!m_model || !display || display->model != m_model) {
        return nullptr;
    }
    if (group == PickGroup::Transparent
        && std::none_of(display->flags.begin(), display->flags.end(),
                        [](std::uint8_t flags) { return flags & InstanceTransparent; })) {
        return nullptr; // 免得白求一次交
    }
    std::vector<std::size_t> firstInstances; // 各零件的第一个实例在 flags 里的序号
    firstInstances.reserve(m_model->parts.size());
    std::size_t instanceCount = 0;
    for (const ModelPart& part : m_model->parts) {
        firstInstances.push_back(instanceCount);
        instanceCount += part.instances.size();
    }
    return [display, firstInstances = std::move(firstInstances), group](std::size_t part,
                                                                        std::size_t instance) {
        const std::uint8_t flags = display->flags[firstInstances[part] + instance];
        if (flags & InstanceHidden) {
            return group == PickGroup::Hidden;
        }
        return group == PickGroup::Visible
            || group == (flags & InstanceTransparent ? PickGroup::Transparent : PickGroup::Opaque);
    };
}

void ModelViewportItem::mousePressEvent(QMouseEvent* event)
{
    if (m_touchInput && event->buttons() == Qt::LeftButton) {
        m_isMouseFingerDown = true;
        updateMouseFinger(event->position());
        event->accept();
        return;
    }
    cancelMouseFinger(); // 按着左键又按下别的键
    forceActiveFocus(Qt::MouseFocusReason); // 搜索框因此失去焦点
    m_cursorPosition = event->position();
    m_pressPosition = event->position();
    // 按着一个键又按下另一个，就不再是单击
    m_clickButton = event->buttons() == event->button() ? event->button() : Qt::NoButton;
    if (event->button() == Qt::MiddleButton) {
        m_lastMousePosition = event->position();
        scheduleHoverUpdate(); // 拖动视图时没有悬停
    }
    event->accept();
}

void ModelViewportItem::mouseMoveEvent(QMouseEvent* event)
{
    if (m_isMouseFingerDown) {
        updateMouseFinger(event->position());
        return;
    }
    const QPointF position = event->position();
    m_cursorPosition = position;
    scheduleHoverUpdate();
    if (!(event->buttons() & Qt::MiddleButton)) {
        return;
    }
    const QPointF delta = position - m_lastMousePosition;
    // 每次都看当前的修饰键，拖动途中按下或松开也能切换
    if (event->modifiers() & Qt::ControlModifier) {
        m_camera.pan(delta);
    } else if (event->modifiers() & Qt::ShiftModifier) {
        m_camera.zoomAt(m_camera.viewportCenter(),
                        std::exp2(float(-delta.y()) / kDragPixelsPerDoubling));
    } else if (event->modifiers() & Qt::AltModifier) {
        m_camera.roll(m_lastMousePosition, position);
    } else {
        m_camera.rotate(delta);
    }
    m_lastMousePosition = position;
    showCamera();
}

void ModelViewportItem::mouseDoubleClickEvent(QMouseEvent* event)
{
    // 当作又一次按下：左右键连续单击时第二次也要算，中键不松开接着拖动时从这里算起
    mousePressEvent(event);
    if (event->button() == Qt::MiddleButton) {
        fitToView();
    }
}

void ModelViewportItem::mouseReleaseEvent(QMouseEvent* event)
{
    event->accept();
    if (m_isMouseFingerDown && event->button() == Qt::LeftButton) {
        m_isMouseFingerDown = false;
        updateGesture({});
        return;
    }
    scheduleHoverUpdate(); // 松开中键后恢复悬停
    if (event->button() != m_clickButton) {
        return;
    }
    m_clickButton = Qt::NoButton;
    const qreal moved = QLineF(m_pressPosition, event->position()).length();
    if (!m_model || moved > QGuiApplication::styleHints()->startDragDistance()) {
        return;
    }
    if (event->button() == Qt::LeftButton && isMeasuring()) {
        m_measure->click(m_model, pickEntityAt(event->position()));
    } else if (event->button() == Qt::LeftButton && m_assembly) {
        const bool isToggle = event->modifiers() & Qt::ControlModifier;
        // 与 SolidWorks 一致：按住 Shift 时不穿过透明的零件，选看到的最前面一个
        const std::optional<PickHit> hit = event->modifiers() & Qt::ShiftModifier
            ? pickInGroup(event->position(), PickGroup::Visible)
            : pickAt(event->position(), false);
        if (hit) {
            m_assembly->selectInstance(hit->part, hit->instance, isToggle);
        } else if (!isToggle) {
            m_assembly->clearSelection();
        }
    } else if (event->button() == Qt::RightButton) {
        // 最前面的是已经选中的透明零件时，菜单针对它；否则与单击一样穿过透明的
        std::optional<PickHit> hit = pickInGroup(event->position(), PickGroup::Visible);
        if (!hit || !m_assembly->isSelected(m_assembly->nodeForInstance(hit->part, hit->instance))) {
            hit = pickAt(event->position(), false);
        }
        emit contextMenuRequested(event->position(),
                                  hit ? m_assembly->nodeForInstance(hit->part, hit->instance) : -1);
    }
}

void ModelViewportItem::mouseUngrabEvent()
{
    cancelMouseFinger(); // 正常松开之后也会走到这里，那时已经没有手指按着
}

void ModelViewportItem::hoverEnterEvent(QHoverEvent* event)
{
    m_cursorPosition = event->position();
    setCursorInView(true);
    scheduleHoverUpdate();
}

void ModelViewportItem::hoverMoveEvent(QHoverEvent* event)
{
    m_cursorPosition = event->position();
    setCursorInView(true);
    scheduleHoverUpdate();
}

void ModelViewportItem::hoverLeaveEvent(QHoverEvent*)
{
    setCursorInView(false);
}

void ModelViewportItem::wheelEvent(QWheelEvent* event)
{
    const int angle = event->angleDelta().y();
    if (angle == 0) {
        event->ignore();
        return;
    }
    // 与 SolidWorks 默认一致：向前滚缩小，向后滚放大
    m_camera.zoomAt(event->position(), std::pow(kZoomPerStep, -float(angle) / kWheelStep));
    showCamera();
    event->accept();
}

void ModelViewportItem::touchEvent(QTouchEvent* event)
{
    if (event->type() == QEvent::TouchCancel) {
        touchUngrabEvent();
        return;
    }

    std::vector<TouchPoint> points;
    for (const QEventPoint& point : event->points()) {
        if (point.state() != QEventPoint::Released) {
            points.push_back({point.id(), point.position().x(), point.position().y()});
        }
    }
    updateGesture(points);
    event->accept();
}

void ModelViewportItem::touchUngrabEvent()
{
    applyTouchStep(m_gesture.cancel());
}

void ModelViewportItem::updateGesture(const std::vector<TouchPoint>& points)
{
    applyTouchStep(m_gesture.update(points, QGuiApplication::styleHints()->startDragDistance()));
}

void ModelViewportItem::updateMouseFinger(const QPointF& position)
{
    updateGesture({{kMouseFingerId, position.x(), position.y()}});
}

void ModelViewportItem::cancelMouseFinger()
{
    if (m_isMouseFingerDown) {
        m_isMouseFingerDown = false;
        applyTouchStep(m_gesture.cancel());
    }
}

void ModelViewportItem::applyTouchStep(const TouchStep& step)
{
    switch (step.press) {
    case TouchStep::Press::None:
        break;
    case TouchStep::Press::Began:
        m_touchPressPosition = QPointF(step.pressX, step.pressY);
        forceActiveFocus(Qt::MouseFocusReason); // 搜索框因此失去焦点，键盘收起
        if (isMeasuring()) {
            m_measure->setHover(m_model, pickEntityAt(m_touchPressPosition, kTouchSnapScale)); // 先变亮，抬起才选中
        } else if (m_model) {
            m_longPressTimer.start(QGuiApplication::styleHints()->mousePressAndHoldInterval());
        }
        break;
    case TouchStep::Press::Ended:
        m_longPressTimer.stop();
        if (isMeasuring()) {
            m_measure->setHover(m_model, std::nullopt);
        }
        break;
    case TouchStep::Press::Tapped:
        m_longPressTimer.stop();
        tapAt(QPointF(step.pressX, step.pressY));
        break;
    }

    const QPointF rotation(step.rotateX, step.rotateY);
    const QPointF pan(step.panX, step.panY);
    if (!rotation.isNull()) {
        m_camera.rotate(rotation);
        showCamera();
    }
    if (!pan.isNull() || step.zoomFactor != 1.0) {
        m_camera.pan(pan);
        m_camera.zoomAt(QPointF(step.zoomX, step.zoomY), float(step.zoomFactor));
        showCamera();
    }
}

void ModelViewportItem::tapAt(const QPointF& position)
{
    if (!m_model) {
        return;
    }
    if (isMeasuring()) {
        m_measure->click(m_model, pickEntityAt(position, kTouchSnapScale));
        m_measure->setHover(m_model, std::nullopt);
    } else if (m_assembly) {
        std::optional<PickHit> hit = pickAt(position, false);
        // 触摸时没有 Shift：穿过透明零件点到的已经是唯一选中的那个时，改选挡在它前面的最前面一个透明零件。
        // 在同一处连点，就在这两个零件之间来回切换
        if (hit && m_assembly->isOnlySelection(hit->part, hit->instance)) {
            const std::optional<PickHit> front = pickInGroup(position, PickGroup::Visible);
            if (front && (front->part != hit->part || front->instance != hit->instance)) {
                hit = front;
            }
        }
        if (hit) {
            m_assembly->selectInstance(hit->part, hit->instance, false);
        } else {
            m_assembly->clearSelection();
        }
    }
}

void ModelViewportItem::selectByLongPress()
{
    if (isMeasuring() || !m_model || !m_assembly) {
        return;
    }
    // 按在空白处不算长按，手势照常继续：接着拖动是旋转，原地抬起是点一下空白
    const std::optional<PickHit> hit = pickAt(m_touchPressPosition, false);
    if (hit && m_gesture.longPress()) {
        m_assembly->selectInstance(hit->part, hit->instance, true);
    }
}
