#include "core/assembly_parts.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <NCollection_DataMap.hxx>
#include <NCollection_Sequence.hxx>
#include <Quantity_Color.hxx>
#include <TCollection_AsciiString.hxx>
#include <TDataStd_Name.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Iterator.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

namespace {

std::string LabelName(const TDF_Label& label)
{
    occ::handle<TDataStd_Name> name;
    if (!label.FindAttribute(TDataStd_Name::GetID(), name)) {
        return std::string();
    }
    return TCollection_AsciiString(name->Get()).ToCString();
}

bool HasColor(const ColorBytes& color)
{
    return color[3] != 0;
}

// 标签自己的颜色，没有时 HasColor 为假。曲线颜色（XCAFDoc_ColorCurv）只用于线框，不取。
ColorBytes LabelColor(const TDF_Label& label)
{
    Quantity_Color color;
    if (!XCAFDoc_ColorTool::GetColor(label, XCAFDoc_ColorSurf, color)
        && !XCAFDoc_ColorTool::GetColor(label, XCAFDoc_ColorGen, color)) {
        return ColorBytes{};
    }
    // Quantity_Color 内部是线性值，按 sRGB 取回的才是 STEP 文件里写的数
    double red = 0.0, green = 0.0, blue = 0.0;
    color.Values(red, green, blue, Quantity_TOC_sRGB);
    const auto toByte = [](double value) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    };
    return {toByte(red), toByte(green), toByte(blue), 255};
}

// 带位置比较，所以同一个 TShape 以不同位置出现时各有各的颜色
using ShapeColors = NCollection_DataMap<TopoDS_Shape, ColorBytes, TopTools_ShapeMapHasher>;

// 按 TopExp_Explorer 的顺序给每个面追加一个颜色。inherited 是包含 shape 的最小的带颜色形状的颜色。
// 自己向下走而不用 TopExp_Explorer，是为了走到一个面时就知道它在哪些实体和壳里，每个面只看一次
void AppendFaceColors(const TopoDS_Shape& shape,
                      const ShapeColors& shapeColors,
                      ColorBytes inherited,
                      std::vector<ColorBytes>& faceColors)
{
    if (shape.ShapeType() > TopAbs_FACE) {
        return; // 不在面里的线、边和顶点
    }
    if (const ColorBytes* own = shapeColors.Seek(shape)) {
        inherited = *own;
    }
    if (shape.ShapeType() == TopAbs_FACE) {
        faceColors.push_back(inherited);
        return;
    }
    for (TopoDS_Iterator child(shape); child.More(); child.Next()) {
        AppendFaceColors(child.Value(), shapeColors, inherited, faceColors);
    }
}

// 没有任何面带颜色时返回空。零件标签自己的颜色不算在内，它属于 instanceColors
std::vector<ColorBytes> CollectFaceColors(const TDF_Label& partLabel)
{
    ShapeColors shapeColors;
    NCollection_Sequence<TDF_Label> subShapes;
    XCAFDoc_ShapeTool::GetSubShapes(partLabel, subShapes);
    for (const TDF_Label& subShape : subShapes) {
        const ColorBytes color = LabelColor(subShape);
        const TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(subShape);
        if (HasColor(color) && !shape.IsNull()) {
            shapeColors.Bind(shape, color);
        }
    }

    std::vector<ColorBytes> faceColors;
    const TopoDS_Shape partShape = XCAFDoc_ShapeTool::GetShape(partLabel);
    if (!shapeColors.IsEmpty() && !partShape.IsNull()) {
        AppendFaceColors(partShape, shapeColors, ColorBytes{}, faceColors);
        if (std::none_of(faceColors.begin(), faceColors.end(), HasColor)) {
            faceColors.clear(); // 带颜色的只有边之类
        }
    }
    return faceColors;
}

// 同一个父节点下，各个被引用的标签已经出现的次数
using OccurrenceCounts = NCollection_DataMap<TDF_Label, std::uint32_t>;

class AssemblyCollector {
public:
    AssemblyContents contents;

    // label 是顶层形状或组件。inherited 是上级装配给下来的颜色，近的优先
    void Visit(const TDF_Label& label,
               TopLoc_Location location,
               std::int32_t parent,
               ColorBytes inherited,
               OccurrenceCounts& siblings)
    {
        TDF_Label product = label;
        ColorBytes color = {}; // 组件标签的颜色优先于它引用的零件或装配标签的
        for (TDF_Label referred; XCAFDoc_ShapeTool::GetReferredShape(product, referred);
             product = referred) {
            location = location * XCAFDoc_ShapeTool::GetLocation(product);
            color = HasColor(color) ? color : LabelColor(product);
        }
        color = HasColor(color) ? color : LabelColor(product);
        color = HasColor(color) ? color : inherited;

        // 名称不取组件标签上的：那里是 NEXT_ASSEMBLY_USAGE_OCCURRENCE 的描述或编号，各家 CAD 写法不一，
        // 还可能是 OpenCASCADE 自动起的
        AssemblyNode node;
        node.name = LabelName(product);
        node.parent = parent;
        if (!siblings.IsBound(product)) {
            siblings.Bind(product, 0);
        }
        node.occurrence = ++siblings.ChangeFind(product);

        if (XCAFDoc_ShapeTool::IsAssembly(product)) {
            const auto index = static_cast<std::int32_t>(contents.nodes.size());
            contents.nodes.push_back(std::move(node));
            NCollection_Sequence<TDF_Label> components;
            XCAFDoc_ShapeTool::GetComponents(product, components);
            OccurrenceCounts children;
            for (const TDF_Label& component : components) {
                Visit(component, location, index, color, children);
            }
            return;
        }

        if (!indexByLabel_.IsBound(product)) {
            indexByLabel_.Bind(product, contents.parts.size());
            contents.parts.push_back({product, node.name, {}, CollectFaceColors(product), {}});
        }
        const std::size_t partIndex = indexByLabel_.Find(product);
        AssemblyPart& part = contents.parts[partIndex];
        node.part = static_cast<std::int32_t>(partIndex);
        node.instance = static_cast<std::int32_t>(part.instances.size());
        contents.nodes.push_back(std::move(node));
        part.instances.push_back(location);
        part.instanceColors.push_back(color);
    }

private:
    NCollection_DataMap<TDF_Label, std::size_t> indexByLabel_;
};

} // namespace

AssemblyContents CollectAssembly(const occ::handle<TDocStd_Document>& document)
{
    AssemblyCollector collector;
    NCollection_Sequence<TDF_Label> roots;
    XCAFDoc_DocumentTool::ShapeTool(document->Main())->GetFreeShapes(roots);
    OccurrenceCounts rootCounts;
    for (const TDF_Label& root : roots) {
        collector.Visit(root, TopLoc_Location(), -1, ColorBytes{}, rootCounts);
    }
    for (AssemblyPart& part : collector.contents.parts) {
        if (std::none_of(part.instanceColors.begin(), part.instanceColors.end(), HasColor)) {
            part.instanceColors.clear();
        }
    }
    return std::move(collector.contents);
}

void MoveOwnLocationToInstances(TopoDS_Shape& shape, std::vector<TopLoc_Location>& instances)
{
    const TopLoc_Location own = shape.Location();
    shape.Location(TopLoc_Location());
    for (TopLoc_Location& instance : instances) {
        instance = instance * own;
    }
}

bool HasFaces(const TopoDS_Shape& shape)
{
    return !shape.IsNull() && TopExp_Explorer(shape, TopAbs_FACE).More();
}
