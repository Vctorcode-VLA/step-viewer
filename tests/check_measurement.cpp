// 检查测量：每种对象单选时的尺寸、每两种基准之间的距离和夹角、圆和圆弧的最小最大距离，以及结果的顺序。
// 不依赖 OpenCASCADE。
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

#include "core/measurement.h"

namespace {

using Vector = std::array<double, 3>;
using Q = Quantity;

constexpr double kPi = 3.14159265358979323846;
constexpr double kTolerance = 1e-9;

// 零件里面和边的序号，与 MakeModel 里添加的顺序一致
enum Face : std::uint32_t {
    Floor, Ceiling, Wall, Slope, Cylinder, CrossCylinder, Cone, Sphere, Torus, FreeSurface,
    AlmostFloor, NotFloor
};
enum Edge : std::uint32_t {
    AxisLine, LevelLine, Circle, UpperCircle, Arc, FreeCurve, AlmostAxis, NotAxis, AlmostLevel, NotLevel
};
enum Corner : std::uint32_t { NearCorner, FarCorner };

// 倾斜一个小角度的方向：从 x 轴向 z 轴转
Vector Tilted(double degrees)
{
    return {std::cos(degrees * kPi / 180.0), 0, std::sin(degrees * kPi / 180.0)};
}

LoadedModel MakeModel()
{
    ModelPart part;
    // 圆柱面和自由曲面有网格：圆柱面只用到它沿轴线的范围 2 到 12，自由曲面是 z = 20 上的一个三角形
    part.mesh.positions = {2, 0, 2, -2, 0, 2, 0, 2, 12, 0, 0, 20, 8, 0, 20, 0, 8, 20,
                           // 自由曲线的折线
                           30, 0, 0, 33, 4, 0, 33, 4, 12};
    part.mesh.indices = {0, 1, 2, 3, 4, 5};
    part.geometry.faces = {
        {SurfaceKind::Plane, 0, {3, 4, 0}, {0, 0, 1}},                       // Floor：z = 0
        {SurfaceKind::Plane, 0, {-7, 1, 10}, {0, 0, -1}},                    // Ceiling：z = 10
        {SurfaceKind::Plane, 0, {6, 0, 0}, {1, 0, 0}},                       // Wall：x = 6
        {SurfaceKind::Plane, 0, {0, 0, 0}, {0, -0.5, std::sqrt(0.75)}},      // Slope：与 Floor 成 30 度
        {SurfaceKind::Cylinder, 0, {0, 0, -5}, {0, 0, 1}, 2},                // 轴线是 z 轴
        {SurfaceKind::Cylinder, 0, {40, 7, 4}, {-1, 0, 0}, 3},               // y = 7、z = 4，沿 x
        {SurfaceKind::Cone, 0, {0, 0, 1}, {0, 0, 1}, 5, -kPi / 12},          // 半角 -15 度
        {SurfaceKind::Sphere, 0, {3, 4, 8}, {}, 2.5},
        {SurfaceKind::Torus, 0, {0, 0, 6}, {0, 0, 1}, 10, 1.5},
        {},                                                                  // FreeSurface
        {SurfaceKind::Plane, 0, {0, 0, 5}, Tilted(90.004)},
        {SurfaceKind::Plane, 0, {0, 0, 5}, Tilted(90.006)},
    };
    for (std::uint32_t face = 0; face < part.geometry.faces.size(); ++face) {
        // 有网格的面各一个三角形，其余没有
        const std::uint32_t first = face <= Cylinder ? 0 : face <= FreeSurface ? 1 : 2;
        part.mesh.faces.push_back({first, face == Cylinder || face == FreeSurface ? 1u : 0u});
    }
    part.geometry.faceEdgeStarts.resize(part.geometry.faces.size() + 1);

    const auto addEdge = [&part](CurveKind kind, Vector origin, Vector axis, double radius, double length) {
        EdgeGeometry edge;
        edge.kind = kind;
        edge.origin = origin;
        edge.axis = axis;
        edge.radius = radius;
        edge.length = length;
        part.geometry.edges.push_back(edge);
    };
    addEdge(CurveKind::Line, {3, 4, 100}, {0, 0, -1}, 0, 15);        // AxisLine：x = 3、y = 4，沿 z
    addEdge(CurveKind::Line, {0, 5, 4}, {1, 0, 0}, 0, 9);            // LevelLine：y = 5、z = 4，沿 x
    addEdge(CurveKind::Circle, {1, 2, 3}, {0, 0, 1}, 4, 8 * kPi);
    addEdge(CurveKind::Circle, {1, 2, 9}, {0, 0, 1}, 4, 8 * kPi);
    addEdge(CurveKind::Circle, {5, 0, 3}, {0, 1, 0}, 6, 6 * kPi);    // Arc：半圆
    addEdge(CurveKind::Other, {}, {}, 0, 0);
    part.geometry.edges.back().pointCount = 3;
    part.geometry.edgePoints = {6, 7, 8};
    addEdge(CurveKind::Line, {3, 4, 0}, Tilted(89.996), 0, 1);
    addEdge(CurveKind::Line, {3, 4, 0}, Tilted(89.994), 0, 1);
    addEdge(CurveKind::Line, {0, 0, 5}, Tilted(0.004), 0, 1);
    addEdge(CurveKind::Line, {0, 0, 5}, Tilted(0.006), 0, 1);

    part.geometry.vertices = {{1, -2, 3}, {4, 2, 15}};
    // 第 2 个实例：零件的 (x, y, z) 放大 2 倍后变到世界的 (z, x, y)，再平移 (50, 20, 5)
    part.instances = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {0, 0, 2, 50, 2, 0, 0, 20, 0, 2, 0, 5}};
    LoadedModel model;
    model.parts = {part};
    return model;
}

const LoadedModel kModel = MakeModel();

// 命中点默认取一个不在任何基准上的点，锚点应当是它的垂足
MeasureTarget Pick(EntityKind kind, std::uint32_t index, Vector point = {11, 12, 13}, std::size_t instance = 0)
{
    return {{0, instance, kind, index}, point};
}
MeasureTarget F(Face face, Vector point = {11, 12, 13}, std::size_t instance = 0)
{
    return Pick(EntityKind::Face, face, point, instance);
}
MeasureTarget E(Edge edge, Vector point = {11, 12, 13}, std::size_t instance = 0)
{
    return Pick(EntityKind::Edge, edge, point, instance);
}
MeasureTarget V(Corner corner, std::size_t instance = 0)
{
    return Pick(EntityKind::Vertex, corner, {11, 12, 13}, instance);
}

bool IsNear(const Vector& a, const Vector& b)
{
    return std::abs(a[0] - b[0]) < kTolerance && std::abs(a[1] - b[1]) < kTolerance
           && std::abs(a[2] - b[2]) < kTolerance;
}

bool g_isPassed = true;

void Fail(const char* title, const char* what)
{
    std::printf("错误：%s，%s不对\n", title, what);
    g_isPassed = false;
}

