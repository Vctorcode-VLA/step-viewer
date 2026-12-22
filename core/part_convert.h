// 把一个零件的精确几何转换成缓存：计算指标，写出三级网格。
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>

#include <TopoDS_Shape.hxx>

struct MeshLevel {
    const char* name;          // 用在文件名里
    double deflectionRatio;    // 线性偏差 / 零件包围盒对角线长
    double angularDeflection;  // 弧度
};

// 由粗到细，暂定参数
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
    std::uint32_t facesWithoutMesh = 0; // 各级中没有划出网格的面数的最大值
};

// partShape 至少要有一个面，指标都在它自身的坐标系下计算。
// 网格写到 <cachePrefix>.<级别>.mesh；返回后 partShape 上不残留网格。
// 失败时抛出 Standard_Failure 或 std::exception，并删除已写出的文件。
PartMetrics ConvertPart(const TopoDS_Shape& partShape, const std::filesystem::path& cachePrefix);

// 估算值：以后为每个面保存精确测量参数所需的字节数。
std::uint64_t EstimateFaceParamsBytes(const FaceTypeCounts& counts);
