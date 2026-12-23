#include "core/part_convert.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <new>
#include <stdexcept>
#include <string>
#include <system_error>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_Context.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <IMeshData_Face.hxx>
#include <IMeshData_Model.hxx>
#include <IMeshTools_Parameters.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_OutOfMemory.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include "core/face_area.h"
#include "core/load_cancel.h"
#include "core/mesh_file.h"

namespace {

// 体积和面积按面做自适应积分，这是每段积分的相对误差上限
constexpr double kIntegrationTolerance = 1.0e-7;

// 没有网格的面，面积小于（此值 × 零件包围盒对角线）的平方时视为看不见，不补划也不计数。
// 相当于边长不到中级网格偏差（0.002 × 对角线）的 1%。面积按 FaceArea 的定义，是各环抵消后的净值。
constexpr double kNegligibleFaceSizeRatio = 2.0e-5;

// 补划一个面时，线性偏差依次除以这些数，直到网格面积与精确面积相符
// 改这些参数会使划出的网格不同，要同时提高 core/model_cache.h 的 kModelCacheFormat
constexpr double kRemeshDeflectionDivisors[] = {1.0, 5.0, 25.0, 125.0};
constexpr double kRemeshAreaTolerance = 0.1; // 相对精确面积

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

// 边界折线被判为自交的面，BRepMesh 会直接跳过。两个环相切时常被误判，所以这里照样划，
// 结果是否正确由调用者核对面积。
class RemeshContext : public BRepMesh_Context {
public:
    bool HealModel() override
    {
        if (!BRepMesh_Context::HealModel()) {
            return false;
        }
        for (int i = 0; i < GetModel()->FacesNb(); ++i) {
            const IMeshData::IFaceHandle& face = GetModel()->GetFace(i);
            if (face->IsSet(IMeshData_SelfIntersectingWire)) {
                face->UnsetStatus(IMeshData_SelfIntersectingWire);
                face->UnsetStatus(IMeshData_Failure);
            }
        }
        return true;
    }
};

double MeshArea(const Poly_Triangulation& triangulation)
{
    double area = 0.0;
    for (int i = 1; i <= triangulation.NbTriangles(); ++i) {
        int a = 0, b = 0, c = 0;
        triangulation.Triangle(i).Get(a, b, c);
        const gp_XYZ origin = triangulation.Node(a).XYZ();
        const gp_XYZ ab = triangulation.Node(b).XYZ() - origin;
        const gp_XYZ ac = triangulation.Node(c).XYZ() - origin;
        area += 0.5 * ab.Crossed(ac).Modulus();
    }
    return area;
}

// 给一个没有网格的面单独补划，结果贴到 face 上。返回 false 表示仍然没有网格，并且面积不可忽略。
bool RemeshFace(const TopoDS_Face& face,
                const IMeshTools_Parameters& partParameters,
                double negligibleArea,
                const std::atomic<bool>* cancelRequested)
{
    if (!BRep_Tool::IsGeometric(face)) {
        return false; // 没有曲面，既求不出面积也划不了网格
    }
    // 三角剖分存在面自身的坐标系里，与面的位置和朝向无关，所以去掉位置后划出的结果可以直接贴回
    const TopoDS_Face localFace = TopoDS::Face(face.Located(TopLoc_Location()));
    try {
        const double exactArea = FaceArea(localFace, kIntegrationTolerance);
        if (!std::isfinite(exactArea)) {
            return false;
        }
        if (exactArea < negligibleArea) {
            return true;
        }
        for (const double divisor : kRemeshDeflectionDivisors) {
            // 每次都在新的副本上划，避免改动邻面共用的边上的离散数据
            const TopoDS_Face copy =
                TopoDS::Face(BRepBuilderAPI_Copy(localFace, false, false).Shape());
            BRepMesh_IncrementalMesh mesher;
            mesher.SetShape(copy);
            mesher.ChangeParameters() = partParameters;
            mesher.ChangeParameters().Deflection /= divisor;
            const occ::handle<RemeshContext> context = new RemeshContext;
            const occ::handle<CancelIndicator> indicator = new CancelIndicator(cancelRequested);
            mesher.Perform(context, indicator->Start());
            ThrowIfCancelled(cancelRequested);

            TopLoc_Location location;
            const occ::handle<Poly_Triangulation> triangulation =
                BRep_Tool::Triangulation(copy, location);
            if (!triangulation.IsNull()
                && std::abs(MeshArea(*triangulation) - exactArea)
                       <= kRemeshAreaTolerance * exactArea) {
                BRep_Builder().UpdateFace(face, triangulation);
                return true;
            }
        }
    } catch (const LoadCancelled&) {
        throw;
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const Standard_OutOfMemory&) {
        throw;
    } catch (const std::exception&) { // Standard_Failure 也由它派生
        // 面积积分失败，或零件太小使偏差低于 BRepMesh 的下限：这个面留空，不影响零件的其他面
    }
    return false;
}

std::filesystem::path MeshPath(const std::filesystem::path& prefix, int level)
{
    std::filesystem::path path = prefix;
    path += std::string(".") + kMeshLevels[level].name + ".mesh";
    return path;
}

} // namespace

