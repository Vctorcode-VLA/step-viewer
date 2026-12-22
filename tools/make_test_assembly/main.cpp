// 生成合成 STEP 装配体，用于内存测试。
// 装配树为三层：根装配 -> 子装配 -> 零件实例。同样的参数生成同样的文件。
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include <APIHeaderSection_MakeHeader.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Tool.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Interface_Static.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Message_Printer.hxx>
#include <NCollection_HArray1.hxx>
#include <NCollection_List.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <StepData_StepModel.hxx>
#include <TCollection_HAsciiString.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include "common/utf8_args.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Options {
    std::string out;
    int parts = 0;
    int instances = 0;
    int features = 0;
    int groups = 1;
};

struct Part {
    TopoDS_Shape shape;
    double footprint = 0.0; // XY 平面内外接圆直径，用于排布实例
    double height = 0.0;
};

void PrintUsage()
{
    std::fputs("用法：make_test_assembly --out <文件.step> --parts <N> --instances <M> "
               "--features <K> [--groups <G>]\n"
               "  N、M、K、G 都是正整数，G 默认为 1 且不能大于 N。\n",
               stderr);
}

bool ParsePositiveInt(const std::string& text, int& value)
{
    if (text.empty() || text.size() > 7
        || text.find_first_not_of("0123456789") != std::string::npos) {
        return false;
    }
    value = std::atoi(text.c_str());
    return value > 0;
}

bool ParseOptions(const std::vector<std::string>& args, Options& options)
{
    for (size_t i = 1; i < args.size(); i += 2) {
        if (i + 1 >= args.size()) {
            return false;
        }
        const std::string& name = args[i];
        const std::string& value = args[i + 1];
        bool ok = false;
        if (name == "--out") {
            options.out = value;
            ok = !value.empty();
        } else if (name == "--parts") {
            ok = ParsePositiveInt(value, options.parts);
        } else if (name == "--instances") {
            ok = ParsePositiveInt(value, options.instances);
        } else if (name == "--features") {
            ok = ParsePositiveInt(value, options.features);
        } else if (name == "--groups") {
            ok = ParsePositiveInt(value, options.groups);
        }
        if (!ok) {
            return false;
        }
    }
    return !options.out.empty() && options.parts > 0 && options.instances > 0
           && options.features > 0 && options.groups <= options.parts;
}

// 解析曲面零件：竖边倒圆角的长方体，打 features 个圆柱通孔。以原点为 XY 中心。
Part MakeDrilledPlate(int index, int features)
{
    // 孔多时放大零件，避免孔过小
    const double scale = std::max(1.0, std::sqrt(features / 12.0));
    // index * 0.01 保证每个零件的尺寸都不同
    const double length = (60.0 + (index % 17) * 3.0 + index * 0.01) * scale;
    const double width = (40.0 + (index % 11) * 2.0) * scale;
    const double height = 8.0 + (index % 7);
    const double filletRadius = 3.0 + (index % 4);

    const TopoDS_Shape box =
        BRepPrimAPI_MakeBox(gp_Pnt(-length / 2, -width / 2, 0.0), length, width, height).Shape();

    BRepFilletAPI_MakeFillet fillet(box);
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> edges;
    TopExp::MapShapes(box, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(edges(i));
        TopoDS_Vertex first, last;
        TopExp::Vertices(edge, first, last);
        if (std::abs(BRep_Tool::Pnt(first).Z() - BRep_Tool::Pnt(last).Z()) > height / 2) {
            fillet.Add(filletRadius, edge);
        }
    }
    const TopoDS_Shape plate = fillet.Shape();

    // 孔排在避开圆角和边界的矩形区域内，每个孔独占一个网格单元
    const double margin = filletRadius + 1.0;
    const double areaX = length - 2 * margin;
    const double areaY = width - 2 * margin;
    const int columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(features * areaX / areaY))));
    const int rows = (features + columns - 1) / columns;
    const double cellX = areaX / columns;
    const double cellY = areaY / rows;
    const double cell = std::min(cellX, cellY);

    NCollection_List<TopoDS_Shape> arguments;
    NCollection_List<TopoDS_Shape> tools;
    arguments.Append(plate);
    for (int hole = 0; hole < features; ++hole) {
        // 半径不超过 0.36 单元，偏移不超过 0.1 单元，所以相邻孔不会相交
        const double radius = cell * (0.2 + 0.04 * ((index + hole) % 5));
        const double shift = cell * 0.05 * ((index + 2 * hole) % 3);
        const double x = -areaX / 2 + cellX * (hole % columns + 0.5) + shift;
        const double y = -areaY / 2 + cellY * (hole / columns + 0.5);
        const gp_Ax2 axis(gp_Pnt(x, y, -1.0), gp_Dir(0.0, 0.0, 1.0));
        tools.Append(BRepPrimAPI_MakeCylinder(axis, radius, height + 2.0).Shape());
    }
    BRepAlgoAPI_Cut cut;
    cut.SetArguments(arguments);
    cut.SetTools(tools);
    cut.Build();

    Part part;
    if (cut.IsDone() && !cut.HasErrors()) {
        // 布尔运算的结果包在 Compound 里，取出其中的实体
        TopExp_Explorer solids(cut.Shape(), TopAbs_SOLID);
        if (solids.More()) {
            part.shape = solids.Current();
        }
    }
    part.footprint = std::hypot(length, width);
    part.height = height;
    return part;
}

