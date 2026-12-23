// 把一个零件的精确几何转换成缓存：计算指标，写出三级网格。
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>

#include <TopoDS_Shape.hxx>

struct MeshLevel {
    const char* name;          // 用在文件名里
    double deflectionRatio;    // 线性偏差 / 零件包围盒对角线长
    double angularDeflection;  // 弧度
};

// 由粗到细，暂定参数
// 改这些参数会使划出的网格不同，要同时提高 core/model_cache.h 的 kModelCacheFormat
constexpr int kMeshLevelCount = 3;
constexpr MeshLevel kMeshLevels[kMeshLevelCount] = {
    {"coarse", 0.01, 0.8},
    {"medium", 0.002, 0.5},
    {"fine", 0.0004, 0.3},
};

struct FaceTypeCounts {
    int plane = 0;
    int cylinder = 0;
    int cone = 0;
    int sphere = 0;
    int torus = 0;
    int other = 0;
};

struct PartMetrics {
    int solids = 0;
    int faces = 0;
    FaceTypeCounts facesByType;
    double volume = 0.0; // 各实体体积之和，没有实体时为 0
    double area = 0.0;
    std::array<double, 6> bbox = {}; // xmin ymin zmin xmax ymax zmax
    std::array<std::uint32_t, kMeshLevelCount> triangles = {};
    std::array<std::uint64_t, kMeshLevelCount> meshBytes = {};
    std::uint32_t facesWithoutMesh = 0; // 各级 MeshPart 返回值的最大值
};

// 零件自身坐标系下的包围盒：xmin ymin zmin xmax ymax zmax。得不到有限的包围盒时抛出 std::runtime_error。
// cancelRequested 非空且变为 true 时抛出 LoadCancelled，MeshPart 也一样。
std::array<double, 6> PartBounds(const TopoDS_Shape& partShape,
                                 const std::atomic<bool>* cancelRequested = nullptr);

// 按一级参数划网格，结果留在 partShape 上；已有的网格由调用者事先清掉。bbox 是 PartBounds 的结果。
// 个别面划不出时会单独补划；仍划不出也不抛出异常，这些面上没有三角剖分。
// 返回没有网格的面数，不含小到看不见的面。
std::uint32_t MeshPart(const TopoDS_Shape& partShape,
                       const std::array<double, 6>& bbox,
                       const MeshLevel& level,
                       const std::atomic<bool>* cancelRequested = nullptr);

// partShape 至少要有一个面，指标都在它自身的坐标系下计算。
// 网格写到 <cachePrefix>.<级别>.mesh；返回后 partShape 上不残留网格。
// 失败时抛出 Standard_Failure 或 std::exception，并删除已写出的文件。
PartMetrics ConvertPart(const TopoDS_Shape& partShape, const std::filesystem::path& cachePrefix);

// 估算值：以后为每个面保存精确测量参数所需的字节数。
std::uint64_t EstimateFaceParamsBytes(const FaceTypeCounts& counts);
