// 检查读入接口的多线程、取消、共享归组、装配层级和颜色。CTest 用小样例运行，也可以对任意 STEP 文件手工运行。
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRep_Builder.hxx>
#include <Quantity_Color.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include "common/utf8_args.h"
#include "core/assembly_nodes.h"
#include "core/assembly_parts.h"
#include "core/model_loader.h"
#include "core/part_processing.h"
#include "core/step_reader.h"

namespace {

using Clock = std::chrono::steady_clock;

double SecondsBetween(Clock::time_point begin, Clock::time_point end)
{
    return std::chrono::duration<double>(end - begin).count();
}

// 按进度回调里各步骤首次出现的时刻计时
class StageTimer {
public:
    void OnProgress(LoadStage stage)
    {
        const int index = static_cast<int>(stage);
        if (index > last_) {
            last_ = index;
            begins_[index] = Clock::now();
        }
    }

    void Print(const std::string& title) const
    {
        const Clock::time_point end = Clock::now();
        std::printf("%s：读文件 %.2f 秒，转换 %.2f 秒，处理零件 %.2f 秒\n",
                    title.c_str(),
                    SecondsBetween(begins_[0], begins_[1]),
                    SecondsBetween(begins_[1], begins_[2]),
                    SecondsBetween(begins_[2], end));
        std::fflush(stdout);
    }

private:
    int last_ = -1;
    Clock::time_point begins_[3];
};

// 按字节比较，因为要求结果完全相同
template <typename T>
bool SameBytes(const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() == b.size()
           && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

template <std::size_t N>
bool SameBytes(const std::array<double, N>& a, const std::array<double, N>& b)
{
    return std::memcmp(a.data(), b.data(), sizeof(a)) == 0;
}

bool SameGeometry(const PartGeometry& a, const PartGeometry& b)
{
    return SameBytes(a.faces, b.faces) && SameBytes(a.edges, b.edges)
           && SameBytes(a.vertices, b.vertices) && SameBytes(a.edgePoints, b.edgePoints)
           && SameBytes(a.faceEdgeStarts, b.faceEdgeStarts) && SameBytes(a.faceEdges, b.faceEdges);
}

bool SameNodes(const std::vector<AssemblyNode>& a, const std::vector<AssemblyNode>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
        return x.name == y.name && x.parent == y.parent && x.part == y.part
               && x.instance == y.instance && x.occurrence == y.occurrence;
    });
}

// 返回第一个不同的字段，全部相同时返回空字符串
std::string FirstDifference(const LoadedModel& a, const LoadedModel& b)
{
    if (a.parts.size() != b.parts.size()) {
        return "parts 的数量";
    }
    for (std::size_t i = 0; i < a.parts.size(); ++i) {
        const ModelPart& p = a.parts[i];
        const ModelPart& q = b.parts[i];
        const char* field = nullptr;
        if (p.name != q.name) {
            field = "name";
        } else if (!SameBytes(p.mesh.positions, q.mesh.positions)) {
            field = "positions";
        } else if (!SameBytes(p.mesh.normals, q.mesh.normals)) {
            field = "normals";
        } else if (!SameBytes(p.mesh.indices, q.mesh.indices)) {
            field = "indices";
        } else if (!SameBytes(p.mesh.faces, q.mesh.faces)) {
            field = "faces";
        } else if (!SameGeometry(p.geometry, q.geometry)) {
            field = "geometry";
        } else if (!SameBytes(p.bbox, q.bbox)) {
            field = "bbox";
        } else if (!SameBytes(p.instances, q.instances)) {
            field = "instances";
        } else if (p.faceColors != q.faceColors) {
            field = "faceColors";
        } else if (p.instanceColors != q.instanceColors) {
            field = "instanceColors";
        }
        if (field != nullptr) {
            return "第 " + std::to_string(i + 1) + " 个零件的 " + field;
        }
    }
    if (!SameNodes(a.nodes, b.nodes)) {
        return "nodes";
    }
    if (!SameBytes(a.bbox, b.bbox)) {
        return "整体的 bbox";
    }
    if (a.facesWithoutMesh != b.facesWithoutMesh) {
        return "facesWithoutMesh";
    }
    return a.failedParts != b.failedParts ? "failedParts" : "";
}

