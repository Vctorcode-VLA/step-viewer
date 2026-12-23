// 读一次、逐个转换。
//
// 第一遍只取装配结构：把每个叶子产品预先绑定到一个空的占位形状，再让 OCCT 转换根产品。
// OCCT 遇到已绑定的产品直接取用占位形状，所以装配关系和位置仍由它解释，但不会转换几何。
// 只设 ReadAssemblyLevel 为 Structure 是不够的：叶子产品得不到形状时，
// STEPControl_ActorRead 会退回去转换装配关系引用的形状表示，等于转换了全部几何。
//
// 第二遍把层级设为 Shape，逐个产品转换。每个产品用一个新的 Transfer_TransientProcess，
// 处理完整个丢弃，登记在里面的几何随之释放。
#include "stepbench/bench_modes.h"

#include <cstdio>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <BRep_Builder.hxx>
#include <DESTEP_Parameters.hxx>
#include <Interface_Check.hxx>
#include <Interface_EntityIterator.hxx>
#include <Interface_Graph.hxx>
#include <STEPControl_Reader.hxx>
#include <StepBasic_ProductDefinition.hxx>
#include <StepData_StepModel.hxx>
#include <StepRepr_NextAssemblyUsageOccurrence.hxx>
#include <StepShape_ShapeRepresentation.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_TShape.hxx>
#include <TransferBRep.hxx>
#include <TransferBRep_ShapeBinder.hxx>
#include <Transfer_TransientProcess.hxx>
#include <XSControl_TransferReader.hxx>
#include <XSControl_WorkSession.hxx>

#include "core/assembly_parts.h"
#include "stepbench/out_of_memory.h"
#include "stepbench/stage_timer.h"
#include "stepbench/step_product.h"

namespace {

struct Product {
    occ::handle<StepBasic_ProductDefinition> definition;
    bool isRoot = false;
    bool hasComponents = false; // 装配结构里有子节点
    std::vector<TopLoc_Location> instances;
};

// 丢弃到目前为止的全部转换结果，保留实体模型
void DiscardTransferResults(STEPControl_Reader& reader)
{
    const occ::handle<XSControl_TransferReader>& transferReader = reader.WS()->TransferReader();
    reader.ClearShapes();
    transferReader->Clear(1); // 只清结果表；映射表由下一行整个换掉
    transferReader->SetTransientProcess(new Transfer_TransientProcess());
}

bool HasSubAssemblies(const Interface_Graph& graph,
                      const occ::handle<StepBasic_ProductDefinition>& definition)
{
    Interface_EntityIterator sharings = graph.Sharings(definition);
    for (sharings.Start(); sharings.More(); sharings.Next()) {
        const auto usage = occ::down_cast<StepRepr_NextAssemblyUsageOccurrence>(sharings.Value());
        if (!usage.IsNull() && usage->RelatingProductDefinition() == definition) {
            return true;
        }
    }
    return false;
}

class StructureReader {
public:
    explicit StructureReader(STEPControl_Reader& reader) : reader_(reader) {}

