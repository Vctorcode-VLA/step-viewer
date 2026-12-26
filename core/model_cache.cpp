// 缓存文件布局（小端）：
//   头部：8 字节标识 "STPVMODL"，uint32 格式号，uint32 零件数 P，uint32 失败零件数 Q，
//         uint32 节点数 N，uint64 facesWithoutMesh，float64 整体包围盒 x6
//   长度表：P 条 (uint32 名称字节数, uint32 顶点数 V, uint32 三角形数 T, uint32 面数 F, uint32 实例数 I,
//                 uint32 面颜色数 A（0 或 F）, uint32 实例颜色数 B（0 或 I），
//                 uint32 标志：位 0 是网格封闭（meshIsClosed），其余位为 0，
//                 uint32 边数 E，uint32 几何顶点数 K，uint32 折线点数 L，uint32 面的边表长度 R)，
//           然后 Q 个 uint32 失败零件的名称字节数，
//           然后 N 条 (uint32 名称字节数, int32 parent, int32 part, int32 instance, uint32 occurrence)
//   数据：每个零件依次是 名称，float64 包围盒 x6，float32 位置 x3V，float32 法向 x3V，
//         uint32 顶点序号 x3T，(uint32 首个三角形序号, uint32 三角形数) xF，float64 矩阵 x12I，
//         uint8 面颜色 x4A，uint8 实例颜色 x4B，
//         然后是几何参数（PartGeometry）：72 字节的 FaceGeometry xF，88 字节的 EdgeGeometry xE，
//         float64 几何顶点 x3K，uint32 折线点的顶点序号 xL，uint32 面的边表起点 x(F+1)，
//         uint32 面的边表 xR；
//         然后是 Q 个失败零件的名称，最后是 N 个节点的名称
// 所有长度都在数据之前，读的时候可以先核对文件大小，再按长度分配内存。
#include "core/model_cache.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace {

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "缓存文件按小端直接读写内存内容");

constexpr char kMagic[8] = {'S', 'T', 'P', 'V', 'M', 'O', 'D', 'L'};
constexpr char kTempExtension[] = ".cachetmp";
constexpr std::uint32_t kClosedMeshFlag = 1;

constexpr std::uint64_t kHeaderBytes =
    sizeof(kMagic) + 4 * sizeof(std::uint32_t) + sizeof(std::uint64_t) + 6 * sizeof(double);

struct PartLengths {
    std::uint32_t nameBytes = 0;
    std::uint32_t vertices = 0;
    std::uint32_t triangles = 0;
    std::uint32_t faces = 0;
    std::uint32_t instances = 0;
    std::uint32_t faceColors = 0;
    std::uint32_t instanceColors = 0;
    std::uint32_t flags = 0;
    std::uint32_t edges = 0;
    std::uint32_t geometryVertices = 0;
    std::uint32_t edgePoints = 0;
    std::uint32_t faceEdges = 0;
};

constexpr std::uint64_t kPartLengthsBytes = 12 * sizeof(std::uint32_t);
constexpr std::uint64_t kNodeBytes = 5 * sizeof(std::uint32_t); // 不含名称

// 这个零件在数据段里占的字节数。各长度是 32 位的，用 64 位计算不会溢出
std::uint64_t PartDataBytes(const PartLengths& lengths)
{
    return lengths.nameBytes + std::uint64_t{6} * sizeof(double)
           + std::uint64_t{lengths.vertices} * (6 * sizeof(float))
           + std::uint64_t{lengths.triangles} * (3 * sizeof(std::uint32_t))
           + std::uint64_t{lengths.faces} * (2 * sizeof(std::uint32_t))
           + std::uint64_t{lengths.instances} * (12 * sizeof(double))
           + (std::uint64_t{lengths.faceColors} + lengths.instanceColors) * sizeof(ColorBytes)
           + std::uint64_t{lengths.faces} * sizeof(FaceGeometry)
           + std::uint64_t{lengths.edges} * sizeof(EdgeGeometry)
           + std::uint64_t{lengths.geometryVertices} * (3 * sizeof(double))
           + (std::uint64_t{lengths.edgePoints} + (std::uint64_t{lengths.faces} + 1)
              + lengths.faceEdges)
                 * sizeof(std::uint32_t);
}