std::size_t CountFaces(const TopoDS_Shape& shape)
{
    std::size_t count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

void PrintGroups(const std::vector<SourcePart>& parts)
{
    const std::vector<std::vector<std::size_t>> groups = GroupPartsBySharedShapes(parts);
    std::size_t totalFaces = 0;
    std::size_t largestGroupFaces = 0;
    std::size_t largestGroupParts = 0;
    for (const std::vector<std::size_t>& group : groups) {
        std::size_t faces = 0;
        for (const std::size_t index : group) {
            faces += CountFaces(parts[index].shape);
        }
        totalFaces += faces;
        if (faces > largestGroupFaces) {
            largestGroupFaces = faces;
            largestGroupParts = group.size();
        }
    }
    std::printf("零件 %zu 个，共 %zu 个面；分成 %zu 组，最大的组有 %zu 个面、%zu 个零件\n",
                parts.size(), totalFaces, groups.size(), largestGroupFaces, largestGroupParts);
}

// 先单线程读一次作基准，再用各线程数各读 repeat 次，与基准比较
bool CompareThreadCounts(const std::filesystem::path& file,
                         int repeat,
                         const std::vector<unsigned>& threadCounts)
{
    LoadedModel baseline;
    {
        StageTimer timer;
        LoadOptions options;
        options.threadCount = 1;
        options.onProgress = [&timer](LoadStage stage, double) { timer.OnProgress(stage); };
        // 与 LoadStepModel 的步骤相同，分开调用是为了统计归组情况而不必多读一次文件
        const SourceModel source = ReadSourceParts(file, options);
        baseline = ProcessParts(source, options);
        timer.Print("基准，1 个线程");
        PrintGroups(source.parts);
    }
    std::printf("有网格的零件 %zu 个，失败 %zu 个，没有网格的面 %llu 个\n",
                baseline.parts.size(),
                baseline.failedParts.size(),
                static_cast<unsigned long long>(baseline.facesWithoutMesh));

    bool allSame = true;
    for (const unsigned threadCount : threadCounts) {
        for (int run = 1; run <= repeat; ++run) {
            StageTimer timer;
            LoadOptions options;
            options.threadCount = threadCount;
            options.onProgress = [&timer](LoadStage stage, double) { timer.OnProgress(stage); };
            const LoadedModel model = LoadStepModel(file, options);
            timer.Print(std::to_string(threadCount) + " 个线程，第 " + std::to_string(run) + " 次");
            const std::string difference = FirstDifference(baseline, model);
            std::printf("  与基准%s%s\n",
                        difference.empty() ? "相同" : "不同：",
                        difference.c_str());
            allSame = allSame && difference.empty();
        }
    }
    return allSame;
}

// 在指定步骤的进度到达 fraction 时取消。事先置位只会走到第一个取消点，所以要在途中置位
bool CancelsAt(const std::filesystem::path& file,
               unsigned threadCount,
               const char* title,
               LoadStage cancelStage,
               double fraction)
{
    std::atomic<bool> cancelRequested{false};
    Clock::time_point cancelTime;
    LoadOptions options;
    options.threadCount = threadCount;
    options.cancelRequested = &cancelRequested;
    options.onProgress = [&](LoadStage stage, double value) {
        if (!cancelRequested && stage == cancelStage && value >= fraction) {
            cancelTime = Clock::now();
            cancelRequested = true;
        }
    };
    const char* outcome = "没有抛出异常";
    bool isCancelled = false;
    try {
        LoadStepModel(file, options);
    } catch (const LoadCancelled&) {
        isCancelled = true;
    } catch (const std::exception&) {
        outcome = "抛出了别的异常";
    }
    if (isCancelled) {
        std::printf("%s取消：%.3f 秒后返回\n", title, SecondsBetween(cancelTime, Clock::now()));
    } else {
        std::printf("%s取消：错误，%s\n", title, outcome);
    }
    std::fflush(stdout);
    return isCancelled;
}

bool CancelsInEveryStage(const std::filesystem::path& file, unsigned threadCount)
{
    bool allCancelled = true;
    const auto check = [&](const char* title, LoadStage stage, double fraction) {
        allCancelled = CancelsAt(file, threadCount, title, stage, fraction) && allCancelled;
    };
    check("读文件途中", LoadStage::ReadFile, 0.5);
    check("读完文件时", LoadStage::ReadFile, 1.0); // 之后建立实体的一段不能中断，返回最慢
    check("转换开始时", LoadStage::Transfer, 0.0);
    check("转换途中", LoadStage::Transfer, 0.5);
    check("处理零件开始时", LoadStage::ProcessParts, 0.0);
    // 第一个零件完成时，其他线程还在工作。各线程有没有提前停下，只能从打印的耗时看：
    // 即使它们把剩下的零件都做完，最后也会抛出 LoadCancelled
    check("处理零件途中", LoadStage::ProcessParts, 1e-9);
    return allCancelled;
}

TopoDS_Compound MakeCompound(const std::vector<TopoDS_Shape>& children)
{
    TopoDS_Compound compound;
    const BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& child : children) {
        builder.Add(compound, child);
    }
    return compound;
}

