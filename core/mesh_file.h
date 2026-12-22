// 网格缓存文件（暂定格式，小端）：
//   8 字节标识 "STPVMESH"，uint32 格式号，uint32 顶点数 V，uint32 三角形数 T，uint32 面数 F，
//   float32 位置 x3V，float32 法向 x3V，uint32 顶点序号 x3T，
//   每个面一条 (uint32 首个三角形序号, uint32 三角形数)。
// 面的顺序与 TopExp_Explorer 遍历零件的顺序一致，顶点不跨面共享。
#pragma once

#include <cstdint>
#include <filesystem>

#include <TopoDS_Shape.hxx>

struct MeshFileStats {
    std::uint32_t triangles = 0;
    std::uint32_t facesWithoutMesh = 0; // 没有划出网格的面，文件里三角形数记为 0
    std::uint64_t fileBytes = 0;
};

// 把 shape 上已有的三角剖分写成文件。剖分缺少法向时会就地补算。
// 写入失败或数量超出 uint32 时抛出 std::runtime_error。
MeshFileStats WriteMeshFile(const TopoDS_Shape& shape, const std::filesystem::path& path);
