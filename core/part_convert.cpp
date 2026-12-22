#include "core/part_convert.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <system_error>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include "core/face_area.h"
#include "core/mesh_file.h"

namespace {

// 体积和面积按面做自适应积分，这是每段积分的相对误差上限
constexpr double kIntegrationTolerance = 1.0e-7;

void MeasureFaces(const TopoDS_Shape& shape, PartMetrics& metrics)
{
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++metrics.faces;
        const BRepAdaptor_Surface surface(TopoDS::Face(explorer.Current()), false);
        switch (surface.GetType()) {
        case GeomAbs_Plane: ++metrics.facesByType.plane; break;
        case GeomAbs_Cylinder: ++metrics.facesByType.cylinder; break;
        case GeomAbs_Cone: ++metrics.facesByType.cone; break;
        case GeomAbs_Sphere: ++metrics.facesByType.sphere; break;
        case GeomAbs_Torus: ++metrics.facesByType.torus; break;
        default: ++metrics.facesByType.other; break;
        }
    }
}

void MeasureMass(const TopoDS_Shape& shape, PartMetrics& metrics)
{
    // 不用 BRepGProp::VolumeProperties：它在 B 样条轮廓的拉伸面上误差明显，原因见 face_area.h
    for (TopExp_Explorer explorer(shape, TopAbs_SOLID); explorer.More(); explorer.Next()) {
        GProp_GProps properties;
        const double error = BRepGProp::VolumePropertiesGK(
            explorer.Current(), properties, kIntegrationTolerance, false, true);
        if (error < 0.0) {
            throw std::runtime_error("体积积分失败");
        }
        metrics.volume += properties.Mass();
        ++metrics.solids;
    }
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        metrics.area += FaceArea(TopoDS::Face(explorer.Current()), kIntegrationTolerance);
    }
    if (!std::isfinite(metrics.volume) || !std::isfinite(metrics.area)) {
        throw std::runtime_error("体积或面积不是有限数");
    }
}

void MeasureBounds(const TopoDS_Shape& shape, PartMetrics& metrics)
{
    Bnd_Box box;
    BRepBndLib::AddOptimal(shape, box, false, false);
    if (box.IsVoid() || box.IsOpen()) {
        throw std::runtime_error("无法得到有限的包围盒");
    }
    box.Get(metrics.bbox[0], metrics.bbox[1], metrics.bbox[2],
            metrics.bbox[3], metrics.bbox[4], metrics.bbox[5]);
}

std::filesystem::path MeshPath(const std::filesystem::path& prefix, int level)
{
    std::filesystem::path path = prefix;
    path += std::string(".") + kMeshLevels[level].name + ".mesh";
    return path;
}

} // namespace

PartMetrics ConvertPart(const TopoDS_Shape& partShape, const std::filesystem::path& cachePrefix)
{
    PartMetrics metrics;
    MeasureFaces(partShape, metrics);
    MeasureMass(partShape, metrics);
    MeasureBounds(partShape, metrics);

    const std::array<double, 6>& b = metrics.bbox;
    const double diagonal = std::hypot(b[3] - b[0], b[4] - b[1], b[5] - b[2]);
    try {
        for (int level = 0; level < kMeshLevelCount; ++level) {
            BRepMesh_IncrementalMesh(partShape,
                                     kMeshLevels[level].deflectionRatio * diagonal,
                                     false,
                                     kMeshLevels[level].angularDeflection,
                                     false);
            const MeshFileStats stats = WriteMeshFile(partShape, MeshPath(cachePrefix, level));
            BRepTools::Clean(partShape);
            metrics.triangles[level] = stats.triangles;
            metrics.meshBytes[level] = stats.fileBytes;
            metrics.facesWithoutMesh = std::max(metrics.facesWithoutMesh, stats.facesWithoutMesh);
        }
    } catch (...) {
        BRepTools::Clean(partShape);
        for (int level = 0; level < kMeshLevelCount; ++level) {
            std::error_code ignored;
            std::filesystem::remove(MeshPath(cachePrefix, level), ignored);
        }
        throw;
    }
    return metrics;
}

std::uint64_t EstimateFaceParamsBytes(const FaceTypeCounts& counts)
{
    // 估算值，不是最终格式：每面 8 字节类型和编号，加上按 double 存放的曲面参数
    constexpr std::uint64_t kHeader = 8;
    constexpr std::uint64_t kPlane = 48;
    constexpr std::uint64_t kCylinder = 56;
    constexpr std::uint64_t kCone = 64;
    constexpr std::uint64_t kSphere = 32;
    constexpr std::uint64_t kTorus = 64;
    constexpr std::uint64_t kOther = 0;
    return counts.plane * (kHeader + kPlane) + counts.cylinder * (kHeader + kCylinder)
           + counts.cone * (kHeader + kCone) + counts.sphere * (kHeader + kSphere)
           + counts.torus * (kHeader + kTorus) + counts.other * (kHeader + kOther);
}
