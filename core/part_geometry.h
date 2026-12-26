// 零件的精确几何参数，测量用。只用标准库类型，界面代码可以直接包含。
// 全部在零件自身的坐标系里，长度单位是毫米。
#pragma once

#include <array>
#include <cstdint>
#include <type_traits>
#include <vector>

enum class SurfaceKind : std::uint32_t { Plane, Cylinder, Cone, Sphere, Torus, Other };
enum class CurveKind : std::uint32_t { Line, Circle, Other };

// 一个面的曲面参数。各种曲面用到的成员：
//   Plane：origin 是平面上一点，axis 是法向（不保证朝外）
//   Cylinder：origin 是轴线上一点，axis 是轴线方向，radius 是半径
//   Cone：origin 是轴线上一点，axis 是轴线方向，radius 是 origin 处的半径，secondary 是半角（弧度，
//         可以是负数：沿 axis 走 h，半径是 radius + h * tan(secondary)）
//   Sphere：origin 是球心，radius 是半径
//   Torus：origin 是中心，axis 是轴线方向，radius 是大圆半径，secondary 是小圆半径
//   Other：都是 0
// axis 是单位向量，没有用到时为 0。
struct FaceGeometry {
    SurfaceKind kind = SurfaceKind::Other;
    std::uint32_t reserved = 0; // 恒为 0，让布局在各平台上一致
    std::array<double, 3> origin = {};
    std::array<double, 3> axis = {};
    double radius = 0.0;
    double secondary = 0.0;
};
static_assert(sizeof(FaceGeometry) == 72);

constexpr std::int32_t kNoVertex = -1;

// 一条边。
//   Line：origin 是直线上一点，axis 是方向，length 是这条边的长度，radius 为 0
//   Circle：origin 是圆心，axis 是圆所在平面的法向，radius 是半径，length 是这条边的弧长
//           （整圆时是周长；是不是整圆看 length 与周长是否相等）。
//           圆弧从 startVertex 起，绕 axis 按右手方向转 length ÷ radius（弧度）到 endVertex；
//           边在面的环里反向使用时也是这样
//   Other：都是 0（长度在测量时按折线算，是近似值）
// axis 是单位向量，没有用到时为 0。端点可能没有，测量时只有圆弧的最小、最大距离用到它们。
struct EdgeGeometry {
    CurveKind kind = CurveKind::Other;
    std::int32_t startVertex = kNoVertex; // PartGeometry::vertices 的序号；没有时为 kNoVertex
    std::int32_t endVertex = kNoVertex;
    std::uint32_t firstPoint = 0; // 折线在 PartGeometry::edgePoints 里的起点；方向不必与两个端点对应
    std::uint32_t pointCount = 0; // 0 表示没有折线（它的面都没划出网格），这样的边点选不到
    std::uint32_t reserved = 0;   // 恒为 0
    std::array<double, 3> origin = {};
    std::array<double, 3> axis = {};
    double radius = 0.0;
    double length = 0.0;
};
static_assert(sizeof(EdgeGeometry) == 88);
// 缓存文件按内存布局直接读写这两个结构
static_assert(std::is_trivially_copyable_v<FaceGeometry>
              && std::is_trivially_copyable_v<EdgeGeometry>);

struct PartGeometry {
    std::vector<FaceGeometry> faces;             // 与 MeshData::faces 一一对应
    std::vector<EdgeGeometry> edges;             // 不重复，不含退化的边
    std::vector<std::array<double, 3>> vertices; // 不重复
    std::vector<std::uint32_t> edgePoints;       // 各边折线上的点：MeshData 顶点的序号
    // faces.size() + 1 项，不减；面 i 的边是 faceEdges[faceEdgeStarts[i] .. faceEdgeStarts[i + 1])
    std::vector<std::uint32_t> faceEdgeStarts;
    std::vector<std::uint32_t> faceEdges; // edges 的序号，同一个面里不重复
};
