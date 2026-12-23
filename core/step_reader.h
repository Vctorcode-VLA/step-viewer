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
    std::vector<ColorBytes> faceColors;     // 含义同 ModelPart，顺序是 TopExp_Explorer 遍历 shape 的面的顺序
    std::vector<ColorBytes> instanceColors; // 含义同 ModelPart
};

struct SourceModel {
    std::vector<SourcePart> parts;   // 不重复的零件，按首次出现的顺序，不含没有面的
    std::vector<AssemblyNode> nodes; // 含义同 LoadedModel::nodes，part 指向上面的 parts
};

// 失败和取消的情形与 LoadStepModel 相同，但几何内核的异常原样抛出。
SourceModel ReadSourceParts(const std::filesystem::path& stepFile, const LoadOptions& options);
