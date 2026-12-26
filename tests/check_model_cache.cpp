// 检查缓存文件的读写：写入再读回逐字段相同，截短和损坏的文件读出来是空，自相矛盾的模型写不出去。
// 参数是放临时文件的目录。不依赖 OpenCASCADE。
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/utf8_args.h"
#include "core/model_cache.h"

namespace {

// 两个零件（其中一个有多个面，含没有网格的面）、一个失败零件和两级装配树。
// 底板有面颜色和实例颜色，销钉都没有
LoadedModel MakeModel()
{
    ModelPart plate;
    plate.name = u8"底板";
    plate.mesh.positions = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 2, 0, 0, 2, 1, 0};
    plate.mesh.normals = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0};
    plate.mesh.indices = {0, 1, 2, 0, 2, 3, 1, 4, 5};
    plate.mesh.faces = {{0, 2}, {2, 0}, {2, 1}};
    plate.bbox = {0, 0, 0, 2, 1, 0};
    plate.instances = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {0, -1, 0, 5, 1, 0, 0, 6, 0, 0, 1, 7}};
    plate.faceColors = {{128, 64, 191, 255}, {}, {1, 2, 3, 255}};
    plate.instanceColors = {{}, {250, 0, 5, 255}};
    plate.meshIsClosed = true; // 销钉保持 false
    PartGeometry& geometry = plate.geometry;
    geometry.faces = {{SurfaceKind::Plane, 0, {0, 0, 0}, {0, 0, 1}, 0, 0},
                      {SurfaceKind::Cone, 0, {1, 2, 3}, {0, 1, 0}, 4.5, -0.25},
                      {}};
    geometry.edges = {{CurveKind::Line, 0, 1, 0, 2, 0, {0, 0, 0}, {1, 0, 0}, 0, 1},
                      {CurveKind::Circle, 1, 1, 2, 3, 0, {0.5, 0, 0}, {0, 0, 1}, 0.5, 3.125},
                      {}};
    geometry.vertices = {{0, 0, 0}, {1, 0, 0.1}};
    geometry.edgePoints = {0, 1, 1, 2, 5};
    geometry.faceEdgeStarts = {0, 2, 2, 5};
    geometry.faceEdges = {1, 0, 2, 0, 1};

    ModelPart pin;
    pin.name = u8"销钉";
    pin.mesh.positions = {0, 0, 0, 0.5f, 0, 0, 0, 0.5f, 0};
    pin.mesh.normals = {0, 0, -1, 0, 0, -1, 0, 0, -1};
    pin.mesh.indices = {0, 2, 1};
    pin.mesh.faces = {{0, 1}};
    pin.bbox = {0, 0, 0, 0.5, 0.5, 0};
    pin.geometry.faces = {{}}; // 没有边和顶点
    pin.geometry.faceEdgeStarts = {0, 0};
    pin.instances = {{1, 0, 0, -3, 0, 1, 0, 0.25, 0, 0, 1, 1e-3}};

    LoadedModel model;
    model.parts = {plate, pin};
    model.bbox = {-3, 0, 0, 5, 8, 7};
    model.facesWithoutMesh = 3;
    model.failedParts = {u8"坏零件"};
    model.nodes = {{u8"总装", -1, -1, -1, 1},
                   {u8"左侧", 0, -1, -1, 1},
                   {u8"底板", 1, 0, 0, 1},
                   {"", 0, -1, -1, 1},
                   {u8"销钉", 3, 1, 0, 1},
                   {u8"底板", 0, 0, 1, 2}};
    return model;
}

bool SameFaces(const std::vector<MeshFaceRange>& a, const std::vector<MeshFaceRange>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
        return x.firstTriangle == y.firstTriangle && x.triangleCount == y.triangleCount;
    });
}