// 自由曲线零件：周期 B 样条围成的波浪轮廓拉伸成实体，插值点数随 features 增加。
Part MakeSplinePrism(int index, int features)
{
    const int pointCount = 12 + 2 * features;
    const int lobes = 3 + index % std::max(1, std::min(5, pointCount / 4 - 2));
    const double baseRadius = 25.0 + (index % 13) + index * 0.01;
    const double height = 10.0 + (index % 9);

    occ::handle<NCollection_HArray1<gp_Pnt>> points =
        new NCollection_HArray1<gp_Pnt>(1, pointCount);
    for (int i = 0; i < pointCount; ++i) {
        const double angle = 2 * kPi * i / pointCount;
        const double radius = baseRadius * (1.0 + 0.15 * std::sin(lobes * angle + index));
        points->SetValue(i + 1, gp_Pnt(radius * std::cos(angle), radius * std::sin(angle), 0.0));
    }

    Part part;
    GeomAPI_Interpolate interpolate(points, true, 1.0e-6);
    interpolate.Perform();
    if (!interpolate.IsDone()) {
        return part;
    }
    const TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(interpolate.Curve()).Edge();
    const TopoDS_Face face =
        BRepBuilderAPI_MakeFace(BRepBuilderAPI_MakeWire(edge).Wire(), true).Face();
    part.shape = BRepPrimAPI_MakePrism(face, gp_Vec(0.0, 0.0, height)).Shape();
    // 插值曲线在点之间可能略超出采样半径，留出余量
    part.footprint = 2 * baseRadius * 1.25;
    part.height = height;
    return part;
}

std::string NumberedName(const char* prefix, int number)
{
    char digits[16];
    std::snprintf(digits, sizeof(digits), "-%04d", number);
    return prefix + std::string(digits);
}

void SetName(const TDF_Label& label, const std::string& utf8Name)
{
    TDataStd_Name::Set(label, TCollection_ExtendedString(utf8Name.c_str(), true));
}

