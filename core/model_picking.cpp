#include "core/model_picking.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "core/vector_math.h"

namespace {

struct Ray {
    Vector origin;
    Vector direction;
};

// 把世界坐标系的射线变到零件坐标系。方向不归一，所以沿射线的参数在两个坐标系里相同。
// 矩阵不可逆时返回 false。
bool ToPartSpace(const std::array<double, 12>& matrix, const Ray& world, Ray& local)
{
    const Vector rows[3] = {{matrix[0], matrix[1], matrix[2]},
                            {matrix[4], matrix[5], matrix[6]},
                            {matrix[8], matrix[9], matrix[10]}};
    // 逆矩阵的三列是这三个叉积除以行列式
    const Vector columns[3] = {
        Cross(rows[1], rows[2]), Cross(rows[2], rows[0]), Cross(rows[0], rows[1])};
    const double determinant = Dot(rows[0], columns[0]);
    // 与三行长度之积相比，这样判断不受缩放比例影响；写成取反是为了把 NaN 也排除
    const double scale =
        std::sqrt(Dot(rows[0], rows[0]) * Dot(rows[1], rows[1]) * Dot(rows[2], rows[2]));
    if (!(std::abs(determinant) > 1e-12 * scale)) {
        return false;
    }
    const Vector offset = Subtract(world.origin, {matrix[3], matrix[7], matrix[11]});
    for (int axis = 0; axis < 3; ++axis) {
        const Vector inverseRow = {columns[0][axis], columns[1][axis], columns[2][axis]};
        local.origin[axis] = Dot(inverseRow, offset) / determinant;
        local.direction[axis] = Dot(inverseRow, world.direction) / determinant;
    }
    return true;
}

// 包围盒对角线的 diagonalRatio 倍，加上 float 顶点的舍入（与坐标的大小成正比）
double BoxTolerance(const std::array<double, 6>& box, double diagonalRatio)
{
    double largest = 0.0;
    for (const double value : box) {
        largest = std::max(largest, std::abs(value));
    }
    return diagonalRatio * std::hypot(box[3] - box[0], box[4] - box[1], box[5] - box[2])
           + 1e-6 * largest;
}

// 射线在 0 到 limit 之间是否穿过包围盒
bool HitsBox(const std::array<double, 6>& box, const Ray& ray, double limit)
{
    // 包围盒按精确几何求得，不含容差；网格顶点是 float，可能略微超出，所以留一点余量
    const double margin = BoxTolerance(box, 1e-3);

    double enter = 0.0;
    double leave = limit;
    for (int axis = 0; axis < 3; ++axis) {
        const double low = box[axis] - margin - ray.origin[axis];
        const double high = box[axis + 3] + margin - ray.origin[axis];
        if (ray.direction[axis] == 0.0) { // 与这一对面平行，单独处理以免 0 除以 0
            if (low > 0.0 || high < 0.0) {
                return false;
            }
            continue;
        }
        double first = low / ray.direction[axis];
        double second = high / ray.direction[axis];
        if (first > second) {
            std::swap(first, second);
        }
        enter = std::max(enter, first);
        leave = std::min(leave, second);
    }
    return enter <= leave;
}

Vector MeshVertex(const MeshData& mesh, std::uint32_t index)
{
    const float* p = &mesh.positions[std::size_t{3} * index];
    return {p[0], p[1], p[2]};
}

// 对射线所在直线与三角形的每个交点调用 onHit(参数, 三角形序号)。容差是重心坐标允许超出三角形的量。
// indices 是 mesh.indices，或者从中挑出的一部分三角形
template <typename OnHit>
void ForEachIntersection(const MeshData& mesh,
                         const std::vector<std::uint32_t>& indices,
                         const Ray& ray,
                         double tolerance,
                         OnHit onHit)
{
    const double directionSquared = Dot(ray.direction, ray.direction);
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const Vector a = MeshVertex(mesh, indices[i]);
        const Vector ab = Subtract(MeshVertex(mesh, indices[i + 1]), a);
        const Vector ac = Subtract(MeshVertex(mesh, indices[i + 2]), a);
        const Vector normal = Cross(ab, ac);
        const double determinant = -Dot(ray.direction, normal);
        // 射线与三角形平行，或三角形退化成线
        if (determinant * determinant <= 1e-24 * directionSquared * Dot(normal, normal)) {
            continue;
        }
        const Vector toOrigin = Subtract(ray.origin, a);
        const Vector moment = Cross(toOrigin, ray.direction);
        const double u = Dot(ac, moment) / determinant;
        const double v = -Dot(ab, moment) / determinant;
        if (u < -tolerance || v < -tolerance || u + v > 1.0 + tolerance) {
            continue;
        }
        onHit(Dot(toOrigin, normal) / determinant, i / 3);
    }
}