Measurement Expect(const char* title,
                   const std::vector<MeasureTarget>& targets,
                   const std::vector<MeasuredValue>& expected,
                   const std::optional<std::array<Vector, 2>>& span = std::nullopt)
{
    Measurement result = Measure(kModel, targets);
    bool isSame = result.targets.size() == targets.size() && result.values.size() == expected.size();
    for (std::size_t i = 0; isSame && i < expected.size(); ++i) {
        const MeasuredValue& value = result.values[i];
        isSame = value.quantity == expected[i].quantity && value.target == expected[i].target
                 && value.isApproximate == expected[i].isApproximate
                 && std::abs(value.value - expected[i].value) < kTolerance;
    }
    if (!isSame) {
        Fail(title, "数值或顺序");
        for (const MeasuredValue& value : result.values) {
            std::printf("  实际：%d %.12g（对象 %d）\n", int(value.quantity), value.value, value.target);
        }
    }
    if (result.span.has_value() != span.has_value()
        || (span && !(IsNear((*result.span)[0], (*span)[0]) && IsNear((*result.span)[1], (*span)[1])))) {
        Fail(title, "距离的两个端点");
    }
    return result;
}

// 由两个端点得到的距离和三个分量，加上后面的几项
std::vector<MeasuredValue> Between(Quantity quantity,
                                   const std::array<Vector, 2>& span,
                                   const std::vector<MeasuredValue>& others = {},
                                   bool isApproximate = false)
{
    const double x = std::abs(span[1][0] - span[0][0]);
    const double y = std::abs(span[1][1] - span[0][1]);
    const double z = std::abs(span[1][2] - span[0][2]);
    std::vector<MeasuredValue> values = {{quantity, std::hypot(x, y, z), 0, isApproximate},
                                         {Q::DeltaX, x, 0, isApproximate},
                                         {Q::DeltaY, y, 0, isApproximate},
                                         {Q::DeltaZ, z, 0, isApproximate}};
    values.insert(values.end(), others.begin(), others.end());
    return values;
}

void ExpectSpan(const char* title,
                const std::vector<MeasureTarget>& targets,
                Quantity quantity,
                const std::array<Vector, 2>& span,
                const std::vector<MeasuredValue>& others = {})
{
    Expect(title, targets, Between(quantity, span, others), span);
}

void ExpectTarget(const char* title, const Measurement& result, TargetKind kind, const Vector& anchor)
{
    if (result.targets.empty() || result.targets[0].kind != kind) {
        Fail(title, "种类");
    } else if (!IsNear(result.targets[0].anchor, anchor)) {
        Fail(title, "锚点");
    }
}

void CheckSingleTargets()
{
    const Vector picked = {11, 12, 13};
    ExpectTarget("平面", Expect("平面", {F(Floor)}, {}), TargetKind::PlaneFace, {11, 12, 0});
    const Measurement cylinder = Expect(
        "圆柱面", {F(Cylinder)}, {{Q::Diameter, 4, 1, false}, {Q::Radius, 2, 1, false}});
    ExpectTarget("圆柱面", cylinder, TargetKind::CylinderFace, {0, 0, 13});
    if (cylinder.targets.empty() || !cylinder.targets[0].axis
        || !IsNear(cylinder.targets[0].axis->from, {0, 0, 1})
        || !IsNear(cylinder.targets[0].axis->to, {0, 0, 13})) {
        Fail("圆柱面", "轴线段"); // 网格沿轴线的范围是 2 到 12
    }
    ExpectTarget("圆锥面", Expect("圆锥面", {F(Cone)}, {{Q::ConeAngle, 30, 1, false}}),
                 TargetKind::ConeFace, {0, 0, 13});
    ExpectTarget("球面",
                 Expect("球面", {F(Sphere)}, {{Q::Diameter, 5, 1, false}, {Q::Radius, 2.5, 1, false}}),
                 TargetKind::SphereFace, {3, 4, 8});
    ExpectTarget("圆环面",
                 Expect("圆环面", {F(Torus)},
                        {{Q::RingDiameter, 20, 1, false}, {Q::TubeDiameter, 3, 1, false}}),
                 TargetKind::TorusFace, {0, 0, 13});
    ExpectTarget("曲面", Expect("曲面", {F(FreeSurface)}, {}), TargetKind::FreeFace, picked);
    ExpectTarget("直线边", Expect("直线边", {E(AxisLine)}, {{Q::Length, 15, 1, false}}),
                 TargetKind::LineEdge, {3, 4, 13});
    ExpectTarget("圆边",
                 Expect("圆边", {E(Circle)},
                        {{Q::Diameter, 8, 1, false}, {Q::Radius, 4, 1, false},
                         {Q::CenterX, 1, 1, false}, {Q::CenterY, 2, 1, false}, {Q::CenterZ, 3, 1, false}}),
                 TargetKind::CircleEdge, {1, 2, 3});
    ExpectTarget("圆弧边",
                 Expect("圆弧边", {E(Arc)},
                        {{Q::Radius, 6, 1, false}, {Q::Diameter, 12, 1, false},
                         {Q::ArcLength, 6 * kPi, 1, false}, {Q::CenterX, 5, 1, false},
                         {Q::CenterY, 0, 1, false}, {Q::CenterZ, 3, 1, false}}),
                 TargetKind::ArcEdge, {5, 0, 3});
    ExpectTarget("曲线边", Expect("曲线边", {E(FreeCurve)}, {{Q::Length, 17, 1, true}}),
                 TargetKind::FreeEdge, picked);
    ExpectTarget("顶点",
                 Expect("顶点", {V(NearCorner)},
                        {{Q::X, 1, 1, false}, {Q::Y, -2, 1, false}, {Q::Z, 3, 1, false}}),
                 TargetKind::Vertex, {1, -2, 3});
}