// 零件 0 和 2 以不同位置共用一个面，1 和 3 只共用一条边，4 不与别的零件共用
bool GroupsSharedShapes()
{
    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(10.0, 0.0, 0.0));
    const auto makeFace = [] {
        return BRepBuilderAPI_MakeFace(gp_Pln(), 0.0, 1.0, 0.0, 1.0).Shape();
    };
    const TopoDS_Shape sharedFace = makeFace();
    const TopoDS_Shape faceWithSharedEdge = makeFace();
    const TopoDS_Shape sharedEdge = TopExp_Explorer(faceWithSharedEdge, TopAbs_EDGE).Current();
    const std::vector<SourcePart> parts = {
        {"", MakeCompound({sharedFace}), {}, {}, {}},
        {"", MakeCompound({faceWithSharedEdge}), {}, {}, {}},
        {"", MakeCompound({sharedFace.Moved(shift)}), {}, {}, {}},
        {"", MakeCompound({makeFace(), sharedEdge.Moved(shift)}), {}, {}, {}},
        {"", MakeCompound({makeFace()}), {}, {}, {}},
    };
    const std::vector<std::vector<std::size_t>> expected = {{0, 2}, {1, 3}, {4}};
    if (GroupPartsBySharedShapes(parts) != expected) {
        std::puts("错误：共用面或边的零件没有归到同一组");
        return false;
    }
    return true;
}

bool Expect(bool condition, const char* message)
{
    if (!condition) {
        std::printf("错误：%s\n", message);
    }
    return condition;
}

// LoadedModel::nodes 注释里的 5 条。照字面写，不与 core/model_cache.cpp 的核对共用代码
bool NodesAreConsistent(const LoadedModel& model)
{
    const std::vector<AssemblyNode>& nodes = model.nodes;
    const int count = static_cast<int>(nodes.size());
    std::vector<int> leaves(nodes.size(), 0);          // 各节点下面的零件实例数
    std::vector<int> lastInstance(model.parts.size(), -1); // 各零件最近一个叶子的 instance
    for (int i = 0; i < count; ++i) {
        const AssemblyNode& node = nodes[i];
        int candidate = i - 1;
        while (candidate != -1 && candidate != node.parent) {
            candidate = nodes[candidate].parent;
        }
        if (candidate != node.parent || (node.parent != -1 && nodes[node.parent].part != -1)) {
            return false;
        }
        if (node.part == -1) {
            if (node.instance != -1) {
                return false;
            }
            continue;
        }
        if (node.part < 0 || node.part >= static_cast<int>(model.parts.size())
            || node.instance != lastInstance[node.part] + 1) {
            return false;
        }
        lastInstance[node.part] = node.instance;
        for (int ancestor = node.parent; ancestor != -1; ancestor = nodes[ancestor].parent) {
            ++leaves[ancestor];
        }
    }
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        if (lastInstance[i] + 1 != static_cast<int>(model.parts[i].instances.size())) {
            return false;
        }
    }
    for (int i = 0; i < count; ++i) {
        if (nodes[i].part == -1 && leaves[i] == 0) {
            return false;
        }
    }
    return true;
}