std::uint32_t CheckedCount(std::size_t count)
{
    if (count > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("模型过大，超出缓存格式上限");
    }
    return static_cast<std::uint32_t>(count);
}

// 颜色要么没有，要么与面、实例一一对应
bool HasValidColorCounts(const PartLengths& lengths)
{
    return (lengths.faceColors == 0 || lengths.faceColors == lengths.faces)
           && (lengths.instanceColors == 0 || lengths.instanceColors == lengths.instances);
}

// 几何参数的个数与 lengths 相符，序号都不越界。浮点数的值不核对：错了只影响显示的数字
bool HasValidGeometry(const PartGeometry& geometry, const PartLengths& lengths)
{
    const std::vector<std::uint32_t>& starts = geometry.faceEdgeStarts;
    if (geometry.faces.size() != lengths.faces || starts.size() != geometry.faces.size() + 1
        || starts.front() != 0 || starts.back() != geometry.faceEdges.size()
        || !std::is_sorted(starts.begin(), starts.end())) {
        return false;
    }
    const auto isValidVertex = [&geometry](std::int32_t vertex) {
        return vertex == kNoVertex
               || (vertex >= 0 && static_cast<std::size_t>(vertex) < geometry.vertices.size());
    };
    const auto isBelow = [](std::uint64_t limit) {
        return [limit](std::uint32_t index) { return index < limit; };
    };
    return std::all_of(geometry.faces.begin(), geometry.faces.end(),
                       [](const FaceGeometry& face) {
                           return face.kind <= SurfaceKind::Other && face.reserved == 0;
                       })
           && std::all_of(geometry.edges.begin(), geometry.edges.end(),
                          [&](const EdgeGeometry& edge) {
                              return edge.kind <= CurveKind::Other && edge.reserved == 0
                                     && isValidVertex(edge.startVertex)
                                     && isValidVertex(edge.endVertex)
                                     && std::uint64_t{edge.firstPoint} + edge.pointCount
                                            <= geometry.edgePoints.size();
                          })
           && std::all_of(geometry.edgePoints.begin(), geometry.edgePoints.end(),
                          isBelow(lengths.vertices))
           && std::all_of(geometry.faceEdges.begin(), geometry.faceEdges.end(),
                          isBelow(geometry.edges.size()));
}

// nodes 是否满足 LoadedModel::nodes 注释里的 5 条
bool HasValidNodes(const LoadedModel& model)
{
    const std::vector<AssemblyNode>& nodes = model.nodes;
    std::vector<std::int32_t> ancestors; // 上一个节点和它的各级上级，从远到近
    std::vector<std::size_t> nextInstance(model.parts.size(), 0);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const AssemblyNode& node = nodes[i];
        while (!ancestors.empty() && ancestors.back() != node.parent) {
            ancestors.pop_back();
        }
        if (node.parent != -1 && (ancestors.empty() || nodes[node.parent].part != -1)) {
            return false; // 第 1、2 条
        }
        ancestors.push_back(static_cast<std::int32_t>(i));

        if (node.part == -1) {
            // 先序排列里，不空的子装配后面紧跟它的第一个下级；每个子装配都如此，最后一定落到叶子上
            const bool hasChild =
                i + 1 < nodes.size() && nodes[i + 1].parent == static_cast<std::int32_t>(i);
            if (node.instance != -1 || !hasChild) {
                return false; // 第 3、5 条
            }
            continue;
        }
        if (node.part < 0 || static_cast<std::size_t>(node.part) >= model.parts.size()
            || node.instance < 0
            || static_cast<std::size_t>(node.instance) != nextInstance[node.part]) {
            return false; // 第 3、4 条
        }
        ++nextInstance[node.part];
    }
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        if (nextInstance[i] != model.parts[i].instances.size()) {
            return false; // 第 4 条：有实例没有叶子，或叶子多于实例
        }
    }
    return true;
}