void CheckPairs()
{
    // 每种对象化成的基准，以及点到点、直线、平面的距离
    ExpectSpan("顶点到顶点", {V(NearCorner), V(FarCorner)}, Q::Distance, {{{1, -2, 3}, {4, 2, 15}}});
    ExpectSpan("顶点到球面", {V(NearCorner), F(Sphere)}, Q::Distance, {{{1, -2, 3}, {3, 4, 8}}},
               {{Q::Diameter, 5, 2, false}});
    ExpectSpan("圆弧边到顶点", {E(Arc), V(FarCorner)}, Q::Distance, {{{5, 0, 3}, {4, 2, 15}}},
               {{Q::Diameter, 12, 1, false}});
    ExpectSpan("顶点到直线边", {V(NearCorner), E(AxisLine)}, Q::Distance, {{{1, -2, 3}, {3, 4, 3}}});
    ExpectSpan("圆柱面到顶点", {F(Cylinder), V(NearCorner)}, Q::Distance, {{{0, 0, 3}, {1, -2, 3}}},
               {{Q::Diameter, 4, 1, false}});
    ExpectSpan("顶点到圆锥面", {V(NearCorner), F(Cone)}, Q::Distance, {{{1, -2, 3}, {0, 0, 3}}});
    ExpectSpan("顶点到圆环面", {V(NearCorner), F(Torus)}, Q::Distance, {{{1, -2, 3}, {0, 0, 3}}});
    ExpectSpan("顶点到平面", {V(NearCorner), F(Ceiling)}, Q::Distance, {{{1, -2, 3}, {1, -2, 10}}});
    ExpectSpan("平面到圆边", {F(Floor), E(Circle)}, Q::Distance, {{{1, 2, 0}, {1, 2, 3}}},
               {{Q::Diameter, 8, 2, false}});

    // 两个都是中心类时叫中心距，直径按对象的顺序
    ExpectSpan("同轴的两个圆边", {E(Circle), E(UpperCircle)}, Q::CenterDistance,
               {{{1, 2, 3}, {1, 2, 9}}}, {{Q::Diameter, 8, 1, false}, {Q::Diameter, 8, 2, false}});
    ExpectSpan("球面到圆柱面", {F(Sphere), F(Cylinder)}, Q::CenterDistance, {{{3, 4, 8}, {0, 0, 8}}},
               {{Q::Diameter, 5, 1, false}, {Q::Diameter, 4, 2, false}});

    // 直线与直线
    ExpectSpan("平行的直线", {F(Cylinder), E(AxisLine)}, Q::Distance, {{{0, 0, 13}, {3, 4, 13}}},
               {{Q::Angle, 0, 0, false}, {Q::Diameter, 4, 1, false}});
    ExpectSpan("垂直的轴线", {F(Cylinder), F(CrossCylinder)}, Q::CenterDistance,
               {{{0, 0, 4}, {0, 7, 4}}},
               {{Q::Angle, 90, 0, false}, {Q::Diameter, 4, 1, false}, {Q::Diameter, 6, 2, false}});
    ExpectSpan("圆锥面与圆环面同轴", {F(Cone), F(Torus)}, Q::CenterDistance,
               {{{0, 0, 13}, {0, 0, 13}}}, {{Q::Angle, 0, 0, false}});

    // 直线与平面。命中点离直线很远，端点的连线仍要垂直于平面
    ExpectSpan("直线与平行的平面", {E(LevelLine), F(Ceiling)}, Q::Distance, {{{11, 5, 4}, {11, 5, 10}}},
               {{Q::Angle, 0, 0, false}});
    ExpectSpan("平面与平行的直线", {F(Ceiling, {-30, -40, 10}), E(LevelLine)}, Q::Distance,
               {{{11, 5, 10}, {11, 5, 4}}}, {{Q::Angle, 0, 0, false}});
    Expect("直线与垂直的平面", {F(Cylinder), F(Floor)}, {{Q::Angle, 90, 0, false}, {Q::Diameter, 4, 1, false}});
    Expect("直线与斜的平面", {F(Slope), E(AxisLine)}, {{Q::Angle, 60, 0, false}});

    // 平面与平面
    ExpectSpan("平行的平面", {F(Floor, {21, 22, 0.5}), F(Ceiling)}, Q::Distance,
               {{{21, 22, 0}, {21, 22, 10}}}, {{Q::Angle, 0, 0, false}});
    Expect("垂直的平面", {F(Floor), F(Wall)}, {{Q::Angle, 90, 0, false}});
    Expect("斜的平面", {F(Ceiling), F(Slope)}, {{Q::Angle, 30, 0, false}});

    // 有一个没有解析的基准
    const std::array<Vector, 2> toCorner = {{{4, 2, 20}, {4, 2, 15}}};
    Expect("曲面到顶点", {F(FreeSurface), V(FarCorner)},
           Between(Q::NearestDistance, toCorner, {}, true), toCorner);
    const std::array<Vector, 2> toCylinder = {{{0, 2, 12}, {0, 2, 20}}};
    Expect("圆柱面到曲面", {F(Cylinder), F(FreeSurface)},
           Between(Q::NearestDistance, toCylinder, {{Q::Diameter, 4, 1, false}}, true), toCylinder);
    const std::array<Vector, 2> toCurve = {{{4, 2, 15}, {33, 4, 12}}};
    Expect("顶点到曲线边", {V(FarCorner), E(FreeCurve)}, Between(Q::NearestDistance, toCurve, {}, true),
           toCurve);
}

// 夹角 0.004 度算平行，0.006 度不算
void CheckParallelLimit()
{
    const auto check = [](const char* title, const MeasureTarget& first, const MeasureTarget& second,
                          double degrees, bool hasDistance) {
        const Measurement result = Measure(kModel, {first, second});
        const std::size_t position = hasDistance ? 4 : 0;
        if (result.span.has_value() != hasDistance || result.values.size() != position + 1
            || result.values[position].quantity != Q::Angle
            || std::abs(result.values[position].value - degrees) > kTolerance) {
            Fail(title, "平行的判定");
        }
    };
    check("0.004 度的平面", F(Floor), F(AlmostFloor), 0.004, true);
    check("0.006 度的平面", F(Floor), F(NotFloor), 0.006, false);
    check("0.004 度的直线与平面", E(AlmostLevel), F(Floor), 0.004, true);
    check("0.006 度的直线与平面", E(NotLevel), F(Floor), 0.006, false);

    // 直线与直线不平行时也有距离，区别在端点：平行时从对象 1 的锚点作垂足，不平行时是公垂线。
    // 两条直线在 (3, 4, 0) 相交
    const auto parallel = Measure(kModel, {E(AxisLine), E(AlmostAxis)});
    const auto crossing = Measure(kModel, {E(AxisLine), E(NotAxis)});
    if (!parallel.span || !IsNear((*parallel.span)[0], {3, 4, 13}) || !crossing.span
        || std::abs((*crossing.span)[0][2]) > 1e-6 || crossing.values[0].value > kTolerance) {
        Fail("接近平行的直线", "平行的判定");
    }
}

