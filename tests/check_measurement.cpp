// 检查测量：每种对象单选时的尺寸、每两种基准之间的距离和夹角，以及结果的顺序。不依赖 OpenCASCADE。
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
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

} // namespace

int main()
{
    CheckSingleTargets();
    CheckPairs();
    CheckParallelLimit();
    CheckTransformedInstance();
    CheckNearestInsideMesh();
    CheckInvalidTargets();
    std::puts(g_isPassed ? "通过" : "未通过");
    return g_isPassed ? 0 : 1;
}