bool BuildDocument(const Options& options, const occ::handle<TDocStd_Document>& document)
{
    std::vector<Part> parts;
    double cell = 0.0;
    double maxHeight = 0.0;
    for (int i = 0; i < options.parts; ++i) {
        const Part part = (i % 4 == 3) ? MakeSplinePrism(i, options.features)
                                       : MakeDrilledPlate(i, options.features);
        if (part.shape.IsNull()) {
            std::fprintf(stderr, "错误：零件 %d 建模失败\n", i + 1);
            return false;
        }
        cell = std::max(cell, part.footprint * 1.2);
        maxHeight = std::max(maxHeight, part.height);
        parts.push_back(part);
    }

    const occ::handle<XCAFDoc_ShapeTool> shapeTool =
        XCAFDoc_DocumentTool::ShapeTool(document->Main());
    const TDF_Label root = shapeTool->NewShape();
    SetName(root, "测试装配体");

    std::vector<TDF_Label> groups;
    for (int g = 0; g < options.groups; ++g) {
        groups.push_back(shapeTool->NewShape());
        SetName(groups.back(), NumberedName("子装配", g + 1));
    }

    for (int i = 0; i < options.parts; ++i) {
        const TDF_Label partLabel = shapeTool->AddShape(parts[i].shape, false);
        const std::string name = NumberedName(i % 3 == 0 ? "支架" : "bracket", i + 1);
        SetName(partLabel, name);

        // 组内每个零件占一行，每个实例占一列
        const int row = i / options.groups;
        for (int k = 0; k < options.instances; ++k) {
            gp_Trsf placement;
            if (k % 3 == 2) {
                // 绕零件自身中心旋转，不会超出所在单元
                placement.SetRotation(gp_Ax1(gp::Origin(), gp::DZ()), (i + k) % 11 * kPi / 6);
            }
            placement.SetTranslationPart(gp_Vec(k * cell, row * cell, 0.0));
            const TDF_Label component = shapeTool->AddComponent(groups[i % options.groups],
                                                                partLabel,
                                                                TopLoc_Location(placement));
            SetName(component, name + ":" + std::to_string(k + 1));
        }
    }

    // 子装配沿 Z 方向分层摆放
    for (int g = 0; g < options.groups; ++g) {
        gp_Trsf placement;
        placement.SetTranslation(gp_Vec(10.0 * g, 0.0, g * maxHeight * 2));
        const TDF_Label component =
            shapeTool->AddComponent(root, groups[g], TopLoc_Location(placement));
        SetName(component, NumberedName("子装配", g + 1));
    }
    shapeTool->UpdateAssemblies();
    return true;
}

bool WriteStep(const occ::handle<TDocStd_Document>& document, const std::string& path)
{
    STEPCAFControl_Writer writer;
    // 这两项要在写入器创建（完成参数注册）之后设置
    if (!Interface_Static::SetCVal("write.step.schema", "AP242DIS")
        || !Interface_Static::SetCVal("write.step.unit", "MM")) {
        return false;
    }
    if (!writer.Transfer(document, STEPControl_AsIs)) {
        return false;
    }
    // 固定文件头里的时间戳，使同样的参数生成同样的文件
    APIHeaderSection_MakeHeader header(writer.ChangeWriter().Model());
    header.SetTimeStamp(new TCollection_HAsciiString("2000-01-01T00:00:00"));
    return writer.Write(path.c_str()) == IFSelect_RetDone;
}

} // namespace

int main()
{
    Options options;
    if (!ParseOptions(Utf8CommandLineArgs(), options)) {
        PrintUsage();
        return 2;
    }
    const auto start = std::chrono::steady_clock::now();

    // 不让 OpenCASCADE 的统计信息混进标准输出的 JSON
    for (const occ::handle<Message_Printer>& printer : Message::DefaultMessenger()->Printers()) {
        printer->SetTraceLevel(Message_Fail);
    }

    try {
        const occ::handle<TDocStd_Document> document = new TDocStd_Document("MDTV-XCAF");
        if (!BuildDocument(options, document)) {
            return 1;
        }
        if (!WriteStep(document, options.out)) {
            std::fprintf(stderr, "错误：写 STEP 文件失败：%s\n", options.out.c_str());
            return 1;
        }
    } catch (const Standard_Failure& failure) {
        std::fprintf(stderr, "错误：OpenCASCADE 异常：%s\n", failure.what());
        return 1;
    }

    std::error_code error;
    const auto bytes = std::filesystem::file_size(std::filesystem::u8path(options.out), error);
    if (error || bytes == 0) {
        std::fprintf(stderr, "错误：输出文件不存在或为空：%s\n", options.out.c_str());
        return 1;
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("{\"parts\":%d,\"instances_total\":%lld,\"groups\":%d,"
                "\"file_bytes\":%llu,\"seconds\":%.2f}\n",
                options.parts,
                static_cast<long long>(options.parts) * options.instances,
                options.groups,
                static_cast<unsigned long long>(bytes),
                seconds);
    return 0;
}
