#include "app/viewport_camera.h"

#include <algorithm>
#include <cmath>

#include <QLineF>

namespace {

constexpr float kFitMargin = 1.1f;
// 可见范围相对模型包围球直径的上下限。下限再小，float 坐标的舍入误差会达到一个像素左右
constexpr float kMinViewRatio = 1e-4f;
constexpr float kMaxViewRatio = 20.0f;
constexpr qreal kMinRollRadius = 5.0; // 像素

} // namespace

void ViewportCamera::setViewportSize(const QSizeF& size)
{
    if (size.width() < 1.0 || size.height() < 1.0) {
        return; // 窗口最小化或尚未布局
    }
    const float shortSideWorld =
        worldPerPixel() * float(std::min(m_viewportSize.width(), m_viewportSize.height()));
    m_viewportSize = size;
    m_viewHeight = shortSideWorld * float(size.height() / std::min(size.width(), size.height()));
}

void ViewportCamera::setSceneBounds(const QVector3D& minimum, const QVector3D& maximum)
{
    m_sceneCenter = (minimum + maximum) * 0.5f;
    m_sceneHalfExtent = (maximum - minimum) * 0.5f;
    if (m_sceneHalfExtent.length() <= 0.0f) {
        m_sceneHalfExtent = QVector3D(1.0f, 1.0f, 1.0f);
    }
}

void ViewportCamera::setStandardView(StandardView view)
{
    QVector3D towardViewer(1.0f, 1.0f, 1.0f); // 等轴测，能同时看到前、右、上三个面
    QVector3D up(0.0f, 1.0f, 0.0f);
    switch (view) {
    case StandardView::Front:
        towardViewer = QVector3D(0.0f, 0.0f, 1.0f);
        break;
    case StandardView::Back:
        towardViewer = QVector3D(0.0f, 0.0f, -1.0f);
        break;
    case StandardView::Left:
        towardViewer = QVector3D(-1.0f, 0.0f, 0.0f);
        break;
    case StandardView::Right:
        towardViewer = QVector3D(1.0f, 0.0f, 0.0f);
        break;
    case StandardView::Top:
        towardViewer = QVector3D(0.0f, 1.0f, 0.0f);
        up = QVector3D(0.0f, 0.0f, -1.0f);
        break;
    case StandardView::Bottom:
        towardViewer = QVector3D(0.0f, -1.0f, 0.0f);
        up = QVector3D(0.0f, 0.0f, 1.0f);
        break;
    case StandardView::Isometric:
        break;
    }
    // fromDirection 得到的是观察坐标系到世界坐标系的旋转
    m_worldToView = QQuaternion::fromDirection(towardViewer, up).conjugated();
}

void ViewportCamera::fitToView()
{
    m_target = m_sceneCenter;
    // 细长零件正对端面时投影可能接近一个点，留一个下限
    const float minimum = 2.0f * m_sceneHalfExtent.length() * kMinViewRatio;
    m_viewHeight = std::max(heightToContain(m_sceneHalfExtent), minimum) * kFitMargin;
}

void ViewportCamera::fitToBounds(const QVector3D& minimum, const QVector3D& maximum)
{
    m_target = (minimum + maximum) * 0.5f;
    const float diameter = 2.0f * m_sceneHalfExtent.length();
    m_viewHeight = std::clamp(heightToContain((maximum - minimum) * 0.5f) * kFitMargin,
                              diameter * kMinViewRatio, diameter * kMaxViewRatio);
}

void ViewportCamera::rotate(const QPointF& pixelDelta)
{
    const float pixels = float(std::hypot(pixelDelta.x(), pixelDelta.y()));
    if (pixels <= 0.0f) {
        return;
    }
    const float shortSide = float(std::min(m_viewportSize.width(), m_viewportSize.height()));
    // 向右拖绕屏幕竖直轴转，向下拖绕水平轴转，模型朝向观察者的一面跟着指针走
    rotateAroundScreenAxis(QVector3D(float(pixelDelta.y()), float(pixelDelta.x()), 0.0f),
                           180.0f * pixels / shortSide);
}

void ViewportCamera::rotateAroundScreenAxis(const QVector3D& axis, float degrees)
{
    const QVector3D centerInView = m_worldToView.rotatedVector(m_sceneCenter - m_target);
    m_worldToView = (QQuaternion::fromAxisAndAngle(axis, degrees) * m_worldToView).normalized();
    // 移动注视点，使模型中心在观察坐标系里的位置与旋转前相同
    m_target = m_sceneCenter - m_worldToView.conjugated().rotatedVector(centerInView);
}

