// 点选：射线与读入的模型求交。只用标准库，不包含 OpenCASCADE 头文件，界面代码可以直接包含。
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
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

enum class EntityKind { Face, Edge, Vertex };

struct EntityRef {
    std::size_t part = 0;     // LoadedModel::parts 的序号
    std::size_t instance = 0; // 该零件 instances 的序号
    EntityKind kind = EntityKind::Face;
    std::uint32_t index = 0; // PartGeometry 里 faces、edges 或 vertices 的序号
    bool operator==(const EntityRef& other) const; // 四项都相同
};

struct EntityHit {
    EntityRef entity;
    // 世界坐标。面：射线的命中点；边：折线上离射线最近的点；顶点：顶点本身
    std::array<double, 3> point = {};
};

// 测量用的点选：射线下最近的可见表面所在的面，或者这个面的边界上离射线足够近的边或顶点。
// vertexRadius、edgeRadius 是离射线的垂直距离上限（世界长度；相机是正交的，等于屏幕上的像素数 × 每像素的世界长度）。
// 先看顶点（取最近的），再看边（取最近的），都没有就是面。切掉的、被这个实例自己挡住的边和顶点不算。
// isCandidate、clip 的含义与 PickInstance 相同。命中的是剖切的截面、或什么都没命中时返回空。
std::optional<EntityHit> PickEntity(
    const LoadedModel& model,
    const std::array<double, 3>& origin,
    const std::array<double, 3>& direction,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate,
    const ClipPlane* clip,
    double vertexRadius,
    double edgeRadius);
