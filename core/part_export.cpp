#include "core/part_export.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <new>
#include <optional>
#include <stdexcept>
#include <system_error>

#include <DESTEP_Parameters.hxx>
#include <NCollection_Map.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <Standard_OutOfMemory.hxx>
#include <StepData_StepModel.hxx>
#include <StepShape_FaceSurface.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include "core/load_cancel.h"
#include "core/part_convert.h"
#include "core/step_reader.h"

namespace {

// 比较边长用，相对登记时最长的边。重读算出的边长本来逐位相同，留一点余量给登记时的存取
constexpr double kSizeTolerance = 1.0e-6;

using Size = std::array<double, 3>;

Size SizeOf(const std::array<double, 6>& bbox)
{
    return {bbox[3] - bbox[0], bbox[4] - bbox[1], bbox[5] - bbox[2]};
}

bool SameSize(const Size& actual, const Size& registered)
{
    const double tolerance =
        kSizeTolerance * *std::max_element(registered.begin(), registered.end());
    for (std::size_t axis = 0; axis < actual.size(); ++axis) {
        if (!(std::abs(actual[axis] - registered[axis]) <= tolerance)) {
            return false;
        }
    }
    return true;
}

// 与 MeshData::faces 的个数同一口径：同一个面出现几次就算几个
std::uint32_t CountFaces(const TopoDS_Shape& shape)
{
    std::uint32_t count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

class PartFinder {
public:
    PartFinder(const std::vector<SourcePart>& parts, const std::atomic<bool>* cancelRequested)
        : parts_(parts), cancelRequested_(cancelRequested), sizes_(parts.size())
    {
    }

    // 找不到，或序号处不符而别处相符的不止一个时，返回空
    const SourcePart* Find(const PartExportRequest& request)
    {
        if (request.partIndex >= 0 && static_cast<std::size_t>(request.partIndex) < parts_.size()
            && Matches(request.partIndex, request.identity)) {
            return &parts_[request.partIndex];
        }
        const SourcePart* found = nullptr;
        for (std::size_t index = 0; index < parts_.size(); ++index) {
            if (Matches(index, request.identity)) {
                if (found != nullptr) {
                    return nullptr;
                }
                found = &parts_[index];
            }
        }
        return found;
    }

private:
    // 包围盒算得慢，放在最后比
    bool Matches(std::size_t index, const PartIdentity& identity)
    {
        const SourcePart& part = parts_[index];
        if (part.name != identity.name || CountFaces(part.shape) != identity.faceCount) {
            return false;
        }
        const std::optional<Size>& size = SizeAt(index);
        return size && SameSize(*size, identity.size);
    }

    // 每个零件最多算一次；得不到包围盒的为空，当作不相符
    const std::optional<Size>& SizeAt(std::size_t index)
    {
        std::optional<std::optional<Size>>& size = sizes_[index];
        if (!size) {
            std::optional<Size> computed;
            try {
                computed = SizeOf(PartBounds(parts_[index].shape, cancelRequested_));
            } catch (const LoadCancelled&) {
                throw;
            } catch (const std::bad_alloc&) {
                throw;
            } catch (const Standard_OutOfMemory&) {
                throw;
            } catch (const std::exception&) { // Standard_Failure 也由它派生
            }
            size = computed;
        }
        return *size;
    }

    const std::vector<SourcePart>& parts_;
    const std::atomic<bool>* cancelRequested_;
    std::vector<std::optional<std::optional<Size>>> sizes_; // 外层为空表示还没算
};

// 写入器遇到转换不了的面只是跳过，照样报告成功，所以要数一遍。
// 几个实体共用的面可能只写一份，因此与不重复的面数比
bool HasAllFaces(const occ::handle<StepData_StepModel>& model, const TopoDS_Shape& shape)
{
    NCollection_Map<TopoDS_Shape, TopTools_ShapeMapHasher> faces;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        faces.Add(explorer.Current());
    }
    int writtenFaces = 0;
    for (int i = 1; i <= model->NbEntities(); ++i) {
        writtenFaces += model->Value(i)->IsKind(STANDARD_TYPE(StepShape_FaceSurface)) ? 1 : 0;
    }
    return writtenFaces >= static_cast<int>(faces.Extent());
}

bool WriteStep(const SourcePart& part,
               const std::filesystem::path& target,
               const std::atomic<bool>* cancelRequested)
{
    const occ::handle<TDocStd_Document> document = new TDocStd_Document("MDTV-XCAF");
    const TDF_Label label =
        XCAFDoc_DocumentTool::ShapeTool(document->Main())->AddShape(part.shape, false);
    const std::string name = part.name.empty() ? u8"未命名" : part.name;
    TDataStd_Name::Set(label, TCollection_ExtendedString(name.c_str(), true));

    STEPCAFControl_Writer writer;
    writer.SetColorMode(false);
    // 参数随写入器传，不改 Interface_Static：那是全局的，读入也用它
    DESTEP_Parameters parameters;
    parameters.WriteSchema = DESTEP_Parameters::WriteMode_StepSchema_AP214IS;
    parameters.WriteUnit = UnitsMethods_LengthUnit_Millimeter;
    const occ::handle<CancelIndicator> indicator = new CancelIndicator(cancelRequested);
    const bool isTransferred =
        writer.Transfer(document, parameters, STEPControl_AsIs, nullptr, indicator->Start());
    ThrowIfCancelled(cancelRequested);
    return isTransferred && HasAllFaces(writer.ChangeWriter().Model(), part.shape)
           && writer.Write(target.u8string().c_str()) == IFSelect_RetDone; // 文件名要求 UTF-8
}

PartExportStatus ExportPart(const SourcePart& part,
                            const std::filesystem::path& target,
                            const std::atomic<bool>* cancelRequested)
{
    std::error_code error;
    if (std::filesystem::exists(target, error) || error) {
        return PartExportStatus::Failed;
    }
    const auto removeTarget = [&target] {
        std::error_code ignored;
        std::filesystem::remove(target, ignored);
    };
    try {
        if (WriteStep(part, target, cancelRequested)) {
            return PartExportStatus::Written;
        }
    } catch (const LoadCancelled&) {
        removeTarget();
        throw;
    } catch (const std::bad_alloc&) {
        removeTarget();
        throw;
    } catch (const Standard_OutOfMemory&) {
        removeTarget();
        throw;
    } catch (const std::exception&) { // 一个零件写不了，不影响其余的
    }
    removeTarget();
    return PartExportStatus::Failed;
}

} // namespace