PartLengths LengthsOf(const ModelPart& part)
{
    const MeshData& mesh = part.mesh;
    if (mesh.positions.size() % 3 != 0 || mesh.normals.size() != mesh.positions.size()
        || mesh.indices.size() % 3 != 0) {
        throw std::logic_error("零件网格的数组长度不自洽");
    }
    PartLengths lengths;
    lengths.nameBytes = CheckedCount(part.name.size());
    lengths.vertices = CheckedCount(mesh.positions.size() / 3);
    lengths.triangles = CheckedCount(mesh.indices.size() / 3);
    lengths.faces = CheckedCount(mesh.faces.size());
    lengths.instances = CheckedCount(part.instances.size());
    lengths.faceColors = CheckedCount(part.faceColors.size());
    lengths.instanceColors = CheckedCount(part.instanceColors.size());
    lengths.flags = part.meshIsClosed ? kClosedMeshFlag : 0;
    lengths.edges = CheckedCount(part.geometry.edges.size());
    lengths.geometryVertices = CheckedCount(part.geometry.vertices.size());
    lengths.edgePoints = CheckedCount(part.geometry.edgePoints.size());
    lengths.faceEdges = CheckedCount(part.geometry.faceEdges.size());
    if (!HasValidColorCounts(lengths)) {
        throw std::logic_error("零件颜色的个数与面数或实例数不符");
    }
    if (!HasValidGeometry(part.geometry, lengths)) {
        throw std::logic_error("零件的几何参数不自洽");
    }
    return lengths;
}

template <typename T>
void Write(std::ofstream& file, const T* values, std::size_t count)
{
    file.write(reinterpret_cast<const char*>(values),
               static_cast<std::streamsize>(count * sizeof(T)));
}

template <typename T>
void WriteValue(std::ofstream& file, T value)
{
    Write(file, &value, 1);
}

// 读不够时只置流的失败状态，由调用者在读完一段后检查
template <typename T>
void Read(std::ifstream& file, T* values, std::size_t count)
{
    file.read(reinterpret_cast<char*>(values), static_cast<std::streamsize>(count * sizeof(T)));
}

template <typename T>
T ReadValue(std::ifstream& file)
{
    T value = {};
    Read(file, &value, 1);
    return value;
}

void WriteContents(std::ofstream& file,
                   const LoadedModel& model,
                   const std::vector<PartLengths>& partLengths,
                   const std::vector<std::uint32_t>& failedNameBytes,
                   const std::vector<std::uint32_t>& nodeNameBytes)
{
    Write(file, kMagic, sizeof(kMagic));
    WriteValue(file, kModelCacheFormat);
    WriteValue(file, CheckedCount(model.parts.size()));
    WriteValue(file, CheckedCount(model.failedParts.size()));
    WriteValue(file, CheckedCount(model.nodes.size()));
    WriteValue(file, model.facesWithoutMesh);
    Write(file, model.bbox.data(), model.bbox.size());

    for (const PartLengths& lengths : partLengths) {
        WriteValue(file, lengths.nameBytes);
        WriteValue(file, lengths.vertices);
        WriteValue(file, lengths.triangles);
        WriteValue(file, lengths.faces);
        WriteValue(file, lengths.instances);
        WriteValue(file, lengths.faceColors);
        WriteValue(file, lengths.instanceColors);
        WriteValue(file, lengths.flags);
        WriteValue(file, lengths.edges);
        WriteValue(file, lengths.geometryVertices);
        WriteValue(file, lengths.edgePoints);
        WriteValue(file, lengths.faceEdges);
    }
    Write(file, failedNameBytes.data(), failedNameBytes.size());
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        const AssemblyNode& node = model.nodes[i];
        WriteValue(file, nodeNameBytes[i]);
        WriteValue(file, node.parent);
        WriteValue(file, node.part);
        WriteValue(file, node.instance);
        WriteValue(file, node.occurrence);
    }

    for (const ModelPart& part : model.parts) {
        Write(file, part.name.data(), part.name.size());
        Write(file, part.bbox.data(), part.bbox.size());
        Write(file, part.mesh.positions.data(), part.mesh.positions.size());
        Write(file, part.mesh.normals.data(), part.mesh.normals.size());
        Write(file, part.mesh.indices.data(), part.mesh.indices.size());
        for (const MeshFaceRange& face : part.mesh.faces) {
            WriteValue(file, face.firstTriangle);
            WriteValue(file, face.triangleCount);
        }
        for (const std::array<double, 12>& matrix : part.instances) {
            Write(file, matrix.data(), matrix.size());
        }
        Write(file, part.faceColors.data(), part.faceColors.size());
        Write(file, part.instanceColors.data(), part.instanceColors.size());
        const PartGeometry& geometry = part.geometry;
        Write(file, geometry.faces.data(), geometry.faces.size());
        Write(file, geometry.edges.data(), geometry.edges.size());
        Write(file, geometry.vertices.data(), geometry.vertices.size());
        Write(file, geometry.edgePoints.data(), geometry.edgePoints.size());
        Write(file, geometry.faceEdgeStarts.data(), geometry.faceEdgeStarts.size());
        Write(file, geometry.faceEdges.data(), geometry.faceEdges.size());
    }
    for (const std::string& name : model.failedParts) {
        Write(file, name.data(), name.size());
    }
    for (const AssemblyNode& node : model.nodes) {
        Write(file, node.name.data(), node.name.size());
    }
}