// 样例的结构见 tools/make_test_assembly/main.cpp：4 个零件，每个 3 个实例，第 i 个零件属于第 i % 2 个子装配
bool BuildsHierarchy(const std::filesystem::path& file)
{
    const LoadedModel model = LoadStepModel(file);
    if (!Expect(NodesAreConsistent(model), "节点表不满足 LoadedModel::nodes 的约定")
        || !Expect(model.nodes.size() == 1 + 2 + 4 * 3, "节点数不对")) {
        return false;
    }
    for (const ModelPart& part : model.parts) {
        if (!Expect(part.meshIsClosed, "样例的实体零件没有判为网格封闭")) {
            return false;
        }
    }
    const std::string partNames[] = {"支架-0001", "bracket-0002", "bracket-0003", "支架-0004"};
    const std::string groupNames[] = {"子装配-0001", "子装配-0002"};
    int rootCount = 0;
    int groupCount = 0;
    int leafCount = 0;
    std::vector<double> lastX(model.parts.size(), -1e9);
    for (const AssemblyNode& node : model.nodes) {
        if (node.parent == -1) {
            ++rootCount;
            if (!Expect(node.name == "测试装配体" && node.part == -1, "顶层不是“测试装配体”")) {
                return false;
            }
            continue;
        }
        const AssemblyNode& parent = model.nodes[node.parent];
        if (node.part == -1) {
            if (!Expect(groupCount < 2 && node.name == groupNames[groupCount]
                            && parent.parent == -1 && node.occurrence == 1,
                        "子装配的名称或位置不对")) {
                return false;
            }
            ++groupCount;
            continue;
        }
        ++leafCount;
        const auto number =
            std::find(std::begin(partNames), std::end(partNames), node.name) - partNames;
        if (!Expect(number < 4 && parent.name == groupNames[number % 2]
                        && model.parts[node.part].name == node.name,
                    "零件实例挂错了上级，或名称与零件不符")
            || !Expect(node.occurrence == static_cast<std::uint32_t>(node.instance) + 1,
                       "occurrence 不是 1、2、3")) {
            return false;
        }
        // 第 k 个实例沿 X 排在第 k 列，两个子装配沿 Z 错开，由此核对叶子指向的矩阵
        const std::array<double, 12>& matrix = model.parts[node.part].instances[node.instance];
        if (!Expect(matrix[3] > lastX[node.part] && (matrix[11] > 1.0) == (number % 2 == 1),
                    "叶子与实例的位置对不上")) {
            return false;
        }
        lastX[node.part] = matrix[3];
    }
    return Expect(rootCount == 1 && groupCount == 2 && leafCount == 12, "各级节点的个数不对");
}

// 删掉零件 1 和 3，零件 2 变成 1
bool RemovesNodesOfRemovedParts()
{
    std::vector<AssemblyNode> nodes = {
        {"总装", -1, -1, -1, 1},
        {"原本就空", 0, -1, -1, 1},
        {"连删的外层", 0, -1, -1, 1},
        {"连删的内层", 2, -1, -1, 1},
        {"零件1", 3, 1, 0, 1},
        {"零件3", 2, 3, 0, 1},
        {"留下的装配", 0, -1, -1, 1},
        {"零件1", 6, 1, 1, 1},
        {"零件2", 6, 2, 0, 1},
        {"零件0", 0, 0, 0, 1},
        {"零件2", 0, 2, 1, 2},
        {"顶层的零件3", -1, 3, 1, 1},
        {"顶层的零件0", -1, 0, 1, 1},
    };
    const std::vector<AssemblyNode> expected = {
        {"总装", -1, -1, -1, 1},
        {"留下的装配", 0, -1, -1, 1},
        {"零件2", 1, 1, 0, 1},
        {"零件0", 0, 0, 0, 1},
        {"零件2", 0, 1, 1, 2},
        {"顶层的零件0", -1, 0, 1, 1},
    };
    RemapNodeParts(nodes, {0, -1, 1, -1});
    return Expect(SameNodes(nodes, expected), "删掉零件后的节点表不对");
}

constexpr ColorBytes kNoColor = {};
constexpr double kPlateHeight = 5.0;