// 第 2 个实例带旋转、平移和 2 倍的缩放
void CheckTransformedInstance()
{
    const Vector picked = {90, 91, 92};
    Expect("放大的圆柱面", {F(Cylinder, picked, 1)}, {{Q::Diameter, 8, 1, false}, {Q::Radius, 4, 1, false}});
    Expect("放大的圆锥面", {F(Cone, picked, 1)}, {{Q::ConeAngle, 30, 1, false}});
    Expect("放大的圆环面", {F(Torus, picked, 1)},
           {{Q::RingDiameter, 40, 1, false}, {Q::TubeDiameter, 6, 1, false}});
    Expect("放大的直线边", {E(AxisLine, picked, 1)}, {{Q::Length, 30, 1, false}});
    Expect("放大的圆弧边", {E(Arc, picked, 1)},
           {{Q::Radius, 12, 1, false}, {Q::Diameter, 24, 1, false}, {Q::ArcLength, 12 * kPi, 1, false},
            {Q::CenterX, 56, 1, false}, {Q::CenterY, 30, 1, false}, {Q::CenterZ, 5, 1, false}});
    Expect("放大的曲线边", {E(FreeCurve, picked, 1)}, {{Q::Length, 34, 1, true}});
    Expect("放大的顶点", {V(NearCorner, 1)},
           {{Q::X, 56, 1, false}, {Q::Y, 22, 1, false}, {Q::Z, 1, 1, false}});
    ExpectSpan("放大的平行平面", {F(Floor, picked, 1), F(Ceiling, picked, 1)}, Q::Distance,
               {{{50, 91, 92}, {70, 91, 92}}}, {{Q::Angle, 0, 0, false}});
    // 各按自己的实例矩阵：原来的平面垂直于世界的 z，放大的垂直于世界的 x
    Expect("两个实例的平面", {F(Floor), F(Floor, picked, 1)}, {{Q::Angle, 90, 0, false}});
    // 原来的圆柱面沿世界的 z，放大的沿世界的 x，位于 y = 20、z = 5
    ExpectSpan("两个实例的轴线", {F(Cylinder), F(Cylinder, picked, 1)}, Q::CenterDistance,
               {{{0, 0, 5}, {0, 20, 5}}},
               {{Q::Angle, 90, 0, false}, {Q::Diameter, 4, 1, false}, {Q::Diameter, 8, 2, false}});
}

// 最近处不在任何网格顶点上的情形：两个屋脊形的曲面十字交叉，和一条穿过曲面的曲线边
void CheckNearestInsideMesh()
{
    // 脊线长 100，两侧各一个矩形。alongX 时脊线沿 x、两侧向下；否则沿 y、两侧向上
    const auto makeRidge = [](bool alongX, float ridgeZ, float sideZ) {
        ModelPart part;
        for (const float side : {-5.0f, 0.0f, 5.0f}) {
            for (const float along : {-50.0f, 50.0f}) {
                part.mesh.positions.insert(
                    part.mesh.positions.end(),
                    {alongX ? along : side, alongX ? side : along, side == 0.0f ? ridgeZ : sideZ});
            }
        }
        part.mesh.indices = {0, 1, 2, 1, 3, 2, 2, 3, 4, 3, 5, 4};
        part.mesh.faces = {{0, 4}};
        part.geometry.faces.resize(1);
        part.geometry.faceEdgeStarts = {0, 0};
        part.instances = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
        return part;
    };
    LoadedModel model;
    model.parts = {makeRidge(true, 0, -5), makeRidge(false, 1, 6)};
    // 曲线边是一条竖直的线段，在 (2, 7, 3) 穿过第 2 个曲面
    EdgeGeometry curve;
    curve.pointCount = 2;
    model.parts[0].geometry.edges = {curve};
    model.parts[0].geometry.edgePoints = {6, 7};
    model.parts[0].mesh.positions.insert(model.parts[0].mesh.positions.end(), {2, 7, 0, 2, 7, 10});

    const MeasureTarget lower = {{0, 0, EntityKind::Face, 0}, {}};
    const MeasureTarget upper = {{1, 0, EntityKind::Face, 0}, {}};
    const MeasureTarget through = {{0, 0, EntityKind::Edge, 0}, {}};
    const auto check = [&model](const char* title, const std::vector<MeasureTarget>& targets,
                                const std::array<Vector, 2>& span) {
        const Measurement result = Measure(model, targets);
        if (!result.span || !IsNear((*result.span)[0], span[0]) || !IsNear((*result.span)[1], span[1])
            || result.values[0].quantity != Q::NearestDistance || !result.values[0].isApproximate) {
            Fail(title, "最近的两个点");
        }
    };
    check("交叉的长条曲面", {lower, upper}, {{{0, 0, 0}, {0, 0, 1}}});
    check("交叉的长条曲面（交换顺序）", {upper, lower}, {{{0, 0, 1}, {0, 0, 0}}});
    check("穿过曲面的曲线边", {through, upper}, {{{2, 7, 3}, {2, 7, 3}}});
}

void CheckInvalidTargets()
{
    const std::vector<std::vector<MeasureTarget>> inputs = {
        {}, {V(NearCorner), V(FarCorner), V(NearCorner)}, {V(NearCorner), Pick(EntityKind::Edge, 1000)}};
    for (const auto& targets : inputs) {
        const Measurement result = Measure(kModel, targets);
        if (!result.targets.empty() || !result.values.empty() || result.span) {
            Fail("不该出现的输入", "结果");
        }
    }
}

// 圆和圆弧的最小、最大距离用的模型。每个对象一个零件，序号就是零件序号，坐标直接是世界坐标
class RoundModel {
public:
    // 圆弧从 start 起绕 axis 按右手方向转 sweep；polyline 是折线点，可以没有
    MeasureTarget arc(const Vector& center, const Vector& axis, double radius, double sweep, const Vector& start,
                      const Vector& end, const Vector& picked, const std::vector<Vector>& polyline = {})
    {
        ModelPart part;
        EdgeGeometry edge = makeEdge(CurveKind::Circle, center, axis, radius, radius * sweep);
        edge.startVertex = 0;
        edge.endVertex = 1;
        part.geometry.vertices = {start, end};
        for (const Vector& point : polyline) {
            part.geometry.edgePoints.push_back(edge.pointCount++);
            for (const double coordinate : point) {
                part.mesh.positions.push_back(static_cast<float>(coordinate));
            }
        }
        part.geometry.edges = {edge};
        return add(std::move(part), EntityKind::Edge, picked);
    }
    MeasureTarget circle(const Vector& center, const Vector& axis, double radius, const Vector& picked = {})
    {
        ModelPart part;
        part.geometry.edges = {makeEdge(CurveKind::Circle, center, axis, radius, 2 * kPi * radius)};
        return add(std::move(part), EntityKind::Edge, picked);
    }
    MeasureTarget line(const Vector& origin, const Vector& axis, const Vector& picked = {})
    {
        ModelPart part;
        part.geometry.edges = {makeEdge(CurveKind::Line, origin, axis, 0, 1)};
        return add(std::move(part), EntityKind::Edge, picked);
    }
    MeasureTarget plane(const Vector& origin, const Vector& normal, const Vector& picked = {})
    {
        ModelPart part;
        part.geometry.faces = {{SurfaceKind::Plane, 0, origin, normal}};
        return add(std::move(part), EntityKind::Face, picked);
    }
    MeasureTarget cylinder(const Vector& origin, const Vector& axis, double radius, const Vector& picked = {})
    {
        ModelPart part;
        part.geometry.faces = {{SurfaceKind::Cylinder, 0, origin, axis, radius}};
        return add(std::move(part), EntityKind::Face, picked);
    }
    MeasureTarget vertex(const Vector& point)
    {
        ModelPart part;
        part.geometry.vertices = {point};
        return add(std::move(part), EntityKind::Vertex, point);
    }

