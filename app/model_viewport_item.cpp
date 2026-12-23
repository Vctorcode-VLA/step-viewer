#include "app/model_viewport_item.h"

#include <algorithm>
#include <cmath>

#include <QImage>
#include <QLineF>
#include <QMouseEvent>
#include <QSaveFile>
#include <QTouchEvent>
#include <QWheelEvent>

#include "app/model_renderer.h"

namespace {

constexpr float kZoomPerStep = 1.2f; // 滚轮一格或按一次键
constexpr float kWheelStep = 120.0f; // 普通滚轮一格的 angleDelta
constexpr qreal kMinPinchDistance = 1.0;
constexpr float kDragPixelsPerDoubling = 150.0f; // Shift + 中键拖动这么远，放大或缩小一倍
constexpr qreal kPanStepRatio = 0.1; // 键盘平移一步占视图短边的比例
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
    // 左键和右键留给以后的选择和菜单
    setAcceptedMouseButtons(Qt::MiddleButton);
    setAcceptTouchEvents(true);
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
    update();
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
    update();
}

void ModelViewportItem::panViewByStep(int right, int up)
{
    const qreal step = kPanStepRatio * std::min(width(), height());
    m_camera.pan(QPointF(right * step, -up * step));
    update();
}

void ModelViewportItem::zoomViewByStep(int steps)
{
    m_camera.zoomAt(m_camera.viewportCenter(), std::pow(kZoomPerStep, float(steps)));
    update();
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
    if (m_model) {
        const std::array<double, 6>& bbox = m_model->bbox;
        for (int axis = 0; axis < 3; ++axis) {
            m_sceneOrigin[axis] = (bbox[axis] + bbox[axis + 3]) * 0.5;
        }
        const QVector3D halfExtent(float((bbox[3] - bbox[0]) * 0.5), float((bbox[4] - bbox[1]) * 0.5),
                                   float((bbox[5] - bbox[2]) * 0.5));
        m_camera.setSceneBounds(-halfExtent, halfExtent);
        m_camera.setStandardView(StandardView::Isometric);
        m_camera.fitToView();
    }
    update();
}

QQuickRhiItemRenderer* ModelViewportItem::createRenderer()
{
    return new ModelRenderer;
}

void ModelViewportItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QQuickRhiItem::geometryChange(newGeometry, oldGeometry);
    m_camera.setViewportSize(newGeometry.size());
    update();
}

void ModelViewportItem::mousePressEvent(QMouseEvent* event)
{
    m_lastMousePosition = event->position();
    event->accept();
}

void ModelViewportItem::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF position = event->position();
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
    update();
}

void ModelViewportItem::mouseDoubleClickEvent(QMouseEvent* event)
{
    m_lastMousePosition = event->position(); // 不松开接着拖动时从这里算起
    fitToView();
    event->accept();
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
    update();
    event->accept();
}

void ModelViewportItem::touchEvent(QTouchEvent* event)
{
    if (event->type() == QEvent::TouchCancel) {
        touchUngrabEvent();
        return;
    }

    std::array<int, 2> ids = {-1, -1};
    std::array<QPointF, 2> positions;
    int count = 0;
    for (const QEventPoint& point : event->points()) {
        if (point.state() != QEventPoint::Released && count < 2) {
            ids[count] = point.id();
            positions[count] = point.position();
            ++count;
        }
    }

    if (count > 0 && ids == m_touchIds) {
        if (count == 2) {
            const QPointF oldCenter = (m_touchPositions[0] + m_touchPositions[1]) / 2.0;
            const QPointF newCenter = (positions[0] + positions[1]) / 2.0;
            m_camera.pan(newCenter - oldCenter);
            const qreal oldDistance = QLineF(m_touchPositions[0], m_touchPositions[1]).length();
            const qreal newDistance = QLineF(positions[0], positions[1]).length();
            if (oldDistance > kMinPinchDistance && newDistance > kMinPinchDistance) {
                m_camera.zoomAt(newCenter, float(newDistance / oldDistance));
            }
            update();
        } else if (!m_touchRotationBlocked) {
            m_camera.rotate(positions[0] - m_touchPositions[0]);
            update();
        }
    }
    m_touchIds = ids;
    m_touchPositions = positions;
    if (count == 2) {
        m_touchRotationBlocked = true;
    } else if (count == 0) {
        m_touchRotationBlocked = false;
    }
    event->accept();
}

void ModelViewportItem::touchUngrabEvent()
{
    m_touchIds = {-1, -1};
    m_touchRotationBlocked = false;
}