// 测试文档用到的颜色，三个数按 sRGB 设入
struct TestColor {
    double red, green, blue;
    ColorBytes bytes;
};
constexpr TestColor kPlateColor = {0.6, 0.25, 0.75, {153, 64, 191, 255}};
constexpr TestColor kPlateTopColor = {1.0, 0.4, 0.0, {255, 102, 0, 255}};
constexpr TestColor kPinColor = {0.0, 1.0, 0.0, {0, 255, 0, 255}};
constexpr TestColor kPinFaceColor = {0.0, 0.0, 1.0, {0, 0, 255, 255}};
constexpr TestColor kPlateComponentColor = {1.0, 1.0, 0.0, {255, 255, 0, 255}};
constexpr TestColor kGroupComponentColor = {0.0, 1.0, 1.0, {0, 255, 255, 255}};
constexpr TestColor kGroupColor = {1.0, 0.0, 1.0, {255, 0, 255, 255}};
constexpr TestColor kRootColor = {0.2, 0.4, 0.6, {51, 102, 153, 255}};

Quantity_Color ToOcct(const TestColor& color)
{
    return Quantity_Color(color.red, color.green, color.blue, Quantity_TOC_sRGB);
}

struct ColoredDocument {
    occ::handle<TDocStd_Document> document;
    TopoDS_Shape plateTop; // 底板里有自己颜色的面
    TopoDS_Shape pair;     // 两个实体的复合体
    TopoDS_Shape pin;      // 复合体里带颜色的实体，带着它在复合体里的位置
    TopoDS_Shape pinFace;  // 上面这个实体里有自己颜色的面
};

// 总装（有颜色）
//   底板（组件有颜色），底板
//   分组（组件有颜色）：光板，底板
//   分组：光板，底板
//   光板，双体
// 顶层还有一个完全没有颜色的零件。底板和分组自己也有颜色，光板没有
ColoredDocument MakeColoredDocument()
{
    ColoredDocument result;
    result.document = new TDocStd_Document("MDTV-XCAF");
    const TDF_Label main = result.document->Main();
    const occ::handle<XCAFDoc_ShapeTool> shapeTool = XCAFDoc_DocumentTool::ShapeTool(main);
    const occ::handle<XCAFDoc_ColorTool> colorTool = XCAFDoc_DocumentTool::ColorTool(main);
    const auto setName = [](const TDF_Label& label, const char* name) {
        TDataStd_Name::Set(label, TCollection_ExtendedString(name, true));
    };
    const auto addPart = [&](const TopoDS_Shape& shape, const char* name) {
        const TDF_Label label = shapeTool->AddShape(shape, false);
        setName(label, name);
        return label;
    };
    const auto addAssembly = [&](const char* name) {
        const TDF_Label label = shapeTool->NewShape();
        setName(label, name);
        return label;
    };
    const auto addComponent = [&](const TDF_Label& assembly, const TDF_Label& product, double x) {
        gp_Trsf placement;
        placement.SetTranslation(gp_Vec(x, 0.0, 0.0));
        return shapeTool->AddComponent(assembly, product, TopLoc_Location(placement));
    };

    BRepPrimAPI_MakeBox plateBox(20.0, 10.0, kPlateHeight);
    const TDF_Label plate = addPart(plateBox.Shape(), "底板");
    result.plateTop = plateBox.TopFace();
    colorTool->SetColor(plate, ToOcct(kPlateColor), XCAFDoc_ColorSurf);
    // 两种颜色都有时应取 ColorSurf
    colorTool->SetColor(plate, ToOcct(kRootColor), XCAFDoc_ColorGen);
    colorTool->SetColor(shapeTool->AddSubShape(plate, result.plateTop),
                        ToOcct(kPlateTopColor),
                        XCAFDoc_ColorSurf);

    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(8.0, 0.0, 0.0));
    result.pin = BRepPrimAPI_MakeBox(2.0, 2.0, 9.0).Shape().Moved(shift);
    result.pair = MakeCompound({BRepPrimAPI_MakeBox(3.0, 3.0, 3.0).Shape(), result.pin});
    const TDF_Label pair = addPart(result.pair, "双体");
    colorTool->SetColor(
        shapeTool->AddSubShape(pair, result.pin), ToOcct(kPinColor), XCAFDoc_ColorSurf);
    TopExp_Explorer pinFaces(result.pin, TopAbs_FACE);
    pinFaces.Next();
    result.pinFace = pinFaces.Current();
    colorTool->SetColor(
        shapeTool->AddSubShape(pair, result.pinFace), ToOcct(kPinFaceColor), XCAFDoc_ColorSurf);

    const TDF_Label bare = addPart(BRepPrimAPI_MakeBox(4.0, 4.0, 4.0).Shape(), "光板");
    addPart(BRepPrimAPI_MakeBox(6.0, 6.0, 6.0).Shape(), "无色");

    const TDF_Label group = addAssembly("分组");
    colorTool->SetColor(group, ToOcct(kGroupColor), XCAFDoc_ColorSurf);
    addComponent(group, bare, 0.0);
    addComponent(group, plate, 10.0);

    const TDF_Label root = addAssembly("总装");
    colorTool->SetColor(root, ToOcct(kRootColor), XCAFDoc_ColorGen); // 只有 ColorGen 时也要取到
    colorTool->SetColor(
        addComponent(root, plate, 100.0), ToOcct(kPlateComponentColor), XCAFDoc_ColorSurf);
    addComponent(root, plate, 200.0);
    colorTool->SetColor(
        addComponent(root, group, 300.0), ToOcct(kGroupComponentColor), XCAFDoc_ColorSurf);
    addComponent(root, group, 400.0);
    addComponent(root, bare, 500.0);
    addComponent(root, pair, 600.0);
    shapeTool->UpdateAssemblies();
    return result;
}

