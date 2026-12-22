#include "core/mesh_file.h"

#include <utility>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

#include <BRepLib_ToolTriangulatedShape.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Trsf.hxx>

namespace {

constexpr char kMagic[8] = {'S', 'T', 'P', 'V', 'M', 'E', 'S', 'H'};
constexpr std::uint32_t kFormat = 1;

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "网格文件按小端直接写出内存内容");

struct FaceMesh {
    occ::handle<Poly_Triangulation> triangulation; // 可能为空
    gp_Trsf placement;
    bool reversed = false;
};

template <typename T>
void WriteValues(std::ofstream& file, const std::vector<T>& values)
{
    file.write(reinterpret_cast<const char*>(values.data()),
               static_cast<std::streamsize>(values.size() * sizeof(T)));
}

void AppendVector(std::vector<float>& values, const gp_XYZ& vector)
{
    values.push_back(static_cast<float>(vector.X()));
    values.push_back(static_cast<float>(vector.Y()));
    values.push_back(static_cast<float>(vector.Z()));
}

} // namespace

MeshFileStats WriteMeshFile(const TopoDS_Shape& shape, const std::filesystem::path& path)
{
    MeshFileStats stats;
    std::vector<FaceMesh> faces;
    std::uint64_t vertexCount = 0;
    std::uint64_t triangleCount = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        const TopoDS_Face& face = TopoDS::Face(explorer.Current());
        FaceMesh mesh;
        TopLoc_Location location;
        mesh.triangulation = BRep_Tool::Triangulation(face, location);
        mesh.placement = location.Transformation();
        mesh.reversed = face.Orientation() == TopAbs_REVERSED;
        if (mesh.triangulation.IsNull()) {
            ++stats.facesWithoutMesh;
        } else {
            BRepLib_ToolTriangulatedShape::ComputeNormals(face, mesh.triangulation);
            vertexCount += mesh.triangulation->NbNodes();
            triangleCount += mesh.triangulation->NbTriangles();
        }
        faces.push_back(mesh);
    }
    // 顶点序号和三角形序号都用 uint32
    constexpr std::uint64_t kMaxCount = std::numeric_limits<std::uint32_t>::max();
    if (vertexCount > kMaxCount || triangleCount > kMaxCount || faces.size() > kMaxCount) {
        throw std::runtime_error("网格过大，超出文件格式上限");
    }

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(kMagic, sizeof(kMagic));
    WriteValues(file,
                std::vector<std::uint32_t>{kFormat,
                                           static_cast<std::uint32_t>(vertexCount),
                                           static_cast<std::uint32_t>(triangleCount),
                                           static_cast<std::uint32_t>(faces.size())});

    // 分三遍逐面写出，避免为整个零件再攒一份顶点数组
    std::vector<float> coordinates;
    for (const FaceMesh& mesh : faces) {
        coordinates.clear();
        const int count = mesh.triangulation.IsNull() ? 0 : mesh.triangulation->NbNodes();
        for (int i = 1; i <= count; ++i) {
            AppendVector(coordinates,
                         mesh.triangulation->Node(i).Transformed(mesh.placement).XYZ());
        }
        WriteValues(file, coordinates);
    }
    for (const FaceMesh& mesh : faces) {
        coordinates.clear();
        const int count = mesh.triangulation.IsNull() ? 0 : mesh.triangulation->NbNodes();
        for (int i = 1; i <= count; ++i) {
            const gp_XYZ normal =
                mesh.triangulation->Normal(i).Transformed(mesh.placement).XYZ();
            AppendVector(coordinates, mesh.reversed ? normal.Reversed() : normal);
        }
        WriteValues(file, coordinates);
    }

    std::vector<std::uint32_t> indices;
    std::vector<std::uint32_t> faceRanges;
    std::uint32_t firstVertex = 0;
    std::uint32_t firstTriangle = 0;
    for (const FaceMesh& mesh : faces) {
        indices.clear();
        const int count = mesh.triangulation.IsNull() ? 0 : mesh.triangulation->NbTriangles();
        // 位置变换含镜像时绕向也会颠倒
        const bool flip = mesh.reversed != (mesh.placement.VectorialPart().Determinant() < 0.0);
        for (int i = 1; i <= count; ++i) {
            int a = 0, b = 0, c = 0;
            mesh.triangulation->Triangle(i).Get(a, b, c);
            if (flip) {
                std::swap(b, c);
            }
            indices.push_back(firstVertex + a - 1);
            indices.push_back(firstVertex + b - 1);
            indices.push_back(firstVertex + c - 1);
        }
        WriteValues(file, indices);
        faceRanges.push_back(firstTriangle);
        faceRanges.push_back(static_cast<std::uint32_t>(count));
        firstTriangle += count;
        if (!mesh.triangulation.IsNull()) {
            firstVertex += mesh.triangulation->NbNodes();
        }
    }
    WriteValues(file, faceRanges);

    stats.fileBytes = static_cast<std::uint64_t>(file.tellp());
    file.close();
    if (!file) {
        throw std::runtime_error("写网格文件失败：" + path.u8string());
    }
    stats.triangles = static_cast<std::uint32_t>(triangleCount);
    return stats;
}
