// 按零件序号循环取色的调色板，用于文件里没有给颜色的零件和“按零件区分”。三维视图和装配树的色块共用。
#pragma once

#include <cstddef>
#include <iterator>

// 红、绿、蓝，0 到 1，直接当作显示值用
inline constexpr float kPartColors[][3] = {
    {0.36f, 0.56f, 0.78f}, {0.90f, 0.60f, 0.34f}, {0.45f, 0.70f, 0.47f}, {0.80f, 0.42f, 0.42f},
    {0.60f, 0.52f, 0.76f}, {0.86f, 0.76f, 0.40f}, {0.38f, 0.70f, 0.72f}, {0.83f, 0.55f, 0.70f},
    {0.62f, 0.52f, 0.42f}, {0.60f, 0.66f, 0.72f},
};

inline const float* PartPaletteColor(std::size_t partIndex)
{
    return kPartColors[partIndex % std::size(kPartColors)];
}