void ViewportCamera::roll(const QPointF& from, const QPointF& to)
{
    const QPointF center = project(m_sceneCenter);
    const QLineF before(center, from);
    const QLineF after(center, to);
    if (before.length() < kMinRollRadius || after.length() < kMinRollRadius) {
        return; // 离中心太近时方向不稳定，画面会乱转
    }
    // QLineF 的角度以逆时针为正，与绕指向观察者的轴旋转一致
    rotateAroundScreenAxis(QVector3D(0.0f, 0.0f, 1.0f), float(before.angleTo(after)));
}

void ViewportCamera::pan(const QPointF& pixelDelta)
{
    m_target -= pixelsToWorld(pixelDelta);
}

void ViewportCamera::zoomAt(const QPointF& anchor, float factor)
{
    if (!(factor > 0.0f) || !std::isfinite(factor)) {
        return;
    }
    const QPointF fromCenter = anchor - viewportCenter();
    const float diameter = 2.0f * m_sceneHalfExtent.length();
    const QVector3D before = pixelsToWorld(fromCenter);
    m_viewHeight =
        std::clamp(m_viewHeight / factor, diameter * kMinViewRatio, diameter * kMaxViewRatio);
    m_target += before - pixelsToWorld(fromCenter);
}

QPointF ViewportCamera::viewportCenter() const
{
    return {m_viewportSize.width() / 2.0, m_viewportSize.height() / 2.0};
}

ViewRay ViewportCamera::rayThrough(const QPointF& position) const
{
    // 正交投影，视线都与视线方向平行。先取过注视点、与屏幕平行的平面上的点，再朝观察者退到包围球之外
    const QVector3D point = m_target + pixelsToWorld(position - viewportCenter());
    const QVector3D towardViewer = m_worldToView.conjugated().rotatedVector(QVector3D(0.0f, 0.0f, 1.0f));
    const float centerHeight = m_worldToView.rotatedVector(m_sceneCenter - m_target).z();
    const double distance = double(centerHeight) + 2.0 * double(m_sceneHalfExtent.length());
    ViewRay ray;
    for (int axis = 0; axis < 3; ++axis) {
        ray.origin[axis] = double(point[axis]) + double(towardViewer[axis]) * distance;
        ray.direction[axis] = -double(towardViewer[axis]);
    }
    return ray;
}

QPointF ViewportCamera::project(const QVector3D& scenePoint) const
{
    const QVector3D inView = m_worldToView.rotatedVector(scenePoint - m_target);
    return viewportCenter() + QPointF(inView.x(), -inView.y()) / double(worldPerPixel());
}

QMatrix4x4 ViewportCamera::viewMatrix() const
{
    QMatrix4x4 view;
    view.rotate(m_worldToView);
    view.translate(-m_target);
    return view;
}

QMatrix4x4 ViewportCamera::projectionMatrix() const
{
    const float halfHeight = m_viewHeight * 0.5f;
    const float halfWidth = halfHeight * float(m_viewportSize.width() / m_viewportSize.height());
    // 观察者在 +Z 方向。前后各留出整个包围球，转到任何角度、平移到任何位置都不会被裁掉
    const float centerDepth = -m_worldToView.rotatedVector(m_sceneCenter - m_target).z();
    const float radius = m_sceneHalfExtent.length() * 1.01f;
    QMatrix4x4 projection;
    projection.ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, centerDepth - radius,
                     centerDepth + radius);
    return projection;
}

float ViewportCamera::worldPerPixel() const
{
    return m_viewHeight / float(m_viewportSize.height());
}

float ViewportCamera::heightToContain(const QVector3D& halfExtent) const
{
    // 包围盒投影到视图平面后关于中心对称，各半轴投影长度的绝对值之和就是半宽和半高
    const QVector3D x = m_worldToView.rotatedVector(QVector3D(halfExtent.x(), 0.0f, 0.0f));
    const QVector3D y = m_worldToView.rotatedVector(QVector3D(0.0f, halfExtent.y(), 0.0f));
    const QVector3D z = m_worldToView.rotatedVector(QVector3D(0.0f, 0.0f, halfExtent.z()));
    const float width = 2.0f * (std::abs(x.x()) + std::abs(y.x()) + std::abs(z.x()));
    const float height = 2.0f * (std::abs(x.y()) + std::abs(y.y()) + std::abs(z.y()));
    return std::max(height, width * float(m_viewportSize.height() / m_viewportSize.width()));
}

QVector3D ViewportCamera::pixelsToWorld(const QPointF& pixels) const
{
    const QVector3D inView(float(pixels.x()), float(-pixels.y()), 0.0f);
    return m_worldToView.conjugated().rotatedVector(inView) * worldPerPixel();
}
