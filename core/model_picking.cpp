#include "core/model_picking.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace {

using Vector = std::array<double, 3>;

Vector Subtract(const Vector& a, const Vector& b)
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

Vector Cross(const Vector& a, const Vector& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double Dot(const Vector& a, const Vector& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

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

// 射线在 0 到 limit 之间是否穿过包围盒
bool HitsBox(const std::array<double, 6>& box, const Ray& ray, double limit)
{
    // 包围盒按精确几何求得，不含容差；网格顶点是 float，可能略微超出，所以留一点余量
    double largest = 0.0;
    for (const double value : box) {
        largest = std::max(largest, std::abs(value));
    }
    const double margin =
        1e-3 * std::hypot(box[3] - box[0], box[4] - box[1], box[5] - box[2]) + 1e-6 * largest;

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

// 射线与网格的最近交点，只取 0 到 limit 之间（不含 limit）的；没有时返回 limit
double NearestTriangle(const MeshData& mesh, const Ray& ray, double limit)
{
    // 让射线恰好经过两个三角形的公共边时不会从缝里漏过去
    constexpr double kEdgeTolerance = 1e-9;
    const auto vertex = [&mesh](std::uint32_t index) {
        const float* p = &mesh.positions[std::size_t{3} * index];
        return Vector{p[0], p[1], p[2]};
    };
    const double directionSquared = Dot(ray.direction, ray.direction);
    double nearest = limit;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vector a = vertex(mesh.indices[i]);
        const Vector ab = Subtract(vertex(mesh.indices[i + 1]), a);
        const Vector ac = Subtract(vertex(mesh.indices[i + 2]), a);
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
        if (u < -kEdgeTolerance || v < -kEdgeTolerance || u + v > 1.0 + kEdgeTolerance) {
            continue;
        }
        const double distance = Dot(toOrigin, normal) / determinant;
        if (distance >= 0.0 && distance < nearest) {
            nearest = distance;
        }
    }
    return nearest;
}

} // namespace

std::optional<PickHit> PickInstance(
    const LoadedModel& model,
    const std::array<double, 3>& origin,
    const std::array<double, 3>& direction,
    const std::function<bool(std::size_t part, std::size_t instance)>& isCandidate)
{
    const Ray world = {origin, direction};
    std::optional<PickHit> hit;
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t partIndex = 0; partIndex < model.parts.size(); ++partIndex) {
        const ModelPart& part = model.parts[partIndex];
        for (std::size_t instance = 0; instance < part.instances.size(); ++instance) {
            Ray local;
            if (!isCandidate(partIndex, instance)
                || !ToPartSpace(part.instances[instance], world, local)
                || !HitsBox(part.bbox, local, nearest)) {
                continue;
            }
            const double distance = NearestTriangle(part.mesh, local, nearest);
            if (distance < nearest) {
                nearest = distance;
                hit = PickHit{partIndex, instance, distance};
            }
        }
    }
    return hit;
}
