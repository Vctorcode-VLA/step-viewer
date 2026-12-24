// 从零件的形状上取测量用的精确几何参数。内部头文件，界面代码不能包含。
#pragma once

#include <TopoDS_Shape.hxx>

#include "core/face_mesh.h"
#include "core/part_geometry.h"

// 取 shape 各面、边、顶点的几何参数。shape 上要已经有显示用的网格（边的折线取自它），
// meshFaces 是 CollectFaceMeshes(shape) 的结果，用来把各面三角剖分里的节点序号换成 MeshData 的顶点序号。
// 某个面或某条边的参数取不出来时记为 Other，不影响其余的；内存不足时抛出异常。
PartGeometry ExtractPartGeometry(const TopoDS_Shape& shape, const ShapeFaceMeshes& meshFaces);
