#include "stepbench/bench_modes.h"

#include <stdexcept>
#include <unordered_set>
#include <vector>

#include <NCollection_DataMap.hxx>
#include <NCollection_Sequence.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <StepBasic_ProductDefinition.hxx>
#include <StepData_StepModel.hxx>
#include <TCollection_AsciiString.hxx>
#include <TDF_Label.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopoDS_TShape.hxx>
#include <TransferBRep.hxx>
#include <Transfer_TransientProcess.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <XSControl_TransferReader.hxx>
#include <XSControl_WorkSession.hxx>

#include "stepbench/stage_timer.h"
#include "stepbench/step_product.h"

namespace {

struct LabeledPart {
    TDF_Label label;
    std::vector<TopLoc_Location> instances;
};

class PartCollector {
public:
    std::vector<LabeledPart> parts;

    void Visit(const TDF_Label& label, const TopLoc_Location& location)
    {
        TDF_Label referred;
        if (XCAFDoc_ShapeTool::GetReferredShape(label, referred)) {
            Visit(referred, location * XCAFDoc_ShapeTool::GetLocation(label));
            return;
        }
        if (XCAFDoc_ShapeTool::IsAssembly(label)) {
            NCollection_Sequence<TDF_Label> components;
            XCAFDoc_ShapeTool::GetComponents(label, components);
            for (const TDF_Label& component : components) {
                Visit(component, location);
            }
            return;
        }
        if (!indexByLabel_.IsBound(label)) {
            indexByLabel_.Bind(label, parts.size());
            parts.push_back({label, {}});
        }
        parts[indexByLabel_.Find(label)].instances.push_back(location);
    }

private:
    NCollection_DataMap<TDF_Label, size_t> indexByLabel_;
};

std::string LabelName(const TDF_Label& label)
{
    occ::handle<TDataStd_Name> name;
    if (!label.FindAttribute(TDataStd_Name::GetID(), name)) {
        return std::string();
    }
    return TCollection_AsciiString(name->Get()).ToCString();
}

} // namespace

void RunWholeMode(const std::string& stepFile,
                  const std::filesystem::path& cacheDirectory,
                  BenchReport& report)
{
    StageTimer timer(report);
    const occ::handle<TDocStd_Document> document = new TDocStd_Document("MDTV-XCAF");
    // 有几何项丢失且因此没有面的产品：已计入失败，不再算作空零件
    std::unordered_set<const TopoDS_TShape*> failedShapes;
    {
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
        if (reader.ReadFile(stepFile.c_str()) != IFSelect_RetDone) {
            throw std::runtime_error("读取 STEP 文件失败：" + stepFile);
        }
        timer.Finish("read_file");

        if (!reader.Transfer(document)) {
            throw std::runtime_error("文件中没有可转换的产品：" + stepFile);
        }
        const occ::handle<Interface_InterfaceModel> model = reader.ChangeReader().Model();
        const occ::handle<Transfer_TransientProcess>& process =
            reader.ChangeReader().WS()->TransferReader()->TransientProcess();
        for (int i = 1; i <= model->NbEntities(); ++i) {
            const auto product = occ::down_cast<StepBasic_ProductDefinition>(model->Value(i));
            if (product.IsNull() || process->MapIndex(product) == 0) {
                continue;
            }
            const std::string reason = MissingGeometryReason(reader.ChangeReader(), product);
            if (!reason.empty()) {
                report.failedParts.push_back({ProductName(product), reason});
                const TopoDS_Shape shape = TransferBRep::ShapeResult(process, product);
                if (!shape.IsNull() && !HasFaces(shape)) {
                    failedShapes.insert(shape.TShape().get());
                }
            }
        }
        timer.Finish("transfer");
        // 离开作用域时释放实体模型和转换映射，只留下文档里的几何，这也是常规用法
    }

    PartCollector collector;
    NCollection_Sequence<TDF_Label> roots;
    XCAFDoc_DocumentTool::ShapeTool(document->Main())->GetFreeShapes(roots);
    for (const TDF_Label& root : roots) {
        collector.Visit(root, TopLoc_Location());
    }
    for (const LabeledPart& part : collector.parts) {
        const TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(part.label);
        if (!shape.IsNull() && failedShapes.count(shape.TShape().get()) > 0) {
            continue;
        }
        ProcessPart(report, cacheDirectory, LabelName(part.label), shape, part.instances);
        SampleConvertMemory(report);
    }
    timer.Finish("convert");
}