struct TriangleHit {
    double distance = 0.0;
    std::size_t triangle = 0;
};

// 射线与网格的最近交点，只取 lower 到 limit 之间（不含 limit）的；没有时 distance 为 limit
TriangleHit NearestTriangle(const MeshData& mesh,
                            const std::vector<std::uint32_t>& indices,
                            const Ray& ray,
                            double lower,
                            double limit)
{
    // 让射线恰好经过两个三角形的公共边时不会从缝里漏过去
    constexpr double kEdgeTolerance = 1e-9;
    TriangleHit nearest = {limit, 0};
    ForEachIntersection(
        mesh, indices, ray, kEdgeTolerance, [lower, &nearest](double distance, std::size_t triangle) {
            if (distance >= lower && distance < nearest.distance) {
                nearest = {distance, triangle};
            }
        });
    return nearest;
}

// 射线上参数为 distance 的点是否在封闭的网格内部：它之后的交点个数是奇数。
// 这里不留容差：留了容差，从公共边附近经过的射线都会被两个三角形各数一次。
// 恰好落在边或顶点上的仍会多数，概率极小，不另做处理
bool IsInside(const MeshData& mesh, const Ray& ray, double distance)
{
    bool isInside = false;
    ForEachIntersection(mesh, mesh.indices, ray, 0.0, [distance, &isInside](double hit, std::size_t) {
        if (hit > distance) {
            isInside = !isInside;
        }
    });
    return isInside;
}

// 射线穿进剖切面的那一点落在哪个实例内部；不在任何网格封闭的实例内部时返回空
std::optional<PickHit> PickSection(
    const LoadedModel& model,
    const Ray& world,
    double planeDistance,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate)
{
    for (std::size_t partIndex = 0; partIndex < model.parts.size(); ++partIndex) {
        const ModelPart& part = model.parts[partIndex];
        if (!part.meshIsClosed) {
            continue;
        }
        for (std::size_t instance = 0; instance < part.instances.size(); ++instance) {
            Ray local;
            if (isCandidate(partIndex, instance)
                && ToPartSpace(part.instances[instance], world, local)
                && HitsBox(part.bbox, local, std::numeric_limits<double>::infinity())
                && IsInside(part.mesh, local, planeDistance)) {
                return PickHit{partIndex, instance, planeDistance};
            }
        }
    }
    return std::nullopt;
}

struct SurfaceHit {
    PickHit hit;
    bool isSection = false;   // 命中的是剖切的截面
    std::size_t triangle = 0; // 命中的三角形，截面没有
};

// PickInstance 和 PickEntity 共用的求交
std::optional<SurfaceHit> PickSurface(
    const LoadedModel& model,
    const Ray& world,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate,
    const ClipPlane* clip)
{
    // 表面的命中只取 lower 到 nearest 之间的
    double lower = 0.0;
    double nearest = std::numeric_limits<double>::infinity();
    if (clip != nullptr) {
        // 沿射线，点在剖切面的哪一侧由 atOrigin + t * slope 的正负决定
        const double atOrigin = Dot(clip->normal, world.origin) + clip->offset;
        const double slope = Dot(clip->normal, world.direction);
        if (slope == 0.0) { // 射线与剖切面平行
            if (atOrigin < 0.0) {
                return std::nullopt;
            }
        } else if (slope > 0.0) { // 从切掉的一侧穿进保留的一侧
            const double planeDistance = -atOrigin / slope;
            if (planeDistance > 0.0) {
                if (auto section = PickSection(model, world, planeDistance, isCandidate)) {
                    return SurfaceHit{*section, true, 0};
                }
                lower = planeDistance;
            }
        } else { // 从保留的一侧穿出去
            const double planeDistance = -atOrigin / slope;
            if (planeDistance < 0.0) {
                return std::nullopt;
            }
            // 上限不含在内，取大一点。贴着剖切面的面算不算，实际由调用者给平面加的偏移决定
            nearest = std::nextafter(planeDistance, nearest);
        }
    }

    std::optional<SurfaceHit> hit;
    for (std::size_t partIndex = 0; partIndex < model.parts.size(); ++partIndex) {
        const ModelPart& part = model.parts[partIndex];
        for (std::size_t instance = 0; instance < part.instances.size(); ++instance) {
            Ray local;
            if (!isCandidate(partIndex, instance)
                || !ToPartSpace(part.instances[instance], world, local)
                || !HitsBox(part.bbox, local, nearest)) {
                continue;
            }
            const TriangleHit found = NearestTriangle(part.mesh, part.mesh.indices, local, lower, nearest);
            if (found.distance < nearest) {
                nearest = found.distance;
                hit = SurfaceHit{{partIndex, instance, found.distance}, false, found.triangle};
            }
        }
    }
    return hit;
}

