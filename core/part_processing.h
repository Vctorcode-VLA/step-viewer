// 读入的最后一步：用多个线程给各零件求包围盒、划网格。内部头文件，界面代码不能包含。
#pragma once

#include <cstddef>
#include <vector>

#include "core/model_loader.h"
#include "core/step_reader.h"

// 把共用面或边的零件归为一组，返回各组的零件序号；组内和各组首个零件都按 parts 的顺序排列。
// 划网格会往面和边上写三角剖分，所以同一组只能由一个线程依次处理。
std::vector<std::vector<std::size_t>> GroupPartsBySharedShapes(
    const std::vector<SourcePart>& parts);

// 结果与线程数无关。返回或抛出异常前，所有工作线程都已结束，各零件的形状上不残留网格。
LoadedModel ProcessParts(const std::vector<SourcePart>& parts, const LoadOptions& options);