// 读一个零件的数据。序号越界时返回 false：界面会把网格直接交给显卡，点选和测量会直接用几何参数里的序号
bool ReadPart(std::ifstream& file, const PartLengths& lengths, ModelPart& part)
{
    part.name.resize(lengths.nameBytes);
    Read(file, part.name.data(), part.name.size());
    Read(file, part.bbox.data(), part.bbox.size());

    MeshData& mesh = part.mesh;
    mesh.positions.resize(std::size_t{3} * lengths.vertices);
    Read(file, mesh.positions.data(), mesh.positions.size());
    mesh.normals.resize(std::size_t{3} * lengths.vertices);
    Read(file, mesh.normals.data(), mesh.normals.size());
    mesh.indices.resize(std::size_t{3} * lengths.triangles);
    Read(file, mesh.indices.data(), mesh.indices.size());
    for (const std::uint32_t index : mesh.indices) {
        if (index >= lengths.vertices) {
            return false;
        }
    }

    mesh.faces.resize(lengths.faces);
    for (MeshFaceRange& face : mesh.faces) {
        face.firstTriangle = ReadValue<std::uint32_t>(file);
        face.triangleCount = ReadValue<std::uint32_t>(file);
        if (std::uint64_t{face.firstTriangle} + face.triangleCount > lengths.triangles) {
            return false;
        }
    }

    part.instances.resize(lengths.instances);
    for (std::array<double, 12>& matrix : part.instances) {
        Read(file, matrix.data(), matrix.size());
    }
    part.faceColors.resize(lengths.faceColors);
    Read(file, part.faceColors.data(), part.faceColors.size());
    part.instanceColors.resize(lengths.instanceColors);
    Read(file, part.instanceColors.data(), part.instanceColors.size());
    part.meshIsClosed = (lengths.flags & kClosedMeshFlag) != 0;

    PartGeometry& geometry = part.geometry;
    geometry.faces.resize(lengths.faces);
    Read(file, geometry.faces.data(), geometry.faces.size());
    geometry.edges.resize(lengths.edges);
    Read(file, geometry.edges.data(), geometry.edges.size());
    geometry.vertices.resize(lengths.geometryVertices);
    Read(file, geometry.vertices.data(), geometry.vertices.size());
    geometry.edgePoints.resize(lengths.edgePoints);
    Read(file, geometry.edgePoints.data(), geometry.edgePoints.size());
    geometry.faceEdgeStarts.resize(std::size_t{lengths.faces} + 1);
    Read(file, geometry.faceEdgeStarts.data(), geometry.faceEdgeStarts.size());
    geometry.faceEdges.resize(lengths.faceEdges);
    Read(file, geometry.faceEdges.data(), geometry.faceEdges.size());
    return static_cast<bool>(file) && HasValidGeometry(geometry, lengths);
}

} // namespace

