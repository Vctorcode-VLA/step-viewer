// 零件显示什么颜色：调色板和各实例的代表色。三维视图和装配树的色块共用。不含 Qt。
#pragma once

#include <array>
#include <cstddef>
#include <iterator>

#include "core/model_loader.h"

// 按零件序号循环取色，用于文件里没有给颜色的零件和“按零件区分”。红、绿、蓝，0 到 1，直接当作显示值用
inline constexpr float kPartColors[][3] = {
    {0.36f, 0.56f, 0.78f}, {0.90f, 0.60f, 0.34f}, {0.45f, 0.70f, 0.47f}, {0.80f, 0.42f, 0.42f},
    {0.60f, 0.52f, 0.76f}, {0.86f, 0.76f, 0.40f}, {0.38f, 0.70f, 0.72f}, {0.83f, 0.55f, 0.70f},
    {0.62f, 0.52f, 0.42f}, {0.60f, 0.66f, 0.72f},
};

inline const float* PartPaletteColor(std::size_t partIndex)
{
    return kPartColors[partIndex % std::size(kPartColors)];
}

// 零件各面的颜色里覆盖三角形最多的一种；没有颜色的三角形不比它少时，返回“没有颜色”
ColorBytes DominantFaceColor(const ModelPart& part);

// 这个实例的代表色（红、绿、蓝，0 到 1）：装配树的色块和剖切的截面都用它。
// dominantFaceColor 是 DominantFaceColor(part) 的结果，由调用者按零件算一次；useFileColors 为 false 时不看它。
std::array<float, 3> InstanceSwatchColor(const ModelPart& part, std::size_t partIndex, std::size_t instance,
                                         const ColorBytes& dominantFaceColor, bool useFileColors);
