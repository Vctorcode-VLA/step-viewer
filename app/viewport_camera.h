// 三维视图的相机：正交投影，绕模型中心自由旋转。不依赖界面类，屏幕坐标以左上角为原点、Y 向下。
#pragma once

#include <array>

#include <QMatrix4x4>
#include <QPointF>
#include <QQuaternion>
#include <QSizeF>
#include <QVector3D>

// 坐标约定与 SolidWorks 相同：Y 轴朝上，前视从 +Z 看向 -Z
enum class StandardView { Front, Back, Left, Right, Top, Bottom, Isometric };

struct ViewRay {
    std::array<double, 3> origin = {};
    std::array<double, 3> direction = {}; // 长度约为 1
};

class ViewportCamera {
public:
    // 视图尺寸改变时保持短边方向的可见范围，模型大小看起来大致不变。
    // 长边方向的范围会随之改变：横屏下适合窗口的扁长模型转成竖屏后可能超出左右两边，要再“适合窗口”
    void setViewportSize(const QSizeF& size);
    // 模型包围盒，决定“适合窗口”的范围、缩放的上下限和近远裁剪面
    void setSceneBounds(const QVector3D& minimum, const QVector3D& maximum);

    void setStandardView(StandardView view); // 只改朝向，之后要调用 fitToView()
    void fitToView(); // 朝向不变
    // 让给定的包围盒居中并充满视图。朝向、旋转中心和缩放的上下限都不变
    void fitToBounds(const QVector3D& minimum, const QVector3D& maximum);

    // 旋转都绕模型中心，它在屏幕上的位置不变
    void rotate(const QPointF& pixelDelta); // 拖过视图短边的长度等于转 180 度
    void rotateAroundScreenAxis(const QVector3D& axis, float degrees); // X 向右，Y 向上，Z 指向观察者
    void roll(const QPointF& from, const QPointF& to); // 绕屏幕法线转，模型上被拖住的点跟着指针走
    void pan(const QPointF& pixelDelta);
    // factor 大于 1 是放大；anchor 处的内容在屏幕上的位置不变
    void zoomAt(const QPointF& anchor, float factor);

    QPointF viewportCenter() const;
    // 屏幕上的一点对应的视线，起点在整个模型之前。与 setSceneBounds() 同一个坐标系
    ViewRay rayThrough(const QPointF& position) const;
    // 场景坐标投影到屏幕上，与 rayThrough() 互逆
    QPointF project(const QVector3D& scenePoint) const;
    float worldPerPixel() const; // 屏幕上一个像素对应的世界长度
    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projectionMatrix() const; // OpenGL 约定，用于绘制时要先乘 QRhi::clipSpaceCorrMatrix()

private:
    // 当前朝向下，恰好容下半边长为 halfExtent 的包围盒的视图高度
    float heightToContain(const QVector3D& halfExtent) const;
    // 视图平面内的像素位移换算成世界位移
    QVector3D pixelsToWorld(const QPointF& pixels) const;

    QSizeF m_viewportSize = {1.0, 1.0};
    QVector3D m_sceneCenter;
    QVector3D m_sceneHalfExtent = {1.0f, 1.0f, 1.0f};
    QVector3D m_target;
    QQuaternion m_worldToView;
    float m_viewHeight = 2.0f; // 视图高度对应的世界长度
};
