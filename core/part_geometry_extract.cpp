#include "core/part_geometry_extract.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <NCollection_IndexedMap.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <Standard_Failure.hxx>
#include <Standard_OutOfMemory.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>

namespace {

// 按 IsSame 去重：位置要相同，朝向不同算同一个。序号从 1 起
using ShapeMap = NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher>;

std::array<double, 3> ToArray(const gp_XYZ& vector)
{
    return {vector.X(), vector.Y(), vector.Z()};
}

template <typename Geometry>
void SetAxis(Geometry& geometry, const gp_Ax1& axis)
{
    geometry.origin = ToArray(axis.Location().XYZ());
    geometry.axis = ToArray(axis.Direction().XYZ());
}

// read() 的结果。几何内核报错时返回默认值（kind 为 Other），一个坏的面或边不影响整个零件；内存不足照旧抛出
template <typename Read>
auto ReadOrOther(const Read& read) -> decltype(read())
{
    try {
        return read();
    } catch (const Standard_OutOfMemory&) {
        throw;
    } catch (const Standard_Failure&) {
        return {};
    }
}

FaceGeometry ReadFace(const TopoDS_Face& face)
{
    const BRepAdaptor_Surface surface(face, false); // 参数已带上面的位置
    FaceGeometry result;
    switch (surface.GetType()) {
    case GeomAbs_Plane:
        SetAxis(result, surface.Plane().Axis());
        result.kind = SurfaceKind::Plane;
        break;
    case GeomAbs_Cylinder: {
        const gp_Cylinder cylinder = surface.Cylinder();
        SetAxis(result, cylinder.Axis());
        result.radius = cylinder.Radius();
        result.kind = SurfaceKind::Cylinder;
        break;
    }
    case GeomAbs_Cone: {
        const gp_Cone cone = surface.Cone();
        SetAxis(result, cone.Axis());
        result.radius = cone.RefRadius();
        result.secondary = cone.SemiAngle();
        result.kind = SurfaceKind::Cone;
        break;
    }
    case GeomAbs_Sphere: {
        const gp_Sphere sphere = surface.Sphere();
        result.origin = ToArray(sphere.Location().XYZ());
        result.radius = sphere.Radius();
        result.kind = SurfaceKind::Sphere;
        break;
    }
    case GeomAbs_Torus: {
        const gp_Torus torus = surface.Torus();
        SetAxis(result, torus.Axis());
        result.radius = torus.MajorRadius();
        result.secondary = torus.MinorRadius();
        result.kind = SurfaceKind::Torus;
        break;
    }
    default:
        break;
    }
    return result;
}

// 只填曲线的参数，不填端点和折线
EdgeGeometry ReadCurve(const TopoDS_Edge& edge)
{
    EdgeGeometry result;
    const BRepAdaptor_Curve curve(edge); // 参数已带上边的位置
    const double first = curve.FirstParameter();
    const double last = curve.LastParameter();
    switch (curve.GetType()) {
    case GeomAbs_Line: {
        const gp_Lin line = curve.Line();
        // 不直接用参数差：边的位置带缩放时两者不等
        SetAxis(result, line.Position());
        result.length = curve.Value(first).Distance(curve.Value(last));
        result.kind = CurveKind::Line;
        break;
    }
    case GeomAbs_Circle: {
        const gp_Circ circle = curve.Circle();
        SetAxis(result, circle.Axis());
        result.radius = circle.Radius();
        result.length = circle.Radius() * (last - first);
        result.kind = CurveKind::Circle;
        break;
    }
    default:
        break;
    }
    return result;
}

class GeometryExtractor {
public:
    PartGeometry Run(const TopoDS_Shape& shape, const ShapeFaceMeshes& meshFaces)
    {
        result_.faces.reserve(meshFaces.faces.size());
        result_.faceEdgeStarts.reserve(meshFaces.faces.size() + 1);
        result_.faceEdgeStarts.push_back(0);
        std::uint32_t firstMeshVertex = 0;
        // 与 CollectFaceMeshes 的遍历相同，所以第 i 个面对应 meshFaces.faces[i]
        for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
            const TopoDS_Face& face = TopoDS::Face(explorer.Current());
            const std::size_t faceIndex = result_.faces.size();
            result_.faces.push_back(ReadOrOther([&] { return ReadFace(face); }));
            AddFaceEdges(face, faceIndex, firstMeshVertex);
            result_.faceEdgeStarts.push_back(static_cast<std::uint32_t>(result_.faceEdges.size()));
            firstMeshVertex +=
                static_cast<std::uint32_t>(meshFaces.faces[faceIndex].VertexCount());
        }
        return std::move(result_);
    }

private:
    void AddFaceEdges(const TopoDS_Face& face, std::size_t faceIndex, std::uint32_t firstMeshVertex)
    {
        // 查折线时比较的是位置对象本身，所以必须用这里得到的 location
        TopLoc_Location location;
        const occ::handle<Poly_Triangulation> triangulation =
            BRep_Tool::Triangulation(face, location);
        for (TopExp_Explorer explorer(face, TopAbs_EDGE); explorer.More(); explorer.Next()) {
            const TopoDS_Edge& edge = TopoDS::Edge(explorer.Current());
            if (BRep_Tool::Degenerated(edge)) {
                continue;
            }
            const std::size_t edgeIndex = static_cast<std::size_t>(edgeNumbers_.Add(edge)) - 1;
            if (edgeIndex == result_.edges.size()) {
                AddEdge(edge);
            }
            if (lastFaces_[edgeIndex] == faceIndex) {
                continue; // 缝合边在同一个面里出现两次
            }
            lastFaces_[edgeIndex] = faceIndex;
            result_.faceEdges.push_back(static_cast<std::uint32_t>(edgeIndex));
            if (result_.edges[edgeIndex].pointCount == 0 && !triangulation.IsNull()) {
                AddPolyline(edge, triangulation, location, firstMeshVertex, result_.edges[edgeIndex]);
            }
        }
    }