PartIdentity IdentityOf(const ModelPart& part)
{
    return {part.name, SizeOf(part.bbox), static_cast<std::uint32_t>(part.mesh.faces.size())};
}

bool IsFindableOnExport(const LoadedModel& model, std::size_t partIndex)
{
    if (model.failedParts.empty()) {
        return true; // 序号没有错开
    }
    const PartIdentity identity = IdentityOf(model.parts[partIndex]);
    if (std::find(model.failedParts.begin(), model.failedParts.end(), identity.name)
        != model.failedParts.end()) {
        return false;
    }
    for (std::size_t index = 0; index < model.parts.size(); ++index) {
        if (index == partIndex) {
            continue;
        }
        const PartIdentity other = IdentityOf(model.parts[index]);
        if (other.name == identity.name && other.faceCount == identity.faceCount
            && SameSize(other.size, identity.size)) {
            return false;
        }
    }
    return true;
}

std::vector<PartExportStatus> ExportParts(const std::filesystem::path& stepFile,
                                          const std::vector<PartExportRequest>& requests,
                                          const PartExportOptions& options)
{
    LoadOptions loadOptions;
    loadOptions.cancelRequested = options.cancelRequested;
    if (options.onProgress) {
        loadOptions.onProgress = [&options](LoadStage stage, double fraction) {
            // ReadSourceParts 只有这两步
            options.onProgress(stage == LoadStage::ReadFile ? PartExportStage::ReadFile
                                                            : PartExportStage::Transfer,
                               fraction);
        };
    }
    const auto reportWritten = [&](std::size_t count) {
        if (options.onProgress) {
            options.onProgress(PartExportStage::WriteParts,
                               static_cast<double>(count) / std::max<std::size_t>(requests.size(), 1));
        }
    };

    try {
        const SourceModel source = ReadSourceParts(stepFile, loadOptions);
        PartFinder finder(source.parts, options.cancelRequested);
        std::vector<PartExportStatus> statuses;
        reportWritten(0);
        for (const PartExportRequest& request : requests) {
            ThrowIfCancelled(options.cancelRequested);
            const SourcePart* part = finder.Find(request);
            statuses.push_back(part == nullptr ? PartExportStatus::NotFound
                                               : ExportPart(*part, request.target,
                                                            options.cancelRequested));
            reportWritten(statuses.size());
        }
        return statuses;
    } catch (const Standard_OutOfMemory&) { // 也由 Standard_Failure 派生，要先捕获
        throw std::bad_alloc();
    } catch (const Standard_Failure& failure) {
        throw std::runtime_error(std::string("几何内核出错：") + failure.what());
    }
}