// 两个结构里没有填充，可以按字节比较
template <typename T>
bool SameBytes(const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() == b.size()
           && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

bool SameGeometry(const PartGeometry& a, const PartGeometry& b)
{
    return SameBytes(a.faces, b.faces) && SameBytes(a.edges, b.edges) && a.vertices == b.vertices
           && a.edgePoints == b.edgePoints && a.faceEdgeStarts == b.faceEdgeStarts
           && a.faceEdges == b.faceEdges;
}

bool SameNodes(const std::vector<AssemblyNode>& a, const std::vector<AssemblyNode>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
        return x.name == y.name && x.parent == y.parent && x.part == y.part
               && x.instance == y.instance && x.occurrence == y.occurrence;
    });
}

bool SameModel(const LoadedModel& a, const LoadedModel& b)
{
    const auto samePart = [](const ModelPart& p, const ModelPart& q) {
        return p.name == q.name && p.mesh.positions == q.mesh.positions
               && p.mesh.normals == q.mesh.normals && p.mesh.indices == q.mesh.indices
               && SameFaces(p.mesh.faces, q.mesh.faces) && p.bbox == q.bbox
               && p.instances == q.instances && p.faceColors == q.faceColors
               && p.instanceColors == q.instanceColors && p.meshIsClosed == q.meshIsClosed
               && SameGeometry(p.geometry, q.geometry);
    };
    return std::equal(a.parts.begin(), a.parts.end(), b.parts.begin(), b.parts.end(), samePart)
           && a.bbox == b.bbox && a.facesWithoutMesh == b.facesWithoutMesh
           && a.failedParts == b.failedParts && SameNodes(a.nodes, b.nodes);
}

std::vector<char> ReadBytes(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// 把 bytes 写到 path 后读缓存，应返回空
bool IsRejected(const std::filesystem::path& path, const std::vector<char>& bytes, const char* title)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file) {
        std::printf("错误：写不了测试文件（%s）\n", title);
        return false;
    }
    if (ReadModelCache(path)) {
        std::printf("错误：%s的缓存被读出来了\n", title);
        return false;
    }
    return true;
}

// 写 model 应抛出 std::logic_error，而且不留下文件
bool IsNotWritten(const std::filesystem::path& path, const LoadedModel& model, const char* title)
{
    try {
        WriteModelCache(model, path);
    } catch (const std::logic_error&) {
        if (!std::filesystem::exists(path)) {
            return true;
        }
    }
    std::printf("错误：%s的模型被写成了缓存\n", title);
    return false;
}