    // 返回装配树里出现的产品，附带各实例从根累积的位置
    std::vector<Product> Read(BenchReport& report)
    {
        const int rootCount = reader_.NbRootsForTransfer();
        if (rootCount <= 0) {
            throw std::runtime_error("文件中没有可转换的产品");
        }
        const occ::handle<StepData_StepModel> model = reader_.StepModel();
        const occ::handle<Transfer_TransientProcess> process =
            reader_.WS()->TransferReader()->TransientProcess();
        const Interface_Graph& graph = reader_.WS()->Graph();

        std::unordered_set<const Standard_Transient*> roots;
        for (int i = 1; i <= rootCount; ++i) {
            roots.insert(reader_.RootForTransfer(i).get());
        }
        std::vector<size_t> assemblies;
        for (int i = 1; i <= model->NbEntities(); ++i) {
            const auto definition = occ::down_cast<StepBasic_ProductDefinition>(model->Value(i));
            if (definition.IsNull()) {
                continue;
            }
            Product product;
            product.definition = definition;
            product.isRoot = roots.count(definition.get()) > 0;
            if (HasSubAssemblies(graph, definition)) {
                assemblies.push_back(products_.size());
            } else {
                // 依赖 OCCT 8.0.2 两处没有写进文档的行为：处理装配关系时先 Find(PD)，找不到才转换
                // （STEPControl_ActorRead.cxx 第 946-951 行）；对已有结果的实体直接返回该结果
                // （Transfer_ProcessForTransient_0.cxx 第 821-827 行，根产品本身是零件时用到）。
                // 升级 OCCT 后由 CTest 的 stepbench_modes_agree 检查是否仍然成立。
                // 已知局限：多个产品引用同一个形状表示时会各转换一次，零件数与 whole 模式不同。
                TopoDS_Compound placeholder;
                BRep_Builder().MakeCompound(placeholder);
                process->Bind(definition, new TransferBRep_ShapeBinder(placeholder));
                productByShape_[placeholder.TShape().get()] = products_.size();
            }
            products_.push_back(product);
        }

        model->InternalParameters.ReadAssemblyLevel =
            DESTEP_Parameters::ReadMode_AssemblyLevel_Structure;
        for (int i = 1; i <= rootCount; ++i) {
            if (!reader_.TransferOneRoot(i)) {
                throw std::runtime_error("读取装配结构失败");
            }
        }
        for (const size_t index : assemblies) {
            const TopoDS_Shape shape =
                TransferBRep::ShapeResult(process, products_[index].definition);
            if (!shape.IsNull()) {
                productByShape_[shape.TShape().get()] = index;
            }
        }
        for (int i = 1; i <= reader_.NbShapes(); ++i) {
            if (!reader_.Shape(i).IsNull()) {
                Visit(reader_.Shape(i), TopLoc_Location());
            }
        }
        if (unresolvedNodes_ > 0) {
            report.failedParts.push_back(
                {"", "装配树里有 " + std::to_string(unresolvedNodes_)
                         + " 个节点的形状没有关联到产品定义，staged 模式未处理"});
        }

        std::vector<Product> used;
        for (Product& product : products_) {
            if (!product.instances.empty()) {
                used.push_back(std::move(product));
            }
        }
        return used;
    }

private:
    void Visit(const TopoDS_Shape& shape, const TopLoc_Location& parent)
    {
        const TopLoc_Location location = parent * shape.Location();
        const auto found = productByShape_.find(shape.TShape().get());
        if (found == productByShape_.end()) {
            ++unresolvedNodes_;
            return;
        }
        Product& product = products_[found->second];
        product.instances.push_back(location);
        for (TopoDS_Iterator child(shape, false, false); child.More(); child.Next()) {
            product.hasComponents = true;
            Visit(child.Value(), location);
        }
    }

    STEPControl_Reader& reader_;
    std::vector<Product> products_;
    std::unordered_map<const TopoDS_TShape*, size_t> productByShape_;
    int unresolvedNodes_ = 0;
};

struct Piece {
    TopoDS_Shape shape;
    std::vector<TopLoc_Location> placements; // 相对产品坐标系
};

// 把一个产品的形状拆成 whole 模式里的叶子。产品关联多个形状表示，或用 MAPPED_ITEM 引用别的
// 形状表示时，XCAF 会把结果当成装配再分解（STEPCAFControl_Reader::AddShape），这里用同样的判据。
class ProductSplitter {
public:
    explicit ProductSplitter(const Transfer_TransientProcess& process)
    {
        for (int i = 1; i <= process.NbMapped(); ++i) {
            if (!process.Mapped(i)->IsKind(STANDARD_TYPE(StepShape_ShapeRepresentation))) {
                continue;
            }
            const TopoDS_Shape shape = TransferBRep::ShapeResult(process.MapItem(i));
            if (!shape.IsNull() && shape.Location().IsIdentity()) {
                representationShapes_.insert(shape.TShape().get());
            }
        }
    }

