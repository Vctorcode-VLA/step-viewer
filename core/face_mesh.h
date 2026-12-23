// 从已划好网格的形状上取三角剖分：写网格文件和提取内存网格共用。
#pragma once

#include <cstdint>
#include <vector>

#include <Poly_Triangulation.hxx>
#include <Standard_Handle.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Trsf.hxx>

#include "core/mesh_data.h"

struct FaceMesh {
    occ::handle<Poly_Triangulation> triangulation; // 可能为空
    gp_Trsf placement;
    bool reversed = false;

    int VertexCount() const { return triangulation.IsNull() ? 0 : triangulation->NbNodes(); }
    int TriangleCount() const { return triangulation.IsNull() ? 0 : triangulation->NbTriangles(); }
};

struct ShapeFaceMeshes {
    std::vector<FaceMesh> faces; // 按 TopExp_Explorer 的顺序
    std::uint32_t vertexCount = 0;
    std::uint32_t triangleCount = 0;
};

// 列出 shape 各面的三角剖分，不复制顶点。剖分缺少法向时会就地补算。
// 数量超出 uint32 时抛出 std::runtime_error。
ShapeFaceMeshes CollectFaceMeshes(const TopoDS_Shape& shape);

// 把一个面的数据追加到 values 末尾。firstVertex 是这个面的首个顶点在整个零件里的序号。
void AppendPositions(const FaceMesh& mesh, std::vector<float>& values);
void AppendNormals(const FaceMesh& mesh, std::vector<float>& values);
void AppendIndices(const FaceMesh& mesh,
                   std::uint32_t firstVertex,
                   std::vector<std::uint32_t>& values);

// 把 shape 上已有的三角剖分复制成内存网格，失败情形与 CollectFaceMeshes 相同。
MeshData ExtractMesh(const TopoDS_Shape& shape);
