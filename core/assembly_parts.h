// 从 STEP 转换出的 XCAF 文档里取出不重复的零件、各实例的位置、装配层级和颜色。
#pragma once

#include <string>
#include <vector>

#include <Standard_Handle.hxx>
#include <TDF_Label.hxx>
#include <TDocStd_Document.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>

#include "core/model_loader.h"

struct AssemblyPart {
    TDF_Label label;  // 用 XCAFDoc_ShapeTool::GetShape 取形状
    std::string name; // UTF-8，可能为空
    std::vector<TopLoc_Location> instances; // 从根累积的位置，不含形状自带的位置
    // 含义同 ModelPart 的同名成员。faceColors 按 TopExp_Explorer 遍历 label 的形状的顺序
    std::vector<ColorBytes> faceColors;
    std::vector<ColorBytes> instanceColors;
};

struct AssemblyContents {
    std::vector<AssemblyPart> parts; // 按首次出现的顺序；没有面的零件也在其中
    // 含义同 LoadedModel::nodes，part 指向上面的 parts。可能有不含零件实例的空装配，由 RemapNodeParts 删掉
    std::vector<AssemblyNode> nodes;
};

// 颜色的优先顺序与 OpenCASCADE 的显示规则（XCAFPrs::CollectStyleSettings）一致，从高到低：
// 面自己的，包含它的壳或实体的（越小的越优先），组件的，零件的，上级装配的（从近到远）。
// 前两种进 faceColors，其余按实例解出一个结果，进 instanceColors。
// 不处理：SHUO（装配里对某一个深层实例单独改色）、图层颜色、标为不可见的形状、透明度。
AssemblyContents CollectAssembly(const occ::handle<TDocStd_Document>& document);

// 把形状自带的位置剥离并乘到各实例的位置上，之后 shape 只反映零件自身坐标系下的几何。
void MoveOwnLocationToInstances(TopoDS_Shape& shape, std::vector<TopLoc_Location>& instances);

bool HasFaces(const TopoDS_Shape& shape);