    LoadedModel model;

private:
    static EdgeGeometry makeEdge(CurveKind kind, const Vector& origin, const Vector& axis, double radius,
                                 double length)
    {
        EdgeGeometry edge;
        edge.kind = kind;
        edge.origin = origin;
        edge.axis = axis;
        edge.radius = radius;
        edge.length = length;
        return edge;
    }
    MeasureTarget add(ModelPart part, EntityKind kind, const Vector& picked)
    {
        part.instances = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
        model.parts.push_back(std::move(part));
        return {{model.parts.size() - 1, 0, kind, 0}, picked};
    }
};

Vector Unit(const Vector& a)
{
    const double length = std::hypot(a[0], a[1], a[2]);
    return {a[0] / length, a[1] / length, a[2] / length};
}

bool IsClose(const Vector& a, const Vector& b)
{
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) < 1e-6;
}

// 最小或最大距离：两个端点、由它们得到的数值、顺序，以及后面几项。span 为空时应当没有距离
void CompareMode(const char* title, const RoundModel& rounds, const std::vector<MeasureTarget>& targets,
                 DistanceMode mode, const std::optional<std::array<Vector, 2>>& span,
                 const std::vector<MeasuredValue>& others)
{
    const Measurement result = Measure(rounds.model, targets, mode);
    const Quantity quantity = mode == DistanceMode::Minimum ? Q::MinimumDistance : Q::MaximumDistance;
    const std::vector<MeasuredValue> expected = span ? Between(quantity, *span, others) : others;
    bool isSame = result.hasDistanceModes && result.span.has_value() == span.has_value()
                  && result.values.size() == expected.size();
    for (std::size_t i = 0; isSame && i < expected.size(); ++i) {
        const MeasuredValue& value = result.values[i];
        isSame = value.quantity == expected[i].quantity && value.target == expected[i].target
                 && !value.isApproximate && std::abs(value.value - expected[i].value) < 1e-6;
    }
    if (isSame && span) {
        isSame = IsClose((*result.span)[0], (*span)[0]) && IsClose((*result.span)[1], (*span)[1]);
    }
    if (!isSame) {
        Fail(title, mode == DistanceMode::Minimum ? "最小距离" : "最大距离");
        for (const MeasuredValue& value : result.values) {
            std::printf("  实际：%d %.12g（对象 %d）\n", int(value.quantity), value.value, value.target);
        }
        if (result.span) {
            const auto& [a, b] = *result.span;
            std::printf("  端点：(%.9g, %.9g, %.9g)，(%.9g, %.9g, %.9g)\n", a[0], a[1], a[2], b[0], b[1], b[2]);
        }
    }
}

void ExpectMode(const char* title, const RoundModel& rounds, const std::vector<MeasureTarget>& targets,
                DistanceMode mode, const std::array<Vector, 2>& span, const std::vector<MeasuredValue>& others)
{
    CompareMode(title, rounds, targets, mode, span, others);
}

// 直线或平面穿过圆：没有最小距离，其余照旧
void ExpectNoMinimum(const char* title, const RoundModel& rounds, const std::vector<MeasureTarget>& targets,
                     const std::vector<MeasuredValue>& others)
{
    CompareMode(title, rounds, targets, DistanceMode::Minimum, std::nullopt, others);
}

// 没有三种距离可选：三种 mode 的结果都与 Center 相同
void ExpectOnlyCenter(const char* title, const LoadedModel& model, const std::vector<MeasureTarget>& targets)
{
    const Measurement center = Measure(model, targets);
    for (const DistanceMode mode : {DistanceMode::Center, DistanceMode::Minimum, DistanceMode::Maximum}) {
        const Measurement result = Measure(model, targets, mode);
        bool isSame = !result.hasDistanceModes && result.span == center.span && !result.values.empty()
                      && result.values.size() == center.values.size();
        for (std::size_t i = 0; isSame && i < result.values.size(); ++i) {
            isSame = result.values[i].quantity == center.values[i].quantity
                     && result.values[i].value == center.values[i].value;
        }
        if (!isSame) {
            Fail(title, "只有中心距离时的结果");
        }
    }
}

constexpr DistanceMode kMinimum = DistanceMode::Minimum;
constexpr DistanceMode kMaximum = DistanceMode::Maximum;

std::vector<MeasuredValue> Diameters(double first, double second)
{
    return {{Q::Diameter, first, 1, false}, {Q::Diameter, second, 2, false}};
}