    std::vector<Piece> Split(const TopoDS_Shape& shape)
    {
        Visit(shape, TopLoc_Location());
        return std::move(pieces_);
    }

private:
    void Visit(const TopoDS_Shape& shape, const TopLoc_Location& parent)
    {
        const TopLoc_Location location = parent * shape.Location();
        if (IsAssemblyLike(shape)) {
            for (TopoDS_Iterator child(shape, false, false); child.More(); child.Next()) {
                Visit(child.Value(), location);
            }
            return;
        }
        const auto inserted = pieceByShape_.emplace(shape.TShape().get(), pieces_.size());
        if (inserted.second) {
            pieces_.push_back({shape.Located(TopLoc_Location()), {}});
        }
        pieces_[inserted.first->second].placements.push_back(location);
    }

    bool IsAssemblyLike(const TopoDS_Shape& shape) const
    {
        if (shape.ShapeType() != TopAbs_COMPOUND) {
            return false;
        }
        for (TopoDS_Iterator child(shape, false, false); child.More(); child.Next()) {
            if (representationShapes_.count(child.Value().TShape().get()) > 0) {
                return true;
            }
        }
        return false;
    }

    std::unordered_set<const TopoDS_TShape*> representationShapes_;
    std::unordered_map<const TopoDS_TShape*, size_t> pieceByShape_;
    std::vector<Piece> pieces_;
};

// 返回时该产品的几何只剩传输映射里的引用，由 DiscardTransferResults 释放
void ConvertProduct(STEPControl_Reader& reader,
                    const Product& product,
                    const std::filesystem::path& cacheDirectory,
                    BenchReport& report)
{
    const std::string name = ProductName(product.definition);
    SetCurrentPart(name);
    // 整体转换时只有根产品会应用形状表示里的坐标系，单独转换子零件时必须关掉
    reader.StepModel()->InternalParameters.ReadRootTransformation = product.isRoot;
    const bool transferred = reader.TransferEntity(product.definition);
    const occ::handle<Transfer_TransientProcess>& process =
        reader.WS()->TransferReader()->TransientProcess();

    const std::string reason = MissingGeometryReason(reader, product.definition);
    if (!reason.empty()) {
        report.failedParts.push_back({name, reason});
    }
    const TopoDS_Shape shape = transferred ? reader.Shape(1) : TopoDS_Shape();
    if (shape.IsNull()) {
        const occ::handle<Interface_Check> check = process->Check(product.definition);
        if (reason.empty() && !check.IsNull() && check->HasFailed()) {
            report.failedParts.push_back({name, std::string("转换失败：") + check->CFail(1)});
        }
        return; // 没有关联形状的产品，whole 模式的装配树里也不会出现
    }
    const bool isEmptyCompound =
        shape.ShapeType() == TopAbs_COMPOUND && !TopoDS_Iterator(shape).More();
    if (product.hasComponents && isEmptyCompound) {
        return; // 普通装配节点，自身没有几何
    }
    if (!reason.empty() && !HasFaces(shape)) {
        return; // 已计入失败，不再算作空零件
    }

    for (const Piece& piece : ProductSplitter(*process).Split(shape)) {
        std::vector<TopLoc_Location> instances;
        for (const TopLoc_Location& instance : product.instances) {
            for (const TopLoc_Location& placement : piece.placements) {
                instances.push_back(instance * placement);
            }
        }
        ProcessPart(report, cacheDirectory, name, piece.shape, instances);
    }
}

} // namespace

void RunStagedMode(const std::string& stepFile,
                   const std::filesystem::path& cacheDirectory,
                   BenchReport& report)
{
    StageTimer timer(report);
    STEPControl_Reader reader;
    if (reader.ReadFile(stepFile.c_str()) != IFSelect_RetDone) {
        throw std::runtime_error("读取 STEP 文件失败：" + stepFile);
    }
    timer.Finish("read_file");

    const std::vector<Product> products = StructureReader(reader).Read(report);
    DiscardTransferResults(reader);
    timer.Finish("structure");

    reader.StepModel()->InternalParameters.ReadAssemblyLevel =
        DESTEP_Parameters::ReadMode_AssemblyLevel_Shape;
    for (const Product& product : products) {
        const size_t partsBefore = report.parts.size();
        ConvertProduct(reader, product, cacheDirectory, report);
        DiscardTransferResults(reader);
        if (report.parts.size() > partsBefore) {
            SampleConvertMemory(report);
        }
    }
    timer.Finish("convert");
}