void WriteModelCache(const LoadedModel& model, const std::filesystem::path& cacheFile)
{
    // 长度在建文件之前算好，模型不合格时什么都不写
    std::vector<PartLengths> partLengths;
    for (const ModelPart& part : model.parts) {
        partLengths.push_back(LengthsOf(part));
    }
    std::vector<std::uint32_t> failedNameBytes;
    for (const std::string& name : model.failedParts) {
        failedNameBytes.push_back(CheckedCount(name.size()));
    }
    std::vector<std::uint32_t> nodeNameBytes;
    for (const AssemblyNode& node : model.nodes) {
        nodeNameBytes.push_back(CheckedCount(node.name.size()));
    }
    // 不核对就会写出一个每次都被 ReadModelCache 拒绝的缓存
    if (!HasValidNodes(model)) {
        throw std::logic_error("装配树的节点不自洽");
    }

    std::error_code error;
    if (cacheFile.has_parent_path()) {
        std::filesystem::create_directories(cacheFile.parent_path(), error);
        if (error) {
            throw std::runtime_error("建缓存目录失败：" + error.message());
        }
    }

    // 两个实例可能同时写同一个缓存，临时文件名不能相同，否则会互相截断
    static std::atomic<unsigned> counter{0};
    std::filesystem::path tempFile = cacheFile;
    tempFile += "." + std::to_string(std::random_device{}()) + "-" + std::to_string(counter++)
                + kTempExtension;

    std::ofstream file(tempFile, std::ios::binary | std::ios::trunc);
    WriteContents(file, model, partLengths, failedNameBytes, nodeNameBytes);
    file.close();
    if (!file) {
        std::filesystem::remove(tempFile, error);
        throw std::runtime_error("写缓存文件失败");
    }

    std::filesystem::rename(tempFile, cacheFile, error);
    if (error) {
        const std::string reason = error.message();
        std::filesystem::remove(tempFile, error);
        throw std::runtime_error("缓存文件改名失败：" + reason);
    }
}

