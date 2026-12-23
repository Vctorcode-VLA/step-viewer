#include "core/mesh_file.h"

#include <fstream>
#include <stdexcept>
#include <vector>

#include "core/face_mesh.h"

namespace {

constexpr char kMagic[8] = {'S', 'T', 'P', 'V', 'M', 'E', 'S', 'H'};
constexpr std::uint32_t kFormat = 1;

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "网格文件按小端直接写出内存内容");

template <typename T>
void WriteValues(std::ofstream& file, const std::vector<T>& values)
{
    file.write(reinterpret_cast<const char*>(values.data()),
               static_cast<std::streamsize>(values.size() * sizeof(T)));
}

} // namespace

MeshFileStats WriteMeshFile(const TopoDS_Shape& shape, const std::filesystem::path& path)
{
    const ShapeFaceMeshes meshes = CollectFaceMeshes(shape);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(kMagic, sizeof(kMagic));
    WriteValues(file,
                std::vector<std::uint32_t>{kFormat,
                                           meshes.vertexCount,
                                           meshes.triangleCount,
                                           static_cast<std::uint32_t>(meshes.faces.size())});

    // 分三遍逐面写出，避免为整个零件再攒一份顶点数组
    std::vector<float> coordinates;
    for (const FaceMesh& mesh : meshes.faces) {
        coordinates.clear();
        AppendPositions(mesh, coordinates);
        WriteValues(file, coordinates);
    }
    for (const FaceMesh& mesh : meshes.faces) {
        coordinates.clear();
        AppendNormals(mesh, coordinates);
        WriteValues(file, coordinates);
    }

    std::vector<std::uint32_t> indices;
    std::vector<std::uint32_t> faceRanges;
    std::uint32_t firstVertex = 0;
    std::uint32_t firstTriangle = 0;
    for (const FaceMesh& mesh : meshes.faces) {
        indices.clear();
        AppendIndices(mesh, firstVertex, indices);
        WriteValues(file, indices);
        const std::uint32_t triangles = static_cast<std::uint32_t>(mesh.TriangleCount());
        faceRanges.push_back(firstTriangle);
        faceRanges.push_back(triangles);
        firstTriangle += triangles;
        firstVertex += static_cast<std::uint32_t>(mesh.VertexCount());
    }
    WriteValues(file, faceRanges);

    MeshFileStats stats;
    stats.fileBytes = static_cast<std::uint64_t>(file.tellp());
    file.close();
    if (!file) {
        throw std::runtime_error("写网格文件失败：" + path.u8string());
    }
    stats.triangles = meshes.triangleCount;
    return stats;
}
