// 判断网格是否封闭，剖切时只给封闭的零件封口。只用标准库，不包含 OpenCASCADE 头文件。
#pragma once

#include "core/mesh_data.h"

// 网格的每条边是否都被偶数个三角形共用。顶点按位置的数值识别（网格里顶点不跨面共享，
// 相邻两个面在公共边上各有一份位置相同的顶点）。没有三角形时返回 false。
bool IsClosedMesh(const MeshData& mesh);
