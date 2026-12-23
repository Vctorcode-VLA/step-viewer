// 装配树节点表的整理。只用标准库，不包含 OpenCASCADE 头文件。
#pragma once

#include <cstdint>
#include <vector>

#include "core/model_loader.h"

// 按 newPartIndex（旧零件序号 → 新序号，-1 表示这个零件被删掉）改写节点表：删掉对应的叶子，
// 重排零件序号，再删掉因此不含任何零件实例的子装配（可能连删几级），parent 跟着改。
// 原本就没有组件的空装配也一并删掉，所以没有零件要删时也要调用。occurrence 不重排，允许有空号。
// nodes 要按先序排列，newPartIndex 要覆盖其中出现的全部零件序号。
void RemapNodeParts(std::vector<AssemblyNode>& nodes,
                    const std::vector<std::int32_t>& newPartIndex);