// 光标附近的一个边界点，等着检查看不看得见
struct Candidate {
    double distance = 0.0; // 到射线所在直线的垂直距离，世界长度
    std::uint32_t index = 0;
    Vector point = {}; // 世界坐标
};

// 线段 ab 上离射线所在直线最近的点
Vector NearestOnSegment(const Ray& ray, const Vector& a, const Vector& b)
{
    const double directionSquared = Dot(ray.direction, ray.direction);
    // 去掉沿射线的分量，问题变成垂直于射线的平面上点到线段的最近点
    const auto flatten = [&](const Vector& v) {
        return Subtract(v, Scaled(ray.direction, Dot(v, ray.direction) / directionSquared));
    };
    const Vector ab = Subtract(b, a);
    const Vector flatAb = flatten(ab);
    const double lengthSquared = Dot(flatAb, flatAb);
    if (lengthSquared <= 1e-24 * Dot(ab, ab)) { // 与射线平行（或长度为 0），取靠近观察者的一端
        return Dot(ab, ray.direction) >= 0.0 ? a : b;
    }
    const double along = -Dot(flatten(Subtract(a, ray.origin)), flatAb) / lengthSquared;
    return Add(a, Scaled(ab, std::clamp(along, 0.0, 1.0)));
}

// 可能挡住候选点的三角形：过候选点的射线都与 ray 平行，相距不超过 radius，
// 所以沿射线看过去，三角形的包围盒要与这个半径的圆的包围盒相交。返回的格式同 MeshData::indices
std::vector<std::uint32_t> TrianglesNearRay(const MeshData& mesh, const Ray& ray, double radius)
{
    // 垂直于射线的两个单位向量。从与射线最不平行的坐标轴作叉积
    int axis = 0;
    for (int i = 1; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < std::abs(ray.direction[axis])) {
            axis = i;
        }
    }
    Vector unit = {};
    unit[axis] = 1.0;
    Vector side = Cross(ray.direction, unit);
    side = Scaled(side, 1.0 / Length(side));
    Vector up = Cross(ray.direction, side);
    up = Scaled(up, 1.0 / Length(up));

    std::vector<std::uint32_t> indices;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        Vector offsets[3];
        for (int k = 0; k < 3; ++k) {
            offsets[k] = Subtract(MeshVertex(mesh, mesh.indices[i + k]), ray.origin);
        }
        const auto overlaps = [&](const Vector& direction) {
            const auto [low, high] = std::minmax(
                {Dot(offsets[0], direction), Dot(offsets[1], direction), Dot(offsets[2], direction)});
            return low <= radius && high >= -radius;
        };
        if (overlaps(side) && overlaps(up)) {
            indices.insert(indices.end(), {mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]});
        }
    }
    return indices;
}

// 从 world 的方向看过去，part 的一个实例上的点 point 是否看得见：没有被切掉，也没有被这个实例自己挡住。
// occluders 是 TrianglesNearRay 筛出来的三角形
bool IsVisible(const ModelPart& part,
               const std::vector<std::uint32_t>& occluders,
               const std::array<double, 12>& matrix,
               const Ray& world,
               const ClipPlane* clip,
               const Vector& point)
{
    const double directionLength = Length(world.direction);
    const double distance =
        Dot(Subtract(point, world.origin), world.direction) / (directionLength * directionLength);
    if (distance < 0.0) {
        return false;
    }
    // 过 point 的平行射线，point 在它上面的参数是 distance
    const Ray through = {Subtract(point, Scaled(world.direction, distance)), world.direction};
    double lower = 0.0;
    if (clip != nullptr) {
        if (Dot(clip->normal, point) + clip->offset < 0.0) {
            return false;
        }
        // 视线从切掉的一侧来时，剖切面之前的表面已经切掉，不算遮挡。
        // 按过 point 的射线算：剖切面斜着时，它与光标处的射线穿过剖切面的位置不同
        const double slope = Dot(clip->normal, world.direction);
        if (slope > 0.0) {
            lower = std::max(0.0, -(Dot(clip->normal, through.origin) + clip->offset) / slope);
        }
    }
    Ray local;
    if (!ToPartSpace(matrix, through, local)) {
        return false;
    }
    // point 自己就在表面上，比它近出容差以上的才算遮挡
    const double limit =
        distance - MatrixScale(matrix) * BoxTolerance(part.bbox, 1e-4) / directionLength;
    return !(NearestTriangle(part.mesh, occluders, local, lower, limit).distance < limit);
}

} // namespace

std::optional<PickHit> PickInstance(
    const LoadedModel& model,
    const std::array<double, 3>& origin,
    const std::array<double, 3>& direction,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate,
    const ClipPlane* clip)
{
    const auto surface = PickSurface(model, {origin, direction}, isCandidate, clip);
    return surface ? std::optional<PickHit>(surface->hit) : std::nullopt;
}

