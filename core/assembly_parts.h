// 从 STEP 转换出的 XCAF 文档里取出不重复的零件和各实例的位置。
#pragma once

#include <string>
#include <vector>

#include <Standard_Handle.hxx>
#include <TDF_Label.hxx>
#include <TDocStd_Document.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>

struct AssemblyPart {
    TDF_Label label;  // 用 XCAFDoc_ShapeTool::GetShape 取形状
    std::string name; // UTF-8，可能为空
    std::vector<TopLoc_Location> instances; // 从根累积的位置，不含形状自带的位置
};

// 零件按首次出现的顺序排列；没有面的零件也在其中。
std::vector<AssemblyPart> CollectAssemblyParts(const occ::handle<TDocStd_Document>& document);

// 把形状自带的位置剥离并乘到各实例的位置上，之后 shape 只反映零件自身坐标系下的几何。
void MoveOwnLocationToInstances(TopoDS_Shape& shape, std::vector<TopLoc_Location>& instances);

bool HasFaces(const TopoDS_Shape& shape);
