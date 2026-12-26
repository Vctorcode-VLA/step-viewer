// 零件坐标系的原点和三根轴，从实例矩阵里取。只用标准库，不含 Qt。
#pragma once

#include <array>

struct PartAxes {
    std::array<double, 3> origin = {}; // 世界坐标
    // X、Y、Z 三根轴在世界坐标系里的单位方向。实例带镜像时三者是左手系
    std::array<std::array<double, 3>, 3> directions = {};
};

// matrix 是零件自身坐标系到世界坐标系的 3x4 矩阵，行主序，第 4 列是平移（ModelPart::instances）
PartAxes PartAxesOf(const std::array<double, 12>& matrix);