bool EntityRef::operator==(const EntityRef& other) const
{
    return part == other.part && instance == other.instance && kind == other.kind
           && index == other.index;
}

std::optional<EntityHit> PickEntity(
    const LoadedModel& model,
    const std::array<double, 3>& origin,
    const std::array<double, 3>& direction,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate,
    const ClipPlane* clip,
    double vertexRadius,
    double edgeRadius)
{
    const Ray world = {origin, direction};
    const auto surface = PickSurface(model, world, isCandidate, clip);
    if (!surface || surface->isSection) {
        return std::nullopt;
    }
    const PickHit& hit = surface->hit;
    const ModelPart& part = model.parts[hit.part];
    const PartGeometry& geometry = part.geometry;
    const std::array<double, 12>& matrix = part.instances[hit.instance];

    // firstTriangle 不大于命中三角形的最后一个面：没有三角形的面与下一个面的 firstTriangle 相同
    const auto& meshFaces = part.mesh.faces;
    const auto next = std::upper_bound(
        meshFaces.begin(), meshFaces.end(), surface->triangle,
        [](std::size_t triangle, const MeshFaceRange& face) { return triangle < face.firstTriangle; });
    if (next == meshFaces.begin()) {
        return std::nullopt;
    }
    const auto face = static_cast<std::uint32_t>(next - meshFaces.begin() - 1);
    Ray local;
    if (face >= geometry.faces.size() || geometry.faceEdgeStarts.size() <= geometry.faces.size()
        || !ToPartSpace(matrix, world, local)) {
        return std::nullopt;
    }

    // 只在这个面自己的边和顶点里找。局部坐标系里的距离乘缩放比例才是世界长度
    const double scale = MatrixScale(matrix);
    const double localDirectionLength = Length(local.direction);
    std::vector<Candidate> vertices;
    std::vector<Candidate> edges;
    const auto addWithin = [&](std::vector<Candidate>& candidates, double radius,
                               std::uint32_t index, const Vector& point) {
        const double distance =
            scale * Length(Cross(Subtract(point, local.origin), local.direction))
            / localDirectionLength;
        if (distance <= radius) {
            candidates.push_back({distance, index, TransformPoint(matrix, point)});
        }
    };
    const auto edgePoint = [&](std::uint32_t i) {
        return MeshVertex(part.mesh, geometry.edgePoints[i]);
    };
    for (std::uint32_t i = geometry.faceEdgeStarts[face]; i < geometry.faceEdgeStarts[face + 1]; ++i) {
        const std::uint32_t edgeIndex = geometry.faceEdges[i];
        const EdgeGeometry& edge = geometry.edges[edgeIndex];
        for (const std::int32_t vertex : {edge.startVertex, edge.endVertex}) {
            if (vertex != kNoVertex) {
                addWithin(vertices, vertexRadius, static_cast<std::uint32_t>(vertex),
                          geometry.vertices[static_cast<std::size_t>(vertex)]);
            }
        }
        for (std::uint32_t k = 1; k < edge.pointCount; ++k) {
            addWithin(edges, edgeRadius, edgeIndex,
                      NearestOnSegment(local, edgePoint(edge.firstPoint + k - 1),
                                       edgePoint(edge.firstPoint + k)));
        }
    }

    std::vector<std::uint32_t> occluders;
    if (!vertices.empty() || !edges.empty()) {
        double farthest = 0.0;
        for (const auto* candidates : {&vertices, &edges}) {
            for (const Candidate& candidate : *candidates) {
                farthest = std::max(farthest, candidate.distance);
            }
        }
        // 容差远大于坐标换算的舍入和求交时允许超出三角形的量，不会漏掉
        occluders = TrianglesNearRay(
            part.mesh, local, farthest / scale + BoxTolerance(part.bbox, 1e-4));
    }

    // 顶点优先于边；同一级里从近到远取第一个看得见的
    const auto firstVisible = [&](std::vector<Candidate>& candidates,
                                  EntityKind kind) -> std::optional<EntityHit> {
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
        for (const Candidate& candidate : candidates) {
            if (IsVisible(part, occluders, matrix, world, clip, candidate.point)) {
                return EntityHit{{hit.part, hit.instance, kind, candidate.index}, candidate.point};
            }
        }
        return std::nullopt;
    };
    if (const auto vertex = firstVisible(vertices, EntityKind::Vertex)) {
        return vertex;
    }
    if (const auto edge = firstVisible(edges, EntityKind::Edge)) {
        return edge;
    }
    return EntityHit{{hit.part, hit.instance, EntityKind::Face, face},
                     Add(origin, Scaled(direction, hit.distance))};
}
