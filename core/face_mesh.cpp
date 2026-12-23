#include "core/face_mesh.h"

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

#include <BRepLib_ToolTriangulatedShape.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

namespace {

void AppendVector(std::vector<float>& values, const gp_XYZ& vector)
{
    values.push_back(static_cast<float>(vector.X()));
    values.push_back(static_cast<float>(vector.Y()));
    values.push_back(static_cast<float>(vector.Z()));
}

} // namespace

ShapeFaceMeshes CollectFaceMeshes(const TopoDS_Shape& shape)
{
    ShapeFaceMeshes result;
    std::uint64_t vertexCount = 0;
    std::uint64_t triangleCount = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        const TopoDS_Face& face = TopoDS::Face(explorer.Current());
        FaceMesh mesh;
        TopLoc_Location location;
        mesh.triangulation = BRep_Tool::Triangulation(face, location);
        mesh.placement = location.Transformation();
        mesh.reversed = face.Orientation() == TopAbs_REVERSED;
        if (!mesh.triangulation.IsNull()) {
            BRepLib_ToolTriangulatedShape::ComputeNormals(face, mesh.triangulation);
            vertexCount += mesh.VertexCount();
            triangleCount += mesh.TriangleCount();
        }
        result.faces.push_back(mesh);
    }
    // 顶点序号和三角形序号都用 uint32
    constexpr std::uint64_t kMaxCount = std::numeric_limits<std::uint32_t>::max();
    if (vertexCount > kMaxCount || triangleCount > kMaxCount || result.faces.size() > kMaxCount) {
        throw std::runtime_error("网格过大，超出文件格式上限");
    }
    result.vertexCount = static_cast<std::uint32_t>(vertexCount);
    result.triangleCount = static_cast<std::uint32_t>(triangleCount);
    return result;
}

void AppendPositions(const FaceMesh& mesh, std::vector<float>& values)
{
    const int count = mesh.VertexCount();
    for (int i = 1; i <= count; ++i) {
        AppendVector(values, mesh.triangulation->Node(i).Transformed(mesh.placement).XYZ());
    }
}

void AppendNormals(const FaceMesh& mesh, std::vector<float>& values)
{
    const int count = mesh.VertexCount();
    for (int i = 1; i <= count; ++i) {
        const gp_XYZ normal = mesh.triangulation->Normal(i).Transformed(mesh.placement).XYZ();
        AppendVector(values, mesh.reversed ? normal.Reversed() : normal);
    }
}

void AppendIndices(const FaceMesh& mesh,
                   std::uint32_t firstVertex,
                   std::vector<std::uint32_t>& values)
{
    const int count = mesh.TriangleCount();
    // 位置变换含镜像时绕向也会颠倒
    const bool flip = mesh.reversed != (mesh.placement.VectorialPart().Determinant() < 0.0);
    for (int i = 1; i <= count; ++i) {
        int a = 0, b = 0, c = 0;
        mesh.triangulation->Triangle(i).Get(a, b, c);
        if (flip) {
            std::swap(b, c);
        }
        values.push_back(firstVertex + a - 1);
        values.push_back(firstVertex + b - 1);
        values.push_back(firstVertex + c - 1);
    }
}

MeshData ExtractMesh(const TopoDS_Shape& shape)
{
    const ShapeFaceMeshes source = CollectFaceMeshes(shape);
    MeshData result;
    result.positions.reserve(std::size_t{3} * source.vertexCount);
    result.normals.reserve(std::size_t{3} * source.vertexCount);
    result.indices.reserve(std::size_t{3} * source.triangleCount);
    result.faces.reserve(source.faces.size());

    std::uint32_t firstVertex = 0;
    std::uint32_t firstTriangle = 0;
    for (const FaceMesh& mesh : source.faces) {
        AppendPositions(mesh, result.positions);
        AppendNormals(mesh, result.normals);
        AppendIndices(mesh, firstVertex, result.indices);
        const std::uint32_t triangles = static_cast<std::uint32_t>(mesh.TriangleCount());
        result.faces.push_back({firstTriangle, triangles});
        firstTriangle += triangles;
        firstVertex += static_cast<std::uint32_t>(mesh.VertexCount());
    }
    return result;
}
