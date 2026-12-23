#include "core/assembly_parts.h"

#include <cstddef>
#include <utility>

#include <NCollection_DataMap.hxx>
#include <NCollection_Sequence.hxx>
#include <TCollection_AsciiString.hxx>
#include <TDataStd_Name.hxx>
#include <TopExp_Explorer.hxx>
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

class PartCollector {
public:
    std::vector<AssemblyPart> parts;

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
            parts.push_back({label, LabelName(label), {}});
        }
        parts[indexByLabel_.Find(label)].instances.push_back(location);
    }

private:
    NCollection_DataMap<TDF_Label, size_t> indexByLabel_;
};

} // namespace

std::vector<AssemblyPart> CollectAssemblyParts(const occ::handle<TDocStd_Document>& document)
{
    PartCollector collector;
    NCollection_Sequence<TDF_Label> roots;
    XCAFDoc_DocumentTool::ShapeTool(document->Main())->GetFreeShapes(roots);
    for (const TDF_Label& root : roots) {
        collector.Visit(root, TopLoc_Location());
    }
    return std::move(collector.parts);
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
