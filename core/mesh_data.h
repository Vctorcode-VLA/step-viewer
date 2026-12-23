// 内存里的零件网格，布局与 mesh_file.h 描述的文件一致。只用标准库类型，界面代码可以直接包含。
#pragma once

#include <cstdint>
#include <vector>

struct MeshFaceRange {
    std::uint32_t firstTriangle = 0;
    std::uint32_t triangleCount = 0; // 没有划出网格的面为 0
};

// 面的顺序与 TopExp_Explorer 遍历零件的顺序一致，顶点不跨面共享。
struct MeshData {
    std::vector<float> positions;       // 每个顶点 3 个
    std::vector<float> normals;         // 每个顶点 3 个
    std::vector<std::uint32_t> indices; // 每个三角形 3 个顶点序号
    std::vector<MeshFaceRange> faces;
};