    void AddEdge(const TopoDS_Edge& edge)
    {
        EdgeGeometry geometry = ReadOrOther([&] { return ReadCurve(edge); });
        TopoDS_Vertex first;
        TopoDS_Vertex last;
        TopExp::Vertices(edge, first, last);
        geometry.startVertex = VertexIndex(first);
        geometry.endVertex = VertexIndex(last);
        result_.edges.push_back(geometry);
        lastFaces_.push_back(kNoFace);
    }

    std::int32_t VertexIndex(const TopoDS_Vertex& vertex)
    {
        if (vertex.IsNull()) {
            return kNoVertex;
        }
        const std::size_t index = static_cast<std::size_t>(vertexNumbers_.Add(vertex)) - 1;
        if (index == result_.vertices.size()) {
            result_.vertices.push_back(ToArray(BRep_Tool::Pnt(vertex).XYZ()));
        }
        return static_cast<std::int32_t>(index);
    }

    // 边上没有对应这份三角剖分的折线时什么都不做，例如单独补划的面
    void AddPolyline(const TopoDS_Edge& edge,
                     const occ::handle<Poly_Triangulation>& triangulation,
                     const TopLoc_Location& location,
                     std::uint32_t firstMeshVertex,
                     EdgeGeometry& geometry)
    {
        const occ::handle<Poly_PolygonOnTriangulation> polygon =
            BRep_Tool::PolygonOnTriangulation(edge, triangulation, location);
        if (polygon.IsNull()) {
            return;
        }
        geometry.firstPoint = static_cast<std::uint32_t>(result_.edgePoints.size());
        geometry.pointCount = static_cast<std::uint32_t>(polygon->NbNodes());
        for (int i = 1; i <= polygon->NbNodes(); ++i) {
            result_.edgePoints.push_back(firstMeshVertex + polygon->Node(i) - 1);
        }
    }

    static constexpr std::size_t kNoFace = std::numeric_limits<std::size_t>::max();

    PartGeometry result_;
    ShapeMap edgeNumbers_;   // 序号减 1 就是 result_.edges 的序号
    ShapeMap vertexNumbers_; // 序号减 1 就是 result_.vertices 的序号
    std::vector<std::size_t> lastFaces_; // 各边最近一次出现在哪个面里，用来在面里去重
};

} // namespace

PartGeometry ExtractPartGeometry(const TopoDS_Shape& shape, const ShapeFaceMeshes& meshFaces)
{
    return GeometryExtractor().Run(shape, meshFaces);
}