void CheckCircleDistances()
{
    RoundModel m;
    const Vector up = {0, 0, 1};
    // 半径没有加减对、端点不在连心线上、交换对象后端点没有跟着换
    const MeasureTarget small = m.circle({6, 8, 0}, up, 2);
    const MeasureTarget large = m.circle({0, 0, 0}, up, 3);
    ExpectMode("共面的圆", m, {large, small}, kMinimum, {{{1.8, 2.4, 0}, {4.8, 6.4, 0}}}, Diameters(6, 4));
    ExpectMode("共面的圆", m, {large, small}, kMaximum, {{{-1.8, -2.4, 0}, {7.2, 9.6, 0}}}, Diameters(6, 4));
    ExpectMode("共面的圆（交换顺序）", m, {small, large}, kMinimum, {{{4.8, 6.4, 0}, {1.8, 2.4, 0}}},
               Diameters(4, 6));
    // 默认仍是中心距，只多一个标志
    const Measurement center = Measure(m.model, {large, small});
    if (!center.hasDistanceModes || center.values[0].quantity != Q::CenterDistance
        || std::abs(center.values[0].value - 10) > kTolerance) {
        Fail("共面的圆", "默认的中心距离");
    }
    // 相交的圆照常给 0，不能当成“穿过”而没有距离
    const MeasureTarget crossing = m.circle({5, 0, 0}, up, 4, {3, 0.1, 0});
    ExpectMode("相交的圆", m, {m.circle({0, 0, 0}, up, 3, {3, 0.1, 0}), crossing}, kMinimum,
               {{{1.8, 2.4, 0}, {1.8, 2.4, 0}}}, Diameters(6, 8));

    // 处处并列时端点没有跟着命中点走：转到各个方位，包括相差很小的两处。
    // 整圆的参数从 +Y 起，在它两侧时端点曾经吸到 +Y 上
    const Vector c = {123.4, 56.7, 8.9};
    for (const double angle : {kPi / 2 - 1e-4, kPi / 2, kPi / 2 + 1e-4, 0.0, 1.0, 1.0001, 3.0, 5.5}) {
        const Vector direction = {std::cos(angle), std::sin(angle), 0};
        const auto at = [&](double along, double z) {
            return Vector{c[0] + along * direction[0], c[1] + along * direction[1], c[2] + z};
        };
        const MeasureTarget lower = m.circle(c, up, 3, at(3, 0));
        ExpectMode("同轴的圆", m, {lower, m.circle(at(0, 7), up, 5, at(5, 7))}, kMinimum, {{at(3, 0), at(5, 7)}},
                   Diameters(6, 10));
        ExpectMode("同轴的圆", m, {lower, m.circle(at(0, 7), up, 5, at(-5, 7))}, kMaximum,
                   {{at(3, 0), at(-5, 7)}}, Diameters(6, 10));
        for (const DistanceMode mode : {kMinimum, kMaximum}) {
            ExpectMode("圆与平行的平面", m, {lower, m.plane({9, 9, c[2] - 2}, up, at(3, -2))}, mode,
                       {{at(3, 0), at(3, -2)}}, {{Q::Diameter, 6, 1, false}});
            // 轴线穿过的是圆心，不是圆周，要有最小距离
            ExpectMode("圆与自己的轴线", m, {lower, m.line({c[0], c[1], 4}, up, c)}, mode, {{at(3, 0), c}},
                       {{Q::Diameter, 6, 1, false}});
        }
        // 圆柱面的截面过对象 1 的命中点，端点在两个圆柱面上
        const std::vector<MeasuredValue> others = {{Q::Angle, 0, 0, false}, {Q::Diameter, 4, 1, false},
                                                   {Q::Diameter, 6, 2, false}};
        const MeasureTarget shaft = m.cylinder(at(0, 1), up, 2, at(2, 5));
        ExpectMode("同轴的圆柱面", m, {shaft, m.cylinder(c, {0, 0, -1}, 3, at(3, 8))}, kMinimum,
                   {{at(2, 5), at(3, 5)}}, others);
        ExpectMode("同轴的圆柱面", m, {shaft, m.cylinder(c, {0, 0, -1}, 3, at(-3, 8))}, kMaximum,
                   {{at(2, 5), at(-3, 5)}}, others);
        // 文件里的舍入误差让两个圆偏心 1e-7，仍算处处并列。端点的连线转过的角度不超过 1e-7 量级
        ExpectMode("几乎同轴的圆", m, {lower, m.circle({c[0] + 1e-7, c[1], c[2] + 7}, up, 5, at(5, 7))}, kMinimum,
                   {{at(3, 0), at(5, 7)}}, Diameters(6, 10));
    }

    // 只有一段并列，而且跨过整圆的参数起点（+Y）
    const auto onRing = [&c](double radius, double degrees) {
        const double angle = degrees * kPi / 180;
        return Vector{c[0] + radius * std::cos(angle), c[1] + radius * std::sin(angle), c[2]};
    };
    ExpectMode("圆与同心的圆弧", m,
               {m.circle(c, up, 3, onRing(3, 89.5)),
                m.arc(c, up, 5, kPi / 2, onRing(5, 89), onRing(5, 179), onRing(5, 89.5))},
               kMinimum, {{onRing(3, 89.5), onRing(5, 89.5)}}, Diameters(6, 10));

    // 大圆上的取样间隔（0.23）跨过整个小圆，沿大圆找会停在另一个局部最小值，多出 5.6e-5。
    // 没有手算值，与沿小圆两千万份的取样对比
    const Vector rim = {-10.060981, -299.834590, 0.001372};
    const Measurement tiny = Measure(
        m.model, {m.circle({0, 0, 0}, up, 300, rim),
                  m.circle(rim, Unit({-0.239635, -0.353629, -0.904169}), 0.0967879, rim)}, kMinimum);
    if (tiny.values.empty() || std::abs(tiny.values[0].value - 0.0219883659) > 1e-6) {
        Fail("大圆与很小的圆", "最小距离");
    }

    // 平行的圆柱面当成轴线算了，或者截面取错了高度
    const MeasureTarget first = m.cylinder({0, 0, 1}, up, 2, {2, 0, 5});
    const MeasureTarget second = m.cylinder({6, 8, 50}, {0, 0, -1}, 3, {9, 8, -20});
    const std::vector<MeasuredValue> others = {{Q::Angle, 0, 0, false}, {Q::Diameter, 4, 1, false},
                                               {Q::Diameter, 6, 2, false}};
    ExpectMode("平行的圆柱面", m, {first, second}, kMinimum, {{{1.2, 1.6, 5}, {4.2, 5.6, 5}}}, others);
    ExpectMode("平行的圆柱面", m, {first, second}, kMaximum, {{{-1.2, -1.6, 5}, {7.8, 10.4, 5}}}, others);
    ExpectOnlyCenter("不平行的圆柱面", m.model, {first, m.cylinder({6, 8, 0}, {1, 0, 0}, 3)});
}

void CheckExtendedDistances()
{
    RoundModel m;
    const std::vector<MeasuredValue> diameter = {{Q::Diameter, 6, 1, false}};
    const MeasureTarget circle = m.circle({0, 0, 0}, {0, 0, 1}, 3, {0, 3, 0});
    const MeasureTarget point = m.vertex({6, 8, 0});
    ExpectMode("圆与顶点", m, {circle, point}, kMinimum, {{{1.8, 2.4, 0}, {6, 8, 0}}}, diameter);
    ExpectMode("圆与顶点", m, {circle, point}, kMaximum, {{{-1.8, -2.4, 0}, {6, 8, 0}}}, diameter);

    // 直线边只有 1 长，最近处在它的延长线上：没有按无限延伸算时会错
    const MeasureTarget skew = m.line({50, 6, 4}, {1, 0, 0});
    ExpectMode("圆与直线", m, {circle, skew}, kMinimum, {{{0, 3, 0}, {0, 6, 4}}}, diameter);
    ExpectMode("圆与直线", m, {circle, skew}, kMaximum, {{{0, -3, 0}, {0, 6, 4}}}, diameter);
    ExpectMode("直线与圆（交换顺序）", m, {skew, circle}, kMinimum, {{{0, 6, 4}, {0, 3, 0}}},
               {{Q::Diameter, 6, 2, false}});
    // 穿过和相切都没有最小距离，最大距离不受影响
    const MeasureTarget through = m.line({50, 1, 0}, {1, 0, 0});
    ExpectNoMinimum("穿过圆的直线", m, {circle, through}, diameter);
    ExpectMode("穿过圆的直线", m, {circle, through}, kMaximum, {{{0, -3, 0}, {0, 1, 0}}}, diameter);
    ExpectNoMinimum("与圆相切的直线", m, {circle, m.line({50, 3, 0}, {1, 0, 0})}, diameter);

    const MeasureTarget tilted = m.plane({0, 0, 6.25}, {0.6, 0, 0.8});
    ExpectMode("圆与倾斜的平面", m, {circle, tilted}, kMinimum, {{{3, 0, 0}, {4.92, 0, 2.56}}}, diameter);
    ExpectMode("圆与倾斜的平面", m, {circle, tilted}, kMaximum, {{{-3, 0, 0}, {1.08, 0, 5.44}}}, diameter);
    const MeasureTarget wall = m.plane({1, 0, 0}, {1, 0, 0});
    ExpectNoMinimum("穿过圆的平面", m, {circle, wall}, diameter);
    ExpectMode("穿过圆的平面", m, {circle, wall}, kMaximum, {{{-3, 0, 0}, {1, 0, 0}}}, diameter);
}

