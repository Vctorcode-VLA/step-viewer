// 检查测量用的几何参数：各面、各边的参数与它们自己的网格相符，尺寸与造型时的数值相同。
// 参数是 tests/samples/small_assembly.step。
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <gp.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>

#include "common/utf8_args.h"
#include "core/part_processing.h"

namespace {

using Vec = std::array<double, 3>;

Vec Subtract(const Vec& a, const Vec& b)
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

double Dot(const Vec& a, const Vec& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

double Length(const Vec& a)
{
    return std::sqrt(Dot(a, a));
}

// 点到直线的距离，axis 是单位向量
double DistanceToLine(const Vec& point, const Vec& origin, const Vec& axis)
{
    const Vec offset = Subtract(point, origin);
    const double along = Dot(offset, axis);
    return Length(Subtract(offset, {along * axis[0], along * axis[1], along * axis[2]}));
}

Vec Cross(const Vec& a, const Vec& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

Vec MeshPoint(const MeshData& mesh, std::uint32_t vertex)
{
    const float* p = &mesh.positions[std::size_t{3} * vertex];
    return {p[0], p[1], p[2]};
}

double DistanceToSurface(const Vec& point, const FaceGeometry& face)
{
    const double along = Dot(Subtract(point, face.origin), face.axis); // 球面用不到
    const double fromAxis = DistanceToLine(point, face.origin, face.axis);
    switch (face.kind) {
    case SurfaceKind::Plane:
        return std::abs(along);
    case SurfaceKind::Cylinder:
        return std::abs(fromAxis - face.radius);
    case SurfaceKind::Cone:
        return std::abs(fromAxis - (face.radius + along * std::tan(face.secondary)))
               * std::cos(face.secondary);
    case SurfaceKind::Sphere:
        return std::abs(Length(Subtract(point, face.origin)) - face.radius);
    case SurfaceKind::Torus:
        return std::abs(std::hypot(fromAxis - face.radius, along) - face.secondary);
    default:
        return 0.0; // 其他曲面没有参数可核对
    }
}

bool FacesMatchMesh(const ModelPart& part, double tolerance)
{
    const MeshData& mesh = part.mesh;
    if (part.geometry.faces.size() != mesh.faces.size()) {
        std::puts("错误：几何参数的面数与网格不同");
        return false;
    }
    for (std::size_t i = 0; i < mesh.faces.size(); ++i) {
        const std::size_t begin = std::size_t{3} * mesh.faces[i].firstTriangle;
        const std::size_t end = begin + std::size_t{3} * mesh.faces[i].triangleCount;
        for (std::size_t k = begin; k < end; ++k) {
            const double distance =
                DistanceToSurface(MeshPoint(mesh, mesh.indices[k]), part.geometry.faces[i]);
            if (!(distance <= tolerance)) {
                std::printf("错误：第 %zu 个面的网格离它的曲面 %g\n", i + 1, distance);
                return false;
            }
        }
    }
    return true;
}

bool FaceEdgesAreValid(const PartGeometry& geometry)
{
    const std::vector<std::uint32_t>& starts = geometry.faceEdgeStarts;
    if (starts.size() != geometry.faces.size() + 1 || starts.front() != 0
        || starts.back() != geometry.faceEdges.size()
        || !std::is_sorted(starts.begin(), starts.end())) {
        std::puts("错误：面的边表的起点不对");
        return false;
    }
    for (std::size_t i = 0; i < geometry.faces.size(); ++i) {
        std::vector<std::uint32_t> edges(geometry.faceEdges.begin() + starts[i],
                                         geometry.faceEdges.begin() + starts[i + 1]);
        std::sort(edges.begin(), edges.end());
        if (std::adjacent_find(edges.begin(), edges.end()) != edges.end()
            || (!edges.empty() && edges.back() >= geometry.edges.size())) {
            std::printf("错误：第 %zu 个面的边表有重复或越界的序号\n", i + 1);
            return false;
        }
    }
    return true;
}

// 圆弧是不是从 start 起绕 axis 按右手方向转 length ÷ radius 到 end，折线都落在这段弧上（见 EdgeGeometry）。
// 测量按这条约定取弧的范围，方向反了就会算到补全的另一段弧上
bool ArcFollowsConvention(const EdgeGeometry& edge, const Vec& start, const Vec& end,
                          const std::vector<Vec>& points, double tolerance)
{
    const double fullTurn = 2.0 * std::acos(-1.0);
    const double sweep = edge.length / edge.radius;
    const Vec toStart = Subtract(start, edge.origin);
    const Vec side = Cross(edge.axis, toStart);
    const auto angleOf = [&](const Vec& point) {
        const Vec offset = Subtract(point, edge.origin);
        const double angle = std::atan2(Dot(offset, side), Dot(offset, toStart));
        return angle < 0.0 ? angle + fullTurn : angle;
    };
    const double angleTolerance = tolerance / edge.radius;
    return std::abs(angleOf(end) - sweep) <= angleTolerance
           && std::all_of(points.begin(), points.end(), [&](const Vec& point) {
                  const double angle = angleOf(point);
                  return angle <= sweep + angleTolerance || angle >= fullTurn - angleTolerance;
              });
}

bool IsArc(const EdgeGeometry& edge)
{
    return edge.kind == CurveKind::Circle && edge.startVertex != edge.endVertex;
}

bool EdgesMatchPolylines(const ModelPart& part, double tolerance)
{
    const PartGeometry& geometry = part.geometry;
    for (std::size_t i = 0; i < geometry.edges.size(); ++i) {
        const EdgeGeometry& edge = geometry.edges[i];
        if (edge.pointCount == 0) {
            continue;
        }
        std::vector<Vec> points;
        for (std::uint32_t k = 0; k < edge.pointCount; ++k) {
            points.push_back(MeshPoint(part.mesh, geometry.edgePoints.at(edge.firstPoint + k)));
        }
        const Vec& start = geometry.vertices.at(edge.startVertex);
        const Vec& end = geometry.vertices.at(edge.endVertex);
        const auto isAt = [tolerance](const Vec& a, const Vec& b) {
            return Length(Subtract(a, b)) <= tolerance;
        };
        if (!(isAt(points.front(), start) && isAt(points.back(), end))
            && !(isAt(points.front(), end) && isAt(points.back(), start))) {
            std::printf("错误：第 %zu 条边的折线两端不在它的端点上\n", i + 1);
            return false;
        }
        if (IsArc(edge) && !ArcFollowsConvention(edge, start, end, points, tolerance)) {
            std::printf("错误：第 %zu 条边是圆弧，起点、转向和弧长与折线不符\n", i + 1);
            return false;
        }
        for (const Vec& point : points) {
            if (edge.kind == CurveKind::Line
                && !(DistanceToLine(point, edge.origin, edge.axis) <= tolerance)) {
                std::printf("错误：第 %zu 条边的折线不在它的直线上\n", i + 1);
                return false;
            }
        }
    }
    return true;
}

bool GeometryMatchesMesh(const LoadedModel& model)
{
    for (const ModelPart& part : model.parts) {
        const std::array<double, 6>& b = part.bbox;
        // 网格顶点是 float，不能要求完全落在曲面上
        const double tolerance = 1e-4 * std::hypot(b[3] - b[0], b[4] - b[1], b[5] - b[2]);
        if (!FacesMatchMesh(part, tolerance) || !FaceEdgesAreValid(part.geometry)
            || !EdgesMatchPolylines(part, tolerance)) {
            std::printf("  零件“%s”\n", part.name.c_str());
            return false;
        }
    }
    return true;
}

struct Counts {
    std::array<int, 6> faces = {}; // 按 SurfaceKind
    int withoutPolyline = 0;       // 没有折线的边，点选不到
};

Counts PrintCounts(const char* title, const LoadedModel& model)
{
    std::array<int, 6> faces = {};
    std::array<int, 3> edges = {};
    std::size_t vertices = 0;
    int withoutPolyline = 0;
    for (const ModelPart& part : model.parts) {
        for (const FaceGeometry& face : part.geometry.faces) {
            ++faces.at(static_cast<std::size_t>(face.kind));
        }
        for (const EdgeGeometry& edge : part.geometry.edges) {
            ++edges.at(static_cast<std::size_t>(edge.kind));
            withoutPolyline += edge.pointCount == 0;
        }
        vertices += part.geometry.vertices.size();
    }
    std::printf("%s：平面 %d，圆柱 %d，圆锥 %d，球 %d，圆环 %d，其他曲面 %d；"
                "直线 %d，圆 %d，其他曲线 %d，没有折线的边 %d；顶点 %zu\n",
                title, faces[0], faces[1], faces[2], faces[3], faces[4], faces[5],
                edges[0], edges[1], edges[2], withoutPolyline, vertices);
    return {faces, withoutPolyline};
}

// 上面几项核对遇到没有折线的边、归成“其他”的曲面都直接放过，所以个数要另外核对：
// 取折线时用错了位置，所有的边都会没有折线；现造的曲面读不出来，半角和半径的核对就落空
bool CountsAreExpected(const Counts& sample, const Counts& primitives, const LoadedModel& primitiveModel)
{
    const auto count = [&](SurfaceKind kind) { return primitives.faces[static_cast<std::size_t>(kind)]; };
    if (sample.withoutPolyline != 0 || primitives.withoutPolyline != 0) {
        std::puts("错误：有的边没有折线");
        return false;
    }
    if (primitiveModel.parts.size() != 4 || count(SurfaceKind::Cone) != 2
        || count(SurfaceKind::Sphere) != 1 || count(SurfaceKind::Torus) != 1) {
        std::puts("错误：现造的圆锥、球、圆环没有都读成对应的曲面");
        return false;
    }
    return true;
}

// 缺了四分之一的圆环形平面：外圈 270 度的弧在环里正向使用，内圈的反向使用，两条弧的轴线相同
TopoDS_Shape MakeRingSector()
{
    const gp_Circ outer(gp::XOY(), 10.0);
    const gp_Circ inner(gp::XOY(), 6.0);
    const gp_Pnt outerStart(10.0, 0.0, 0.0);
    const gp_Pnt outerEnd(0.0, -10.0, 0.0);
    const gp_Pnt innerStart(6.0, 0.0, 0.0);
    const gp_Pnt innerEnd(0.0, -6.0, 0.0);
    const TopoDS_Edge innerArc = BRepBuilderAPI_MakeEdge(inner, innerStart, innerEnd);
    BRepBuilderAPI_MakeWire wire(BRepBuilderAPI_MakeEdge(outer, outerStart, outerEnd),
                                 BRepBuilderAPI_MakeEdge(outerEnd, innerEnd),
                                 TopoDS::Edge(innerArc.Reversed()),
                                 BRepBuilderAPI_MakeEdge(innerStart, outerStart));
    return BRepBuilderAPI_MakeFace(gp_Pln(gp::XOY()), wire.Wire()).Shape();
}

// 每个扇环都要读出正向、反向使用的圆弧各一条，否则上面对转向的核对就落空
bool SectorsHaveBothOrientations(const SourceModel& source, const LoadedModel& model)
{
    for (std::size_t i = 0; i < source.parts.size(); ++i) {
        std::array<int, 2> uses = {}; // 正向、反向
        for (TopExp_Explorer edges(source.parts[i].shape, TopAbs_EDGE); edges.More(); edges.Next()) {
            if (BRepAdaptor_Curve(TopoDS::Edge(edges.Current())).GetType() == GeomAbs_Circle) {
                ++uses[edges.Current().Orientation() == TopAbs_REVERSED];
            }
        }
        const auto& edges = model.parts.at(i).geometry.edges;
        if (uses != std::array<int, 2>{1, 1} || std::count_if(edges.begin(), edges.end(), IsArc) != 2) {
            std::printf("错误：“%s”没有正向和反向使用的圆弧各一条\n", source.parts[i].name.c_str());
            return false;
        }
    }
    return true;
}

// 小样例的第 1 个零件，造型参数见 tools/make_test_assembly/main.cpp 的 MakeDrilledPlate
bool SizesMatchModeling(const LoadedModel& model)
{
    const auto part = std::find_if(model.parts.begin(), model.parts.end(), [](const ModelPart& p) {
        return p.name == "支架-0001";
    });
    if (part == model.parts.end()) {
        std::puts("错误：没有零件“支架-0001”");
        return false;
    }
    // 每个零件 2 个孔，第 1 个在孔所在的矩形（52 x 32）左半格的中心，半径是格宽 26 的 0.2 倍
    constexpr double kHoleX = -13.0;
    constexpr double kHoleRadius = 5.2;
    constexpr double kHeight = 8.0;
    constexpr double kTolerance = 1e-9;
    bool hasHole = false;
    std::vector<double> levels; // 垂直于 Z 的平面的高度，只有上下两个
    for (const FaceGeometry& face : part->geometry.faces) {
        if (face.kind == SurfaceKind::Plane && std::abs(face.axis[2]) > 0.5) {
            levels.push_back(face.origin[2]);
        }
        hasHole = hasHole
                  || (face.kind == SurfaceKind::Cylinder
                      && std::hypot(face.origin[0] - kHoleX, face.origin[1]) <= kTolerance
                      && std::abs(face.radius - kHoleRadius) <= kTolerance);
    }
    if (!hasHole) {
        std::puts("错误：没有与造型时位置和半径相同的孔");
        return false;
    }
    if (levels.size() != 2 || std::abs(std::abs(levels[0] - levels[1]) - kHeight) > kTolerance) {
        std::puts("错误：上下两个面的间距与造型时不同");
        return false;
    }
    return true;
}

} // namespace

int main()
{
    const std::vector<std::string> args = Utf8CommandLineArgs();
    if (args.size() != 2) {
        std::fputs("用法：check_part_geometry <small_assembly.step>\n", stderr);
        return 2;
    }
    try {
        const LoadedModel sample = LoadStepModel(std::filesystem::u8path(args[1]));
        const Counts sampleCounts = PrintCounts("小样例", sample);
        // 小样例里没有的曲面，两个圆锥的半角一负一正。形状带一个倾斜的位置，漏掉面和边的位置时对不上
        gp_Trsf placement;
        placement.SetRotation(gp_Ax1(gp_Pnt(7.0, -4.0, 3.0), gp_Dir(1.0, 2.0, 3.0)), 0.7);
        const TopLoc_Location location(placement);
        SourceModel source;
        source.parts = {
            {"上小下大的圆锥", BRepPrimAPI_MakeCone(10.0, 4.0, 12.0).Shape().Moved(location), {}, {}, {}},
            {"上大下小的圆锥", BRepPrimAPI_MakeCone(4.0, 10.0, 12.0).Shape().Moved(location), {}, {}, {}},
            {"球", BRepPrimAPI_MakeSphere(5.0).Shape().Moved(location), {}, {}, {}},
            {"圆环", BRepPrimAPI_MakeTorus(10.0, 3.0).Shape().Moved(location), {}, {}, {}},
        };
        const LoadedModel primitives = ProcessParts(source, {});
        const Counts primitiveCounts = PrintCounts("圆锥、球、圆环", primitives);

        // 圆弧的转向，位置不带镜像和带镜像
        gp_Trsf mirror;
        mirror.SetMirror(gp_Ax2(gp_Pnt(1.0, 2.0, 3.0), gp_Dir(1.0, 2.0, 3.0)));
        const TopoDS_Shape sector = MakeRingSector();
        SourceModel sectorSource;
        sectorSource.parts = {
            {"扇环", sector.Moved(location), {}, {}, {}},
            {"镜像的扇环", sector.Moved(TopLoc_Location(mirror)), {}, {}, {}},
        };
        const LoadedModel sectors = ProcessParts(sectorSource, {});
        const Counts sectorCounts = PrintCounts("扇环", sectors);
        if (sectorCounts.withoutPolyline != 0) {
            std::puts("错误：扇环有的边没有折线");
        }

        const bool isPassed = GeometryMatchesMesh(sample) && SizesMatchModeling(sample)
                              && GeometryMatchesMesh(primitives)
                              && CountsAreExpected(sampleCounts, primitiveCounts, primitives)
                              && sectorCounts.withoutPolyline == 0
                              && SectorsHaveBothOrientations(sectorSource, sectors)
                              && GeometryMatchesMesh(sectors);
        std::puts(isPassed ? "通过" : "未通过");
        return isPassed ? 0 : 1;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
}
