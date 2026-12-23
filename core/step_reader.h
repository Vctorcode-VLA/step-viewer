// 读入的前两步：读 STEP 文件，转换成各零件的精确几何。内部头文件，界面代码不能包含。
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>

#include "core/model_loader.h"

struct SourcePart {
    std::string name;   // UTF-8，可能为空
    TopoDS_Shape shape; // 至少有一个面，不带自身位置
    std::vector<TopLoc_Location> instances;
};

// 按首次出现的顺序返回不重复的零件，不含没有面的。
// 失败和取消的情形与 LoadStepModel 相同，但几何内核的异常原样抛出。
std::vector<SourcePart> ReadSourceParts(const std::filesystem::path& stepFile,
                                        const LoadOptions& options);