std::array<double, 6> PartBounds(const TopoDS_Shape& partShape,
                                 const std::atomic<bool>* cancelRequested)
{
    // 逐个加入是为了中途能取消。对整个零件调用一次 AddOptimal 时，它内部也是依次加入各个面、
    // 不在面里的边和不在边里的顶点，所以结果逐位相同
    Bnd_Box box;
    const auto addEach = [&](TopAbs_ShapeEnum type, TopAbs_ShapeEnum typeToSkip) {
        for (TopExp_Explorer explorer(partShape, type, typeToSkip); explorer.More();
             explorer.Next()) {
            ThrowIfCancelled(cancelRequested);
            BRepBndLib::AddOptimal(explorer.Current(), box, false, false);
        }
    };
    addEach(TopAbs_FACE, TopAbs_SHAPE);
    addEach(TopAbs_EDGE, TopAbs_FACE);
    addEach(TopAbs_VERTEX, TopAbs_EDGE);
    if (box.IsVoid() || box.IsOpen()) {
        throw std::runtime_error("无法得到有限的包围盒");
    }
    std::array<double, 6> b = {};
    box.Get(b[0], b[1], b[2], b[3], b[4], b[5]);
    return b;
}

std::uint32_t MeshPart(const TopoDS_Shape& partShape,
                       const std::array<double, 6>& bbox,
                       const MeshLevel& level,
                       const std::atomic<bool>* cancelRequested)
{
    const double diagonal =
        std::hypot(bbox[3] - bbox[0], bbox[4] - bbox[1], bbox[5] - bbox[2]);
    // 整件和补划共用一份参数，其余参数为默认值
    IMeshTools_Parameters parameters;
    parameters.Deflection = level.deflectionRatio * diagonal;
    parameters.Relative = false;
    parameters.Angle = level.angularDeflection;
    parameters.InParallel = false;
    const occ::handle<CancelIndicator> indicator = new CancelIndicator(cancelRequested);
    BRepMesh_IncrementalMesh(partShape, parameters, indicator->Start());
    ThrowIfCancelled(cancelRequested);

    const double negligibleSize = kNegligibleFaceSizeRatio * diagonal;

    std::uint32_t facesWithoutMesh = 0;
    for (TopExp_Explorer explorer(partShape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        const TopoDS_Face& face = TopoDS::Face(explorer.Current());
        TopLoc_Location location;
        if (BRep_Tool::Triangulation(face, location).IsNull()
            && !RemeshFace(
                face, parameters, negligibleSize * negligibleSize, cancelRequested)) {
            ++facesWithoutMesh;
        }
    }
    return facesWithoutMesh;
}

PartMetrics ConvertPart(const TopoDS_Shape& partShape, const std::filesystem::path& cachePrefix)
{
    PartMetrics metrics;
    MeasureFaces(partShape, metrics);
    MeasureMass(partShape, metrics);
    metrics.bbox = PartBounds(partShape);

    try {
        for (int level = 0; level < kMeshLevelCount; ++level) {
            const std::uint32_t facesWithoutMesh =
                MeshPart(partShape, metrics.bbox, kMeshLevels[level]);
            const MeshFileStats stats = WriteMeshFile(partShape, MeshPath(cachePrefix, level));
            BRepTools::Clean(partShape);
            metrics.triangles[level] = stats.triangles;
            metrics.meshBytes[level] = stats.fileBytes;
            metrics.facesWithoutMesh = std::max(metrics.facesWithoutMesh, facesWithoutMesh);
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
