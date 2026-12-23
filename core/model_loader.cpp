#include "core/model_loader.h"

#include <algorithm>
#include <exception>
#include <new>
#include <stdexcept>
#include <utility>

#include <BRepTools.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <Standard_OutOfMemory.hxx>
#include <TDocStd_Document.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Trsf.hxx>

#include "core/assembly_parts.h"
#include "core/face_mesh.h"
#include "core/part_convert.h"

namespace {

constexpr MeshLevel kDisplayLevel = kMeshLevels[1]; // 中等

// 读取方式与 stepbench 的 whole 模式一致
occ::handle<TDocStd_Document> ReadDocument(const std::string& file)
{
    const occ::handle<TDocStd_Document> document = new TDocStd_Document("MDTV-XCAF");
    STEPCAFControl_Reader reader;
    reader.SetNameMode(true);
    reader.SetColorMode(false);
    reader.SetLayerMode(false);
    reader.SetPropsMode(false);
    reader.SetMetaMode(false);
    reader.SetProductMetaMode(false);
    reader.SetSHUOMode(false);
    reader.SetGDTMode(false);
    reader.SetMatMode(false);
    reader.SetViewMode(false);
    if (reader.ReadFile(file.c_str()) != IFSelect_RetDone) {
        throw std::runtime_error("读取失败，文件不存在、无法访问或不是有效的 STEP 文件");
    }
    if (!reader.Transfer(document)) {
        throw std::runtime_error("文件中没有可转换的产品");
    }
    // 返回时 reader 连同实体模型和转换映射一起释放，只留下文档里的几何
    return document;
}

// 返回后 shape 上不残留网格。facesWithoutMesh 得到 MeshPart 的返回值。
MeshData MeshForDisplay(const TopoDS_Shape& shape,
                        const std::array<double, 6>& bbox,
                        std::uint32_t& facesWithoutMesh)
{
    // STEP 文件可以自带三角剖分，先清掉，免得被直接沿用
    BRepTools::Clean(shape);
    try {
        facesWithoutMesh = MeshPart(shape, bbox, kDisplayLevel);
        MeshData mesh = ExtractMesh(shape);
        BRepTools::Clean(shape);
        return mesh;
    } catch (...) {
        BRepTools::Clean(shape);
        throw;
    }
}

std::array<double, 12> RowMajorMatrix(const gp_Trsf& transform)
{
    std::array<double, 12> matrix = {};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 4; ++column) {
            matrix[row * 4 + column] = transform.Value(row + 1, column + 1);
        }
    }
    return matrix;
}

std::array<double, 6> WorldBounds(const std::vector<ModelPart>& parts)
{
    std::array<double, 6> bounds = {};
    bool isEmpty = true;
    for (const ModelPart& part : parts) {
        const std::array<double, 6>& b = part.bbox;
        for (const std::array<double, 12>& m : part.instances) {
            for (int corner = 0; corner < 8; ++corner) {
                const double x = b[corner & 1 ? 3 : 0];
                const double y = b[corner & 2 ? 4 : 1];
                const double z = b[corner & 4 ? 5 : 2];
                for (int axis = 0; axis < 3; ++axis) {
                    const double* row = &m[axis * 4];
                    const double value = row[0] * x + row[1] * y + row[2] * z + row[3];
                    bounds[axis] = isEmpty ? value : std::min(bounds[axis], value);
                    bounds[axis + 3] = isEmpty ? value : std::max(bounds[axis + 3], value);
                }
                isEmpty = false;
            }
        }
    }
    return bounds;
}

LoadedModel LoadModel(const std::string& file)
{
    const occ::handle<TDocStd_Document> document = ReadDocument(file);
    std::vector<AssemblyPart> sources = CollectAssemblyParts(document);
    if (sources.empty()) {
        throw std::runtime_error("文件中没有可转换的产品");
    }

    LoadedModel model;
    for (AssemblyPart& source : sources) {
        TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(source.label);
        if (!HasFaces(shape)) {
            continue; // 只含草图或参考几何，没有可显示的内容，不算失败
        }
        MoveOwnLocationToInstances(shape, source.instances);

        ModelPart part;
        part.name = source.name;
        std::uint32_t facesWithoutMesh = 0;
        try {
            part.bbox = PartBounds(shape);
            part.mesh = MeshForDisplay(shape, part.bbox, facesWithoutMesh);
        } catch (const std::bad_alloc&) {
            throw;
        } catch (const Standard_OutOfMemory&) {
            throw;
        } catch (const std::exception&) { // Standard_Failure 也由它派生
            model.failedParts.push_back(source.name);
            continue;
        }
        if (part.mesh.indices.empty()) {
            model.failedParts.push_back(source.name);
            continue;
        }
        model.facesWithoutMesh += facesWithoutMesh;
        for (const TopLoc_Location& instance : source.instances) {
            part.instances.push_back(RowMajorMatrix(instance.Transformation()));
        }
        model.parts.push_back(std::move(part));
    }
    model.bbox = WorldBounds(model.parts);
    return model;
}

} // namespace

LoadedModel LoadStepModel(const std::filesystem::path& stepFile)
{
    const std::string file = stepFile.u8string(); // OpenCASCADE 的文件接口要求 UTF-8
    try {
        return LoadModel(file);
    } catch (const Standard_OutOfMemory&) { // 也由 Standard_Failure 派生，要先捕获
        throw std::bad_alloc();
    } catch (const Standard_Failure& failure) {
        throw std::runtime_error(std::string("几何内核出错：") + failure.what());
    }
}
