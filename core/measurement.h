// 测量：由点选得到的一个或两个对象算出尺寸、距离和夹角。只用标准库，不包含 OpenCASCADE 头文件，
// 界面代码可以直接包含。结果里没有文字，文字由界面决定。
#pragma once

#include <array>
#include <optional>
#include <vector>

#include "core/model_loader.h"
#include "core/model_picking.h"

// 一个测量对象：点选得到的对象和单击时的命中点（世界坐标）
struct MeasureTarget {
    EntityRef entity;
    std::array<double, 3> point = {};
};

// 对象的种类，决定面板上的叫法
enum class TargetKind {
    PlaneFace, CylinderFace, ConeFace, SphereFace, TorusFace, FreeFace,
    LineEdge, CircleEdge, ArcEdge, FreeEdge, Vertex
};

enum class Quantity {
    Distance, CenterDistance, NearestDistance, // 两个对象之间
    MinimumDistance, MaximumDistance,          // 两个对象之间，按 DistanceMode 选的
    DeltaX, DeltaY, DeltaZ,
    Angle,
    Diameter, Radius, ConeAngle, RingDiameter, TubeDiameter, // 一个对象自己的
    Length, ArcLength,
    CenterX, CenterY, CenterZ, // 圆心
    X, Y, Z                    // 顶点
};

// 圆、圆弧和平行的圆柱面之间量哪一种距离：中心（轴线）之间，或者圆周上最近、最远的两点之间。
// 圆弧只算实际的那一段；直线、轴线和平面按无限延伸算
enum class DistanceMode { Center, Minimum, Maximum };

struct MeasuredValue {
    Quantity quantity = Quantity::Distance;
    double value = 0.0; // 长度是毫米，角度是度
    int target = 0;     // 0：两个对象之间；1、2：第几个对象自己的
    bool isApproximate = false;
};

// 轴线类对象的轴线上画出来的那一段，世界坐标
struct AxisSegment {
    std::array<double, 3> from = {};
    std::array<double, 3> to = {};
};

struct TargetInfo {
    TargetKind kind = TargetKind::Vertex;
    // 锚点：基准上的一个点，延伸线从这里画到尺寸线的端点。顶点是它自己，球面是球心，圆边和圆弧边是圆心，
    // 平面是命中点在平面上的垂足，直线和轴线是命中点在这条直线上的垂足，没有解析基准的是命中点
    std::array<double, 3> anchor = {};
    std::optional<AxisSegment> axis; // 圆柱面、圆锥面、圆环面才有；界面只在选了两个对象时画
};

struct Measurement {
    std::vector<TargetInfo> targets; // 一个或两个，与传入的顺序相同
    // 按面板上的顺序。一个对象：它自己的尺寸，平面和自由曲面没有。
    // 两个对象：有距离时是距离、ΔX、ΔY、ΔZ（绝对值），然后是夹角，最后是对象 1、对象 2 各自的直径。
    // 夹角小于 0.005 度算平行；直线与平面、平面与平面不平行时没有距离，有自由曲面或自由曲线时没有夹角
    std::vector<MeasuredValue> values;
    // 有距离时：实现这个距离的两个点，世界坐标，第一个在对象 1 的基准上，第二个在对象 2 的基准上。
    // 距离就是这两点的间距，ΔX、ΔY、ΔZ 是它们的坐标差，尺寸线画在它们之间。
    // 最小、最大距离时，圆、圆弧、圆柱面一侧的点在圆周、圆柱面上；多组点距离相同时取靠近命中点的一组
    std::optional<std::array<std::array<double, 3>, 2>> span;
    // 这一对对象可以在中心、最小、最大距离之间切换：有圆边或圆弧边，且另一个有解析基准；
    // 或者是两个轴线平行的圆柱面。圆弧的端点缺失或不在圆上时不可以
    bool hasDistanceModes = false;
};

// targets 是一个或两个对象，里面的序号必须在 model 的范围内（由调用者保证：它们来自 PickEntity）。
// 对象个数不对、序号越界时返回空的 Measurement。
// 这一对对象没有三种距离可选时忽略 mode，按 Center 算。延伸后的直线或平面穿过（或相切于）圆、圆弧时，
// Minimum 没有距离，其余各项照旧。
Measurement Measure(const LoadedModel& model, const std::vector<MeasureTarget>& targets,
                    DistanceMode mode = DistanceMode::Center);
