#include "stepbench/step_product.h"

#include <vector>

#include <Interface_Check.hxx>
#include <Interface_EntityIterator.hxx>
#include <Interface_Graph.hxx>
#include <StepBasic_Product.hxx>
#include <StepBasic_ProductDefinitionFormation.hxx>
#include <StepData_StepModel.hxx>
#include <StepRepr_ProductDefinitionShape.hxx>
#include <StepRepr_RepresentationItem.hxx>
#include <StepRepr_ShapeRepresentationRelationship.hxx>
#include <StepShape_ShapeDefinitionRepresentation.hxx>
#include <StepShape_ShapeRepresentation.hxx>
#include <TCollection_AsciiString.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TCollection_HAsciiString.hxx>
#include <Transfer_Binder.hxx>
#include <Transfer_TransientProcess.hxx>
#include <XSControl_TransferReader.hxx>
#include <XSControl_WorkSession.hxx>

namespace {

// 产品直接关联的形状表示，以及经 SHAPE_REPRESENTATION_RELATIONSHIP 间接关联的
std::vector<occ::handle<StepRepr_Representation>> ProductRepresentations(
    const Interface_Graph& graph,
    const occ::handle<StepBasic_ProductDefinition>& product)
{
    std::vector<occ::handle<StepRepr_Representation>> result;
    Interface_EntityIterator shapes = graph.Sharings(product);
    for (shapes.Start(); shapes.More(); shapes.Next()) {
        if (!shapes.Value()->IsKind(STANDARD_TYPE(StepRepr_ProductDefinitionShape))) {
            continue;
        }
        Interface_EntityIterator definitions = graph.Sharings(shapes.Value());
        for (definitions.Start(); definitions.More(); definitions.Next()) {
            const auto definition =
                occ::down_cast<StepShape_ShapeDefinitionRepresentation>(definitions.Value());
            if (definition.IsNull() || definition->UsedRepresentation().IsNull()) {
                continue;
            }
            const occ::handle<StepRepr_Representation> main = definition->UsedRepresentation();
            result.push_back(main);
            Interface_EntityIterator relations = graph.Sharings(main);
            for (relations.Start(); relations.More(); relations.Next()) {
                // 只认本类型：带变换的子类表示装配关系，不是产品自身的几何
                if (relations.Value()->DynamicType()
                    != STANDARD_TYPE(StepRepr_ShapeRepresentationRelationship)) {
                    continue;
                }
                const auto relation =
                    occ::down_cast<StepRepr_ShapeRepresentationRelationship>(relations.Value());
                const occ::handle<StepRepr_Representation> other =
                    relation->Rep1() == main ? relation->Rep2() : relation->Rep1();
                if (!other.IsNull()) {
                    result.push_back(other);
                }
            }
        }
    }
    return result;
}

} // namespace

std::string ProductName(const occ::handle<StepBasic_ProductDefinition>& product)
{
    if (product->Formation().IsNull() || product->Formation()->OfProduct().IsNull()) {
        return std::string();
    }
    const occ::handle<StepBasic_Product> item = product->Formation()->OfProduct();
    occ::handle<TCollection_HAsciiString> name = item->Name();
    if (name.IsNull() || name->UsefullLength() == 0) {
        name = item->Id();
    }
    if (name.IsNull()) {
        return std::string();
    }
    // 经过一次扩展字符串，与 whole 模式从 XCAF 文档取出的名称一致
    return TCollection_AsciiString(TCollection_ExtendedString(name->String(), true)).ToCString();
}

std::string MissingGeometryReason(XSControl_Reader& reader,
                                  const occ::handle<StepBasic_ProductDefinition>& product)
{
    const occ::handle<XSControl_TransferReader>& transferReader = reader.WS()->TransferReader();
    const occ::handle<Transfer_TransientProcess>& process = transferReader->TransientProcess();
    const auto model = occ::down_cast<StepData_StepModel>(reader.Model());
    int missing = 0;
    std::string example;
    for (const auto& representation : ProductRepresentations(reader.WS()->Graph(), product)) {
        const auto shapes = occ::down_cast<StepShape_ShapeRepresentation>(representation);
        if (shapes.IsNull()) {
            continue;
        }
        for (int i = 1; i <= shapes->NbItems(); ++i) {
            const occ::handle<StepRepr_RepresentationItem> item = shapes->ItemsValue(i);
            if (item.IsNull() || !transferReader->Recognize(item) || process->IsBound(item)) {
                continue;
            }
            if (++missing == 1) {
                example = "#" + std::to_string(model->IdentLabel(item)) + " "
                          + item->DynamicType()->Name();
                const occ::handle<Interface_Check> check = process->Check(item);
                if (!check.IsNull() && check->HasFailed()) {
                    example += std::string("，") + check->CFail(1);
                }
            }
        }
    }
    if (missing == 0) {
        return std::string();
    }
    return "有 " + std::to_string(missing) + " 个几何项没有转换出结果，例如 " + example;
}