void CheckArcDistances()
{
    RoundModel m;
    // 腰形孔两端的半圆弧，同一段弧的几种写法。当成整圆或转向反了时，最小距离是 6 而不是 10
    const double r = 2;
    const double c = std::sqrt(2.0);
    const Vector top = {0, r, 0};
    const Vector bottom = {0, -r, 0};
    const Vector up = {0, 0, 1};
    const Vector down = {0, 0, -1};
    const std::vector<Vector> polyline = {top, {-c, c, 0}, {-r, 0, 0}, {-c, -c, 0}, bottom};
    const Vector picked = {-c, c, 0};
    const std::array<MeasureTarget, 4> lefts = {
        m.arc({0, 0, 0}, up, r, kPi, top, bottom, picked),
        m.arc({0, 0, 0}, up, r, kPi, top, bottom, picked, polyline),
        m.arc({0, 0, 0}, down, r, kPi, bottom, top, picked, polyline), // 起点和轴线都反过来，仍是同一段
        m.arc({0, 0, 0}, down, r, kPi, top, bottom, picked, polyline), // 转向不符合约定，靠折线纠正
    };
    const std::array<const char*, 4> titles = {"没有折线的半圆弧", "半圆弧", "反过来写的半圆弧", "转向靠折线纠正的半圆弧"};
    const auto right = [&](const Vector& at) {
        return m.arc({10, 0, 0}, up, r, kPi, {10, -r, 0}, {10, r, 0}, at);
    };
    for (std::size_t i = 0; i < lefts.size(); ++i) {
        // 上下两组端点并列，按命中点取
        ExpectMode(titles[i], m, {lefts[i], right({10 + c, c, 0})}, kMinimum, {{top, {10, r, 0}}}, Diameters(4, 4));
        ExpectMode(titles[i], m, {lefts[i], right({12, -1.9, 0})}, kMinimum, {{bottom, {10, -r, 0}}},
                   Diameters(4, 4));
        ExpectMode(titles[i], m, {lefts[i], right({12, 0, 0})}, kMaximum, {{{-r, 0, 0}, {12, 0, 0}}},
                   Diameters(4, 4));
    }

    // 四分之一圆弧。直线穿过的是补全的整圆，没有穿过这段弧，要有最小距离
    const auto quarter = [&m](const Vector& at) {
        return m.arc({0, 0, 0}, {0, 0, 1}, 5, kPi / 2, {5, 0, 0}, {0, 5, 0}, at);
    };
    const MeasureTarget diagonal = m.line({0, 0, 0}, {std::sqrt(0.5), -std::sqrt(0.5), 0});
    const std::vector<MeasuredValue> diameter = {{Q::Diameter, 10, 1, false}};
    ExpectMode("圆弧与直线", m, {quarter({4.9, 1, 0}), diagonal}, kMinimum, {{{5, 0, 0}, {2.5, -2.5, 0}}}, diameter);
    ExpectMode("圆弧与直线", m, {quarter({1, 4.9, 0}), diagonal}, kMinimum, {{{0, 5, 0}, {-2.5, 2.5, 0}}}, diameter);

    // 两组端点并列，但文件里的舍入误差让离命中点远的那组短了 1e-8
    ExpectMode("差一点并列的端点", m,
               {m.arc({0, 0, 0}, up, r, kPi, top, bottom, picked),
                m.arc({10, 0, 0}, up, r, kPi, {10 - 1e-8, -r, 0}, {10, r, 0}, {10 + c, c, 0})},
               kMinimum, {{top, {10, r, 0}}}, Diameters(4, 4));
    // 极值挨着对应点跳变的地方时会漏掉。一种是对应点从圆弧的一端跳到另一端；没有手算值，与两千万份的取样对比
    const MeasureTarget nearGap = m.arc({298.501250, 405, -29.950025}, Unit({0.000598, -0.999982, 0.005960}), 300, 6,
                                        {598.241947, 405.253556, -17.482070}, {}, {});
    const MeasureTarget narrowGap = m.arc({0, 0, 0}, up, 400, 6.278185, {-0.999999, 399.998750, 0}, {}, {});
    const Measurement gap = Measure(m.model, {nearGap, narrowGap}, kMinimum);
    if (gap.values.empty() || std::abs(gap.values[0].value - 5.0985973553) > 1e-6) {
        Fail("缺口很窄的圆弧", "最小距离");
    }
    // 两段弧相交在离端点 0.01 处，圆弧 1 往前一个取样间隔就越过 0.2 宽的缺口，对应点已经换到另一端
    const double crossing = 0.01 / 400;
    const Vector radial = {std::cos(crossing), std::sin(crossing), 0};
    const double flat = std::cos(0.35);
    const Vector ahead = {flat * radial[1], -flat * radial[0], std::sin(0.35)};
    const Vector meeting = {400 * radial[0], 400 * radial[1], 0};
    const auto onCrossing = [&](double angle) {
        Vector point;
        for (int i = 0; i < 3; ++i) {
            point[i] = meeting[i] + 300 * ((1 - std::cos(angle)) * radial[i] + std::sin(angle) * ahead[i]);
        }
        return point;
    };
    const double beginning = -(4000 * 6.0 / 8192 + 0.03 / 300); // 交点在一个取样点后面 0.03 处
    const double openSweep = 2 * kPi - 0.2 / 400;
    ExpectMode("在缺口旁相交的圆弧", m,
               {m.arc({700 * radial[0], 700 * radial[1], 0},
                      {-radial[1] * ahead[2], radial[0] * ahead[2], radial[1] * ahead[0] - radial[0] * ahead[1]}, 300,
                      6, onCrossing(beginning), onCrossing(beginning + 6), meeting),
                m.arc({0, 0, 0}, up, 400, openSweep, {400, 0, 0},
                      {400 * std::cos(openSweep), 400 * std::sin(openSweep), 0}, meeting)},
               kMinimum, {{meeting, meeting}}, Diameters(600, 800));
    // 另一种是圆弧 1 穿过圆弧 2 的轴线（z 轴），对应点跳到圆的对面。圆弧 1 在 nearest 处垂直于连线并向外弯，
    // 往前 0.17 刚穿过轴线就结束，两个取样点之间是 0.24
    const Vector nearest = {-0.05, 0, 300};
    const Vector facing = {-1000, 0, 0};
    const Vector outward = Unit({nearest[0] - facing[0], 0, nearest[2]});
    const Vector along = {outward[2], 0, -outward[0]}; // 在 nearest 处前进的方向
    const auto onArc = [&](double angle) {
        Vector point;
        for (int i = 0; i < 3; ++i) {
            point[i] = nearest[i] + 1000 * ((1 - std::cos(angle)) * outward[i] + std::sin(angle) * along[i]);
        }
        return point;
    };
    const Vector center = onArc(kPi / 2);
    const Vector turning = {0, -1, 0};
    const double last = std::asin(0.05 / (1000 * along[0]));
    ExpectMode("穿过对方轴线的圆弧", m,
               {m.arc({center[0] - 1000 * along[0], 0, center[2] - 1000 * along[2]}, turning, 1000, 2, onArc(last - 2),
                      onArc(last), nearest),
                m.arc({0, 0, 0}, up, 1000, 1, {-1000 * std::cos(0.5), 1000 * std::sin(0.5), 0},
                      {-1000 * std::cos(0.5), -1000 * std::sin(0.5), 0}, facing)},
               kMinimum, {{nearest, facing}}, Diameters(2000, 2000));

    // 极值离圆弧的端点只有 0.0005，距离几乎一样：不是并列，不能因为命中点靠近端点就取端点
    const Vector tip = {5 * std::cos(1e-4), -5 * std::sin(1e-4), 0};
    ExpectMode("极值靠近端点的圆弧", m, {m.arc({0, 0, 0}, up, 5, 1, tip, {5 * std::cos(1 - 1e-4), 5 * std::sin(1 - 1e-4), 0}, tip),
                                          m.vertex({8, 0, 0})},
               kMinimum, {{{5, 0, 0}, {8, 0, 0}}}, diameter);

    // 镜像、放大 2 倍再平移的实例：转向在世界坐标里反了时，端点会落到另一侧
    ModelPart& part = m.model.parts[quarter({}).entity.part];
    part.geometry.vertices.push_back({8, 6, 0});
    part.instances = {{-2, 0, 0, 30, 0, 2, 0, 7, 0, 0, 2, -1}};
    const std::size_t index = m.model.parts.size() - 1;
    const std::vector<MeasureTarget> mirrored = {{{index, 0, EntityKind::Edge, 0}, {}},
                                                 {{index, 0, EntityKind::Vertex, 2}, {}}};
    ExpectMode("镜像的圆弧", m, mirrored, kMinimum, {{{22, 13, -1}, {14, 19, -1}}}, {{Q::Diameter, 20, 1, false}});
    ExpectMode("镜像的圆弧", m, mirrored, kMaximum, {{{30, 17, -1}, {14, 19, -1}}}, {{Q::Diameter, 20, 1, false}});

    // 圆弧不可用时整对只给中心距离
    const MeasureTarget circle = m.circle({20, 0, 0}, up, 1);
    const auto broken = [&m](std::int32_t start, std::int32_t end, const Vector& startPoint) {
        const MeasureTarget target = m.arc({0, 0, 0}, {0, 0, 1}, 5, kPi / 2, startPoint, {0, 5, 0}, {});
        m.model.parts.back().geometry.edges[0].startVertex = start;
        m.model.parts.back().geometry.edges[0].endVertex = end;
        return target;
    };
    const std::array<MeasureTarget, 5> unusable = {broken(kNoVertex, 1, {5, 0, 0}), broken(0, kNoVertex, {5, 0, 0}),
                                                   broken(0, 2, {5, 0, 0}), broken(0, 1, {4, 0, 0}),
                                                   broken(0, 1, {5, 0, 1})};
    for (const MeasureTarget& arc : unusable) {
        ExpectOnlyCenter("端点不可用的圆弧", m.model, {circle, arc});
    }
    // 没有解析基准的对象。近似距离要用到圆边的折线，借用曲线边的
    LoadedModel withPolyline = kModel;
    withPolyline.parts[0].geometry.edges[Circle].pointCount = 3;
    ExpectOnlyCenter("圆边与曲面", withPolyline, {E(Circle), F(FreeSurface)});
    ExpectOnlyCenter("圆边与曲线边", withPolyline, {E(FreeCurve), E(Circle)});
}

