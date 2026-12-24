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

// 剖切面：保留 dot(normal, p) + offset >= 0 的一侧。世界坐标，normal 不必归一。
// 调用者传进来的应当是与画面一致的那个平面。
struct ClipPlane {
    std::array<double, 3> normal = {};
    double offset = 0.0;
};

// 射线与模型求交，返回最近的命中。origin 和 direction 是世界坐标，direction 不必归一。
// isCandidate 返回 false 的实例跳过，它不能为空。三角形的两面都算命中，射线起点背后的不算。
// 逐个三角形计算，没有加速结构，适合点击和按键时调用一次，不适合跟着鼠标移动调用。
// clip 非空时按剖切后的样子点选：切掉的一侧点不到；视线从切掉的一侧穿进剖切面、
// 而穿入点在某个网格封闭的零件实例内部时，命中的是它的截面，distance 是到剖切面的距离。
// 几个实例同时包含穿入点时，返回按零件、实例顺序的第一个。
std::optional<PickHit> PickInstance(
    const LoadedModel& model,
    const std::array<double, 3>& origin,
    const std::array<double, 3>& direction,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate,
    const ClipPlane* clip = nullptr);