std::optional<LoadedModel> ReadModelCache(const std::filesystem::path& cacheFile)
{
    std::ifstream file(cacheFile, std::ios::binary | std::ios::ate);
    const std::streamoff end = file.tellg();
    if (!file || end < static_cast<std::streamoff>(kHeaderBytes)) {
        return std::nullopt;
    }
    const std::uint64_t fileBytes = static_cast<std::uint64_t>(end);
    file.seekg(0);

    char magic[sizeof(kMagic)] = {};
    Read(file, magic, sizeof(magic));
    const auto format = ReadValue<std::uint32_t>(file);
    if (!file || std::memcmp(magic, kMagic, sizeof(kMagic)) != 0 || format != kModelCacheFormat) {
        return std::nullopt;
    }
    const auto partCount = ReadValue<std::uint32_t>(file);
    const auto failedCount = ReadValue<std::uint32_t>(file);
    const auto nodeCount = ReadValue<std::uint32_t>(file);
    LoadedModel model;
    model.facesWithoutMesh = ReadValue<std::uint64_t>(file);
    Read(file, model.bbox.data(), model.bbox.size());

    // 长度表本身也要先确认装得下，免得损坏的零件数或节点数变成巨大的分配
    std::uint64_t expectedBytes = kHeaderBytes + partCount * kPartLengthsBytes
                                  + std::uint64_t{failedCount} * sizeof(std::uint32_t)
                                  + nodeCount * kNodeBytes;
    if (!file || expectedBytes > fileBytes) {
        return std::nullopt;
    }
    std::vector<PartLengths> partLengths(partCount);
    for (PartLengths& lengths : partLengths) {
        lengths.nameBytes = ReadValue<std::uint32_t>(file);
        lengths.vertices = ReadValue<std::uint32_t>(file);
        lengths.triangles = ReadValue<std::uint32_t>(file);
        lengths.faces = ReadValue<std::uint32_t>(file);
        lengths.instances = ReadValue<std::uint32_t>(file);
        lengths.faceColors = ReadValue<std::uint32_t>(file);
        lengths.instanceColors = ReadValue<std::uint32_t>(file);
        lengths.flags = ReadValue<std::uint32_t>(file);
        lengths.edges = ReadValue<std::uint32_t>(file);
        lengths.geometryVertices = ReadValue<std::uint32_t>(file);
        lengths.edgePoints = ReadValue<std::uint32_t>(file);
        lengths.faceEdges = ReadValue<std::uint32_t>(file);
        if (!HasValidColorCounts(lengths) || (lengths.flags & ~kClosedMeshFlag) != 0) {
            return std::nullopt;
        }
    }
    std::vector<std::uint32_t> failedNameBytes(failedCount);
    Read(file, failedNameBytes.data(), failedNameBytes.size());
    model.nodes.resize(nodeCount);
    std::vector<std::uint32_t> nodeNameBytes;
    nodeNameBytes.reserve(nodeCount);
    for (AssemblyNode& node : model.nodes) {
        nodeNameBytes.push_back(ReadValue<std::uint32_t>(file));
        node.parent = ReadValue<std::int32_t>(file);
        node.part = ReadValue<std::int32_t>(file);
        node.instance = ReadValue<std::int32_t>(file);
        node.occurrence = ReadValue<std::uint32_t>(file);
    }
    if (!file) {
        return std::nullopt;
    }

    // 每加一项就比较一次，累加值不会超出 64 位
    for (const PartLengths& lengths : partLengths) {
        const std::uint64_t bytes = PartDataBytes(lengths);
        if (bytes > fileBytes - expectedBytes) {
            return std::nullopt;
        }
        expectedBytes += bytes;
    }
    for (const std::vector<std::uint32_t>* nameBytes : {&failedNameBytes, &nodeNameBytes}) {
        for (const std::uint32_t bytes : *nameBytes) {
            if (bytes > fileBytes - expectedBytes) {
                return std::nullopt;
            }
            expectedBytes += bytes;
        }
    }
    if (expectedBytes != fileBytes) {
        return std::nullopt;
    }

    model.parts.resize(partCount);
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        if (!ReadPart(file, partLengths[i], model.parts[i])) {
            return std::nullopt;
        }
    }
    for (const std::uint32_t bytes : failedNameBytes) {
        std::string name(bytes, '\0');
        Read(file, name.data(), name.size());
        model.failedParts.push_back(std::move(name));
    }
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        std::string& name = model.nodes[i].name;
        name.resize(nodeNameBytes[i]);
        Read(file, name.data(), name.size());
    }
    if (!file || !HasValidNodes(model)) {
        return std::nullopt;
    }
    return model;
}

std::optional<std::array<double, 6>> ReadModelCacheBounds(const std::filesystem::path& cacheFile)
{
    std::ifstream file(cacheFile, std::ios::binary);
    char magic[sizeof(kMagic)] = {};
    Read(file, magic, sizeof(magic));
    const auto format = ReadValue<std::uint32_t>(file);
    if (!file || std::memcmp(magic, kMagic, sizeof(kMagic)) != 0 || format != kModelCacheFormat) {
        return std::nullopt;
    }
    std::array<double, 6> bbox = {};
    file.seekg(static_cast<std::streamoff>(kHeaderBytes - sizeof(bbox))); // 包围盒在头部的末尾
    Read(file, bbox.data(), bbox.size());
    return file ? std::optional(bbox) : std::nullopt;
}

void RemoveStaleCacheTempFiles(const std::filesystem::path& cacheDirectory)
{
    std::error_code error;
    std::filesystem::directory_iterator entry(cacheDirectory, error);
    const std::filesystem::directory_iterator end;
    while (!error && entry != end) {
        if (entry->path().extension() == kTempExtension) {
            std::error_code ignored;
            std::filesystem::remove(entry->path(), ignored);
        }
        entry.increment(error);
    }
}