// 既不共面也不平行的圆、圆弧没有手算值，与两边各取 kSteps 份的蛮力搜索对比
void CheckSkewRounds()
{
    constexpr int kSteps = 4000;
    const Vector axis = {1.0 / 3, 2.0 / 3, 2.0 / 3};
    const Vector u = {2.0 / 3, 1.0 / 3, -2.0 / 3};
    const Vector v = {-2.0 / 3, 2.0 / 3, -1.0 / 3}; // axis × u
    const auto lower = [](double angle) { return Vector{10 * std::cos(angle), 10 * std::sin(angle), 0}; };
    const auto upper = [&](double angle) {
        const double x = 7 * std::cos(angle);
        const double y = 7 * std::sin(angle);
        return Vector{9 + x * u[0] + y * v[0], 4 + x * u[1] + y * v[1], 12 + x * u[2] + y * v[2]};
    };
    RoundModel m;
    const auto check = [&](const char* title, const std::vector<MeasureTarget>& targets, double lowerSweep,
                           double upperSweep) {
        std::vector<Vector> others;
        for (int k = 0; k <= kSteps; ++k) {
            others.push_back(upper(upperSweep * k / kSteps));
        }
        double least = 1e300;
        double most = 0.0;
        for (int i = 0; i <= kSteps; ++i) {
            const Vector a = lower(lowerSweep * i / kSteps);
            for (const Vector& b : others) {
                const double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
                const double squared = x * x + y * y + z * z;
                least = std::min(least, squared);
                most = std::max(most, squared);
            }
        }
        // 取样只会偏大（最小）或偏小（最大），偏差不超过 1e-4
        const Measurement minimum = Measure(m.model, targets, kMinimum);
        const Measurement maximum = Measure(m.model, targets, kMaximum);
        const double below = std::sqrt(least) - minimum.values.at(0).value;
        const double above = maximum.values.at(0).value - std::sqrt(most);
        if (!(below > -1e-9 && below < 1e-4 && above > -1e-9 && above < 1e-4)) {
            Fail(title, "与密集取样的对比");
            std::printf("  最小差 %g，最大差 %g\n", below, above);
        }
    };
    check("斜的两个圆", {m.circle({0, 0, 0}, {0, 0, 1}, 10), m.circle({9, 4, 12}, axis, 7)}, 2 * kPi, 2 * kPi);
    check("斜的两段圆弧",
          {m.arc({0, 0, 0}, {0, 0, 1}, 10, 4, lower(0), lower(4), {}),
           m.arc({9, 4, 12}, axis, 7, 2, upper(0), upper(2), {})}, 4, 2);
}

} // namespace

int main()
{
    CheckSingleTargets();
    CheckPairs();
    CheckParallelLimit();
    CheckTransformedInstance();
    CheckNearestInsideMesh();
    CheckInvalidTargets();
    CheckCircleDistances();
    CheckExtendedDistances();
    CheckArcDistances();
    CheckSkewRounds();
    std::puts(g_isPassed ? "通过" : "未通过");
    return g_isPassed ? 0 : 1;
}