template <typename Part>
const Part* FindPart(const std::vector<Part>& parts, const char* name)
{
    const auto found = std::find_if(
        parts.begin(), parts.end(), [name](const Part& part) { return part.name == name; });
    if (found == parts.end()) {
        std::printf("错误：没有零件“%s”\n", name);
        return nullptr;
    }
    return &*found;
}

bool ResolvesColorsInDocument(const ColoredDocument& source)
{
    const AssemblyContents assembly = CollectAssembly(source.document);
    const AssemblyPart* plate = FindPart(assembly.parts, "底板");
    const AssemblyPart* pair = FindPart(assembly.parts, "双体");
    const AssemblyPart* bare = FindPart(assembly.parts, "光板");
    const AssemblyPart* uncolored = FindPart(assembly.parts, "无色");
    if (plate == nullptr || pair == nullptr || bare == nullptr || uncolored == nullptr) {
        return false;
    }

    std::vector<ColorBytes> plateFaces;
    for (TopExp_Explorer face(XCAFDoc_ShapeTool::GetShape(plate->label), TopAbs_FACE); face.More();
         face.Next()) {
        plateFaces.push_back(face.Current().IsSame(source.plateTop) ? kPlateTopColor.bytes
                                                                    : kNoColor);
    }
    std::vector<ColorBytes> pairFaces;
    for (TopExp_Explorer solid(source.pair, TopAbs_SOLID); solid.More(); solid.Next()) {
        const ColorBytes solidColor =
            solid.Current().IsSame(source.pin) ? kPinColor.bytes : kNoColor;
        for (TopExp_Explorer face(solid.Current(), TopAbs_FACE); face.More(); face.Next()) {
            pairFaces.push_back(face.Current().IsSame(source.pinFace) ? kPinFaceColor.bytes
                                                                      : solidColor);
        }
    }

    const std::vector<ColorBytes> plateInstances = {
        kPlateComponentColor.bytes, kPlateColor.bytes, kPlateColor.bytes, kPlateColor.bytes};
    const std::vector<ColorBytes> bareInstances = {
        kGroupComponentColor.bytes, kGroupColor.bytes, kRootColor.bytes};
    const std::vector<ColorBytes> pairInstances = {kRootColor.bytes};
    // 都要求值，一次列出全部不对的地方
    const bool results[] = {
        Expect(plate->faceColors == plateFaces, "底板的面颜色不对"),
        Expect(plate->instanceColors == plateInstances, "底板的实例颜色不对"),
        Expect(pair->faceColors == pairFaces, "双体的面颜色不对"),
        Expect(pair->instanceColors == pairInstances, "双体的实例颜色不对"),
        Expect(bare->faceColors.empty(), "光板不该有面颜色"),
        Expect(bare->instanceColors == bareInstances, "光板的实例颜色不对"),
        Expect(uncolored->faceColors.empty() && uncolored->instanceColors.empty(),
               "没有颜色的零件得到了颜色"),
    };
    return std::all_of(std::begin(results), std::end(results), [](bool ok) { return ok; });
}