bool Check(const std::filesystem::path& directory)
{
    // 目录名用中文，且事先不存在时由写入方建立
    const std::filesystem::path cacheFile =
        directory / std::filesystem::u8path(u8"缓存") / "model.stepcache";
    const LoadedModel model = MakeModel();
    WriteModelCache(model, cacheFile);
    const std::optional<LoadedModel> loaded = ReadModelCache(cacheFile);
    if (!loaded || !SameModel(model, *loaded)) {
        std::puts("错误：读回的模型与写入的不同");
        return false;
    }
    if (ReadModelCacheBounds(cacheFile) != model.bbox
        || ReadModelCacheBounds(cacheFile.parent_path() / "missing.stepcache")) {
        std::puts("错误：只读包围盒的结果不对");
        return false;
    }

    const std::vector<char> original = ReadBytes(cacheFile);
    const std::filesystem::path damagedFile = cacheFile.parent_path() / "damaged.stepcache";

    std::vector<char> bytes(original.begin(), original.end() - 5);
    if (!IsRejected(damagedFile, bytes, "截短")) {
        return false;
    }

    // 按内容找到第一个零件的序号数组，把首个序号改成刚好超界的顶点数
    const std::vector<std::uint32_t>& indices = model.parts[0].mesh.indices;
    const char* pattern = reinterpret_cast<const char*>(indices.data());
    bytes = original;
    const auto found = std::search(
        bytes.begin(), bytes.end(), pattern, pattern + indices.size() * sizeof(std::uint32_t));
    if (found == bytes.end()) {
        std::puts("错误：缓存文件里找不到顶点序号");
        return false;
    }
    const std::uint32_t outOfRange =
        static_cast<std::uint32_t>(model.parts[0].mesh.positions.size() / 3);
    std::memcpy(&*found, &outOfRange, sizeof(outOfRange));
    if (!IsRejected(damagedFile, bytes, "顶点序号超界")) {
        return false;
    }

    // 以下按固定偏移改，布局见 model_cache.cpp 开头：头部 80 字节，长度表里每个零件 48 字节、
    // 每个失败零件 4 字节、每个节点 20 字节
    const auto isRejectedWith = [&](std::size_t offset, std::uint32_t value, const char* title) {
        bytes = original;
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
        return IsRejected(damagedFile, bytes, title);
    };
    constexpr std::size_t kLastNode = 80 + 2 * 48 + 4 + 5 * 20;
    // 数据段从第一个零件开始：名称 6，包围盒 48，6 个顶点，3 个三角形，3 个面，2 个实例和各种颜色，然后是几何参数
    constexpr std::size_t kFaces = kLastNode + 20 + 6 + 48 + 6 * 24 + 3 * 12 + 3 * 8 + 2 * 96 + 5 * 4;
    constexpr std::size_t kEdges = kFaces + 3 * 72;
    constexpr std::size_t kEdgePoints = kEdges + 3 * 88 + 2 * 24;
    constexpr std::size_t kFaceEdges = kEdgePoints + 5 * 4 + 4 * 4;
    if (!isRejectedWith(80 + 4, 0xFFFFFFFF, "顶点数巨大")
        || !isRejectedWith(kLastNode + 12, 2, "叶子指向不存在的实例")
        || !isRejectedWith(kLastNode + 4, 1, "子树不连续")
        || !isRejectedWith(80 + 28, 3, "标志的保留位不为 0")
        || !isRejectedWith(kFaces, 6, "曲面种类超出范围")
        || !isRejectedWith(kEdges, 3, "曲线种类超出范围")
        || !isRejectedWith(kEdges + 4, static_cast<std::uint32_t>(-2), "边的端点序号为 -2")
        || !isRejectedWith(kEdgePoints, 6, "折线点的顶点序号超界")
        || !isRejectedWith(kFaceEdges, 3, "面的边表里序号超界")) {
        return false;
    }
    // 第一个零件有 3 个面、2 个实例。面颜色数改成 2、实例颜色数改成 3，文件大小不变，只有个数的核对能发现
    bytes = original;
    const std::uint32_t faceColorCount = 2;
    const std::uint32_t instanceColorCount = 3;
    std::memcpy(bytes.data() + 80 + 20, &faceColorCount, sizeof(faceColorCount));
    std::memcpy(bytes.data() + 80 + 24, &instanceColorCount, sizeof(instanceColorCount));
    if (!IsRejected(damagedFile, bytes, "颜色个数与面数、实例数不符")) {
        return false;
    }

    const std::filesystem::path unwrittenFile = cacheFile.parent_path() / "unwritten.stepcache";
    LoadedModel invalid = model;
    invalid.nodes[5].parent = 1;
    if (!IsNotWritten(unwrittenFile, invalid, "子树不连续")) {
        return false;
    }
    invalid = model;
    invalid.parts[0].faceColors.pop_back();
    return IsNotWritten(unwrittenFile, invalid, "面颜色少一个");
}

} // namespace

int main()
{
    const std::vector<std::string> args = Utf8CommandLineArgs();
    if (args.size() != 2) {
        std::fputs("用法：check_model_cache <临时目录>\n", stderr);
        return 2;
    }
    try {
        const bool isPassed = Check(std::filesystem::u8path(args[1]));
        std::puts(isPassed ? "通过" : "未通过");
        return isPassed ? 0 : 1;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
}
