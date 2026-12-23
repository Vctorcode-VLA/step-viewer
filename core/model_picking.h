// 点选：射线与读入的模型求交。只用标准库，不包含 OpenCASCADE 头文件，界面代码可以直接包含。
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>

#include "core/model_loader.h"

struct PickHit {
    std::size_t part = 0;     // LoadedModel::parts 的序号
    std::size_t instance = 0; // 该零件 instances 的序号
    double distance = 0.0;    // 沿射线方向，单位与 direction 的长度一致
};

// 射线与模型求交，返回最近的命中。origin 和 direction 是世界坐标，direction 不必归一。
// isCandidate 返回 false 的实例跳过，它不能为空。三角形的两面都算命中，射线起点背后的不算。
// 逐个三角形计算，没有加速结构，适合点击和按键时调用一次，不适合跟着鼠标移动调用。
std::optional<PickHit> PickInstance(
    const LoadedModel& model,
    const std::array<double, 3>& origin,
    const std::array<double, 3>& direction,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate);