// 写成 STEP 再读回。组件和装配的颜色经过写出不一定保持原样，只核对底板自己和它顶面的颜色
bool ReadsColorsFromStep(const ColoredDocument& source, const std::filesystem::path& file)
{
    std::filesystem::remove(file); // 上次运行留下的，免得写失败时读到它
    STEPCAFControl_Writer writer;
    if (!Expect(writer.Transfer(source.document, STEPControl_AsIs)
                    && writer.Write(file.u8string().c_str()) == IFSelect_RetDone,
                "写 STEP 文件失败")) {
        return false;
    }

    const LoadedModel model = LoadStepModel(file);
    const ModelPart* plate = FindPart(model.parts, "底板");
    if (plate == nullptr || !Expect(NodesAreConsistent(model), "读回的节点表不自洽")
        || !Expect(plate->mesh.faces.size() == 6 && plate->faceColors.size() == 6,
                   "读回的底板应有 6 个面，每个面一项颜色")
        || !Expect(plate->instances.size() == 4 && plate->instanceColors.size() == 4,
                   "读回的底板应有 4 个实例，每个实例一项颜色")) {
        return false;
    }
    // 第 2 个实例的组件没有颜色，看到的应是底板自己的颜色
    const ColorBytes instanceColor = plate->instanceColors[1];
    for (std::size_t i = 0; i < plate->mesh.faces.size(); ++i) {
        const MeshFaceRange& range = plate->mesh.faces[i];
        bool isTop = range.triangleCount > 0;
        for (std::uint32_t k = 3 * range.firstTriangle;
             k < 3 * (range.firstTriangle + range.triangleCount);
             ++k) {
            const float z = plate->mesh.positions[3 * plate->mesh.indices[k] + 2];
            isTop = isTop && std::abs(z - kPlateHeight) < 1e-4;
        }
        const ColorBytes own = plate->faceColors[i];
        const ColorBytes shown = own[3] != 0 ? own : instanceColor;
        const ColorBytes expected = isTop ? kPlateTopColor.bytes : kPlateColor.bytes;
        if (shown != expected) {
            std::printf("错误：读回的第 %zu 个面颜色是 %d %d %d，应为 %d %d %d\n",
                        i + 1, shown[0], shown[1], shown[2], expected[0], expected[1], expected[2]);
            return false;
        }
    }
    return true;
}

bool ResolvesColors(const std::filesystem::path& file)
{
    const ColoredDocument source = MakeColoredDocument();
    const bool isDocumentRight = ResolvesColorsInDocument(source);
    return ReadsColorsFromStep(source, file) && isDocumentRight;
}

int Usage()
{
    std::fputs("用法：\n"
               "  check_model_loading compare <文件.step> <重复次数> <线程数>...\n"
               "  check_model_loading cancel <文件.step> <线程数>\n"
               "  check_model_loading grouping\n"
               "  check_model_loading hierarchy <small_assembly.step>\n"
               "  check_model_loading node-removal\n"
               "  check_model_loading colors <写出的文件.step>\n",
               stderr);
    return 2;
}

} // namespace

int main()
{
    const std::vector<std::string> args = Utf8CommandLineArgs();
    const std::string mode = args.size() > 1 ? args[1] : "";
    const auto number = [&args](std::size_t index) { return std::atoi(args[index].c_str()); };
    try {
        bool isPassed = false;
        if (mode == "compare" && args.size() >= 5) {
            std::vector<unsigned> threadCounts;
            for (std::size_t i = 4; i < args.size(); ++i) {
                threadCounts.push_back(number(i));
            }
            isPassed =
                CompareThreadCounts(std::filesystem::u8path(args[2]), number(3), threadCounts);
        } else if (mode == "cancel" && args.size() == 4) {
            isPassed = CancelsInEveryStage(std::filesystem::u8path(args[2]), number(3));
        } else if (mode == "grouping" && args.size() == 2) {
            isPassed = GroupsSharedShapes();
        } else if (mode == "hierarchy" && args.size() == 3) {
            isPassed = BuildsHierarchy(std::filesystem::u8path(args[2]));
        } else if (mode == "node-removal" && args.size() == 2) {
            isPassed = RemovesNodesOfRemovedParts();
        } else if (mode == "colors" && args.size() == 3) {
            isPassed = ResolvesColors(std::filesystem::u8path(args[2]));
        } else {
            return Usage();
        }
        std::puts(isPassed ? "通过" : "未通过");
        return isPassed ? 0 : 1;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
}
