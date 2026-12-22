#pragma once

#include <TopoDS_Face.hxx>

// 用自适应 Gauss-Kronrod 积分求面的面积，relativeTolerance 是每段积分的相对误差上限。
//
// OCCT 只有体积有 Gauss-Kronrod 版本（BRepGProp::VolumePropertiesGK），面积没有。
// BRepGProp::SurfaceProperties 的两个重载都不够准：不带 Eps 的点数固定且有上限；带 Eps 的在 U 方向
// 实际不细分，B 样条轮廓的拉伸面误差可达百分之几，返回的误差估计却接近 0（OCCT 8.0.2 实测）。
//
// 积分不收敛时抛出 std::runtime_error。
double FaceArea(const TopoDS_Face& face, double relativeTolerance);
