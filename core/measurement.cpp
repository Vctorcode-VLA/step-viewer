#include "core/measurement.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

#include "core/vector_math.h"

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegreesPerRadian = 180.0 / kPi;
constexpr double kParallelDegrees = 0.005; // 小于它时显示出来是 0.00°

using Span = std::array<Vector, 2>;

// 对象化成的基准：点、无限延伸的直线或平面；自由曲面和自由曲线没有
enum class BasisKind { Point, Line, Plane, None };

struct Target {
    const ModelPart* part = nullptr;
    const std::array<double, 12>* matrix = nullptr;
    EntityRef entity;
    double scale = 1.0;
    BasisKind basis = BasisKind::None;
    Vector direction = {};    // 直线的方向或平面的法向，世界坐标系，单位向量
    bool isCentered = false;  // 基准是对象的中心或轴线
    TargetInfo info;          // info.anchor 是基准上的一点
};

// 对象的网格，世界坐标。线段和点也写成三角形，重复用到最后一个顶点
struct Shape {
    std::vector<Vector> points;
    std::vector<std::array<Vector, 3>> triangles;
};

Vector FootOnLine(const Vector& point, const Vector& origin, const Vector& direction)
{
    return Add(origin, Scaled(direction, Dot(Subtract(point, origin), direction)));
}

Vector FootOnPlane(const Vector& point, const Vector& origin, const Vector& normal)
{
    return Subtract(point, Scaled(normal, Dot(Subtract(point, origin), normal)));
}

Vector FootOnBasis(const Vector& point, const Target& target)
{
    switch (target.basis) {
    case BasisKind::Line: return FootOnLine(point, target.info.anchor, target.direction);
    case BasisKind::Plane: return FootOnPlane(point, target.info.anchor, target.direction);
    default: return target.info.anchor;
    }
}

// 没有网格或序号越界时返回空
std::optional<Shape> CollectShape(const Target& target)
{
    const PartGeometry& geometry = target.part->geometry;
    const MeshData& mesh = target.part->mesh;
    const std::uint32_t index = target.entity.index;
    if (target.entity.kind == EntityKind::Vertex) {
        const Vector& point = target.info.anchor;
        return Shape{{point}, {{point, point, point}}};
    }

    // 用到的网格顶点的序号：边是依次相连的点，面是每个三角形三个
    std::vector<std::uint32_t> used;
    if (target.entity.kind == EntityKind::Edge) {
        const EdgeGeometry& edge = geometry.edges[index];
        const std::uint64_t end = std::uint64_t{edge.firstPoint} + edge.pointCount;
        if (edge.pointCount < 2 || end > geometry.edgePoints.size()) {
            return std::nullopt;
        }
        used.assign(geometry.edgePoints.begin() + edge.firstPoint,
                    geometry.edgePoints.begin() + static_cast<std::ptrdiff_t>(end));
    } else {
        if (index >= mesh.faces.size()) {
            return std::nullopt;
        }
        const MeshFaceRange& face = mesh.faces[index];
        const std::uint64_t end = std::uint64_t{face.firstTriangle} + face.triangleCount;
        if (face.triangleCount == 0 || 3 * end > mesh.indices.size()) {
            return std::nullopt;
        }
        used.assign(mesh.indices.begin() + std::ptrdiff_t{3} * face.firstTriangle,
                    mesh.indices.begin() + static_cast<std::ptrdiff_t>(3 * end));
    }
    if (*std::max_element(used.begin(), used.end()) >= mesh.positions.size() / 3) {
        return std::nullopt;
    }

    const auto position = [&](std::uint32_t vertex) {
        const float* p = &mesh.positions[std::size_t{3} * vertex];
        return TransformPoint(*target.matrix, {p[0], p[1], p[2]});
    };
    Shape shape;
    if (target.entity.kind == EntityKind::Edge) {
        for (const std::uint32_t vertex : used) {
            shape.points.push_back(position(vertex));
        }
        for (std::size_t i = 1; i < shape.points.size(); ++i) {
            shape.triangles.push_back({shape.points[i - 1], shape.points[i], shape.points[i]});
        }
    } else {
        for (std::size_t i = 0; i < used.size(); i += 3) {
            shape.triangles.push_back({position(used[i]), position(used[i + 1]), position(used[i + 2])});
        }
        // 相邻的三角形共用顶点，每个顶点只留一次
        std::sort(used.begin(), used.end());
        used.erase(std::unique(used.begin(), used.end()), used.end());
        for (const std::uint32_t vertex : used) {
            shape.points.push_back(position(vertex));
        }
    }
    return shape;
}

// 面沿轴线方向的范围，两端各多出一成。面没有网格时返回空
std::optional<AxisSegment> FaceAxisSegment(const Target& target)
{
    const auto shape = CollectShape(target);
    if (!shape) {
        return std::nullopt;
    }
    double low = std::numeric_limits<double>::infinity();
    double high = -low;
    for (const Vector& point : shape->points) {
        const double along = Dot(Subtract(point, target.info.anchor), target.direction);
        low = std::min(low, along);
        high = std::max(high, along);
    }
    const double extra = 0.1 * (high - low);
    return AxisSegment{Add(target.info.anchor, Scaled(target.direction, low - extra)),
                       Add(target.info.anchor, Scaled(target.direction, high + extra))};
}

const FaceGeometry& FaceOf(const Target& target)
{
    return target.part->geometry.faces[target.entity.index];
}

const EdgeGeometry& EdgeOf(const Target& target)
{
    return target.part->geometry.edges[target.entity.index];
}

// 找到对象、判断种类并化成基准。序号越界时返回空
std::optional<Target> ResolveTarget(const LoadedModel& model, const MeasureTarget& picked)
{
    const EntityRef& entity = picked.entity;
    if (entity.part >= model.parts.size()
        || entity.instance >= model.parts[entity.part].instances.size()) {
        return std::nullopt;
    }
    Target target;
    target.part = &model.parts[entity.part];
    target.matrix = &target.part->instances[entity.instance];
    target.entity = entity;
    target.scale = MatrixScale(*target.matrix);

    const PartGeometry& geometry = target.part->geometry;
    const auto setPoint = [&](TargetKind kind, const Vector& point, bool isCentered) {
        target.info.kind = kind;
        target.basis = BasisKind::Point;
        target.info.anchor = TransformPoint(*target.matrix, point);
        target.isCentered = isCentered;
    };
    // 直线或平面，锚点是命中点的垂足
    const auto setExtended = [&](TargetKind kind, BasisKind basis, const Vector& origin,
                                 const Vector& direction, bool isCentered) {
        target.info.kind = kind;
        target.basis = basis;
        target.info.anchor = TransformPoint(*target.matrix, origin);
        const Vector turned = TransformDirection(*target.matrix, direction);
        target.direction = Scaled(turned, 1.0 / Length(turned));
        target.info.anchor = FootOnBasis(picked.point, target);
        target.isCentered = isCentered;
    };
    const auto setFree = [&](TargetKind kind) {
        target.info.kind = kind;
        target.info.anchor = picked.point;
    };

    if (entity.kind == EntityKind::Vertex) {
        if (entity.index >= geometry.vertices.size()) {
            return std::nullopt;
        }
        setPoint(TargetKind::Vertex, geometry.vertices[entity.index], false);
        return target;
    }

    if (entity.kind == EntityKind::Edge) {
        if (entity.index >= geometry.edges.size()) {
            return std::nullopt;
        }
        const EdgeGeometry& edge = geometry.edges[entity.index];
        if (edge.kind == CurveKind::Line) {
            setExtended(TargetKind::LineEdge, BasisKind::Line, edge.origin, edge.axis, false);
        } else if (edge.kind == CurveKind::Circle) {
            const double circumference = 2.0 * kPi * edge.radius;
            const bool isFull = std::abs(edge.length - circumference) < 1e-9 * circumference;
            setPoint(isFull ? TargetKind::CircleEdge : TargetKind::ArcEdge, edge.origin, true);
        } else {
            setFree(TargetKind::FreeEdge);
        }
        return target;
    }

    if (entity.index >= geometry.faces.size()) {
        return std::nullopt;
    }
    const FaceGeometry& face = geometry.faces[entity.index];
    const auto setAxis = [&](TargetKind kind) {
        setExtended(kind, BasisKind::Line, face.origin, face.axis, true);
        target.info.axis = FaceAxisSegment(target);
    };
    switch (face.kind) {
    case SurfaceKind::Plane:
        setExtended(TargetKind::PlaneFace, BasisKind::Plane, face.origin, face.axis, false);
        break;
    case SurfaceKind::Cylinder: setAxis(TargetKind::CylinderFace); break;
    case SurfaceKind::Cone: setAxis(TargetKind::ConeFace); break;
    case SurfaceKind::Sphere: setPoint(TargetKind::SphereFace, face.origin, true); break;
    case SurfaceKind::Torus: setAxis(TargetKind::TorusFace); break;
    default: setFree(TargetKind::FreeFace); break;
    }
    return target;
}

// 只选一个对象时的结果。自由曲线没有折线时返回 false
bool AddOwnValues(const Target& target, std::vector<MeasuredValue>& values)
{
    const auto add = [&values](Quantity quantity, double value, bool isApproximate = false) {
        values.push_back({quantity, value, 1, isApproximate});
    };
    const double scale = target.scale;
    const Vector& anchor = target.info.anchor;
    switch (target.info.kind) {
    case TargetKind::PlaneFace:
    case TargetKind::FreeFace:
        break;
    case TargetKind::CylinderFace:
    case TargetKind::SphereFace:
        add(Quantity::Diameter, 2.0 * scale * FaceOf(target).radius);
        add(Quantity::Radius, scale * FaceOf(target).radius);
        break;
    case TargetKind::ConeFace:
        add(Quantity::ConeAngle, 2.0 * std::abs(FaceOf(target).secondary) * kDegreesPerRadian);
        break;
    case TargetKind::TorusFace:
        add(Quantity::RingDiameter, 2.0 * scale * FaceOf(target).radius);
        add(Quantity::TubeDiameter, 2.0 * scale * FaceOf(target).secondary);
        break;
    case TargetKind::LineEdge:
        add(Quantity::Length, scale * EdgeOf(target).length);
        break;
    case TargetKind::CircleEdge:
        add(Quantity::Diameter, 2.0 * scale * EdgeOf(target).radius);
        add(Quantity::Radius, scale * EdgeOf(target).radius);
        break;
    case TargetKind::ArcEdge:
        add(Quantity::Radius, scale * EdgeOf(target).radius);
        add(Quantity::Diameter, 2.0 * scale * EdgeOf(target).radius);
        add(Quantity::ArcLength, scale * EdgeOf(target).length);
        break;
    case TargetKind::FreeEdge: {
        const auto shape = CollectShape(target);
        if (!shape) {
            return false;
        }
        double length = 0.0;
        for (std::size_t i = 1; i < shape->points.size(); ++i) {
            length += Length(Subtract(shape->points[i], shape->points[i - 1]));
        }
        add(Quantity::Length, length, true);
        break;
    }
    case TargetKind::Vertex:
        add(Quantity::X, anchor[0]);
        add(Quantity::Y, anchor[1]);
        add(Quantity::Z, anchor[2]);
        break;
    }
    if (target.info.kind == TargetKind::CircleEdge || target.info.kind == TargetKind::ArcEdge) {
        add(Quantity::CenterX, anchor[0]);
        add(Quantity::CenterY, anchor[1]);
        add(Quantity::CenterZ, anchor[2]);
    }
    return true;
}

// 选两个对象时，跟在后面的各自的直径
void AddDiameter(const Target& target, int number, std::vector<MeasuredValue>& values)
{
    double radius = 0.0;
    switch (target.info.kind) {
    case TargetKind::CylinderFace:
    case TargetKind::SphereFace: radius = FaceOf(target).radius; break;
    case TargetKind::CircleEdge:
    case TargetKind::ArcEdge: radius = EdgeOf(target).radius; break;
    default: return;
    }
    values.push_back({Quantity::Diameter, 2.0 * target.scale * radius, number, false});
}

// 三角形上离 point 最近的点：依次判断最近点是不是落在三个顶点、三条边上，都不是就在内部
Vector NearestOnTriangle(const Vector& point, const std::array<Vector, 3>& triangle)
{
    const auto& [a, b, c] = triangle;
    // 线段或点（见 Shape）；网格里两个角点重合的三角形（圆锥的顶点、球的极点处）也是一条线段
    const Vector ab = Subtract(a == b ? c : b, a);
    if (a == b || b == c) {
        const double lengthSquared = Dot(ab, ab);
        const double along = lengthSquared > 0.0 ? Dot(Subtract(point, a), ab) / lengthSquared : 0.0;
        return Add(a, Scaled(ab, std::clamp(along, 0.0, 1.0)));
    }
    const Vector ac = Subtract(c, a);
    const Vector fromA = Subtract(point, a);
    const double d1 = Dot(ab, fromA);
    const double d2 = Dot(ac, fromA);
    if (d1 <= 0.0 && d2 <= 0.0) {
        return a;
    }
    const Vector fromB = Subtract(point, b);
    const double d3 = Dot(ab, fromB);
    const double d4 = Dot(ac, fromB);
    if (d3 >= 0.0 && d4 <= d3) {
        return b;
    }
    const double weightC = d1 * d4 - d3 * d2;
    if (weightC <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        return d1 > d3 ? Add(a, Scaled(ab, d1 / (d1 - d3))) : a;
    }
    const Vector fromC = Subtract(point, c);
    const double d5 = Dot(ab, fromC);
    const double d6 = Dot(ac, fromC);
    if (d6 >= 0.0 && d5 <= d6) {
        return c;
    }
    const double weightB = d5 * d2 - d1 * d6;
    if (weightB <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        return d2 > d6 ? Add(a, Scaled(ac, d2 / (d2 - d6))) : a;
    }
    const double weightA = d3 * d6 - d5 * d4;
    if (weightA <= 0.0 && d4 >= d3 && d5 >= d6) {
        const double sum = (d4 - d3) + (d5 - d6);
        return sum > 0.0 ? Add(b, Scaled(Subtract(c, b), (d4 - d3) / sum)) : b;
    }
    const double sum = weightA + weightB + weightC;
    return Add(a, Add(Scaled(ab, weightB / sum), Scaled(ac, weightC / sum)));
}

// 两个点的间距小于现有的才替换。first 总在对象 1 上，second 总在对象 2 上
struct NearestPair {
    double squared = std::numeric_limits<double>::infinity();
    Span points = {};

    void consider(const Vector& first, const Vector& second)
    {
        const Vector offset = Subtract(second, first);
        const double candidate = Dot(offset, offset);
        if (candidate < squared) {
            squared = candidate;
            points = {first, second};
        }
    }
};

// 一个图元的边数：点没有，线段 1 条，三角形 3 条；第 i 条从 corners[i] 到 corners[(i + 1) % 3]
int EdgeCount(const std::array<Vector, 3>& corners)
{
    return corners[1] != corners[2] ? 3 : corners[0] != corners[1] ? 1 : 0;
}

// 两条线段的最近点。长度为 0 或接近平行时可能不是最近的一对，那时最近处在端点上，由点到图元的计算得到
void ConsiderSegments(const Vector& a, const Vector& aEnd, const Vector& b, const Vector& bEnd,
                      NearestPair& nearest)
{
    const Vector alongA = Subtract(aEnd, a);
    const Vector alongB = Subtract(bEnd, b);
    const double aa = Dot(alongA, alongA);
    const double bb = Dot(alongB, alongB);
    if (aa == 0.0 || bb == 0.0) {
        return;
    }
    const Vector offset = Subtract(a, b);
    const double ab = Dot(alongA, alongB);
    const double ao = Dot(alongA, offset);
    const double bo = Dot(alongB, offset);
    const double denominator = aa * bb - ab * ab;
    double s = denominator > 0.0 ? std::clamp((ab * bo - ao * bb) / denominator, 0.0, 1.0) : 0.0;
    double t = (ab * s + bo) / bb;
    if (t < 0.0 || t > 1.0) {
        t = std::clamp(t, 0.0, 1.0);
        s = std::clamp((t * ab - ao) / aa, 0.0, 1.0);
    }
    nearest.consider(Add(a, Scaled(alongA, s)), Add(b, Scaled(alongB, t)));
}

// 线段穿过三角形的那一点；不相交、共面或三角形退化时返回空（共面时由边对边和点到图元得到 0）
std::optional<Vector> SegmentThroughTriangle(const Vector& from, const Vector& to,
                                             const std::array<Vector, 3>& triangle)
{
    const auto& [a, b, c] = triangle;
    const Vector normal = Cross(Subtract(b, a), Subtract(c, a));
    const double fromSide = Dot(Subtract(from, a), normal);
    const double toSide = Dot(Subtract(to, a), normal);
    if (fromSide == toSide || (fromSide > 0.0 && toSide > 0.0) || (fromSide < 0.0 && toSide < 0.0)) {
        return std::nullopt;
    }
    const Vector point = Add(from, Scaled(Subtract(to, from), fromSide / (fromSide - toSide)));
    for (int i = 0; i < 3; ++i) {
        const Vector& corner = triangle[i];
        const Vector side = Subtract(triangle[(i + 1) % 3], corner);
        if (Dot(Cross(side, Subtract(point, corner)), normal) < 0.0) {
            return std::nullopt;
        }
    }
    return point;
}

// 两个图元的边对边和相互穿过
void ConsiderEdges(const std::array<Vector, 3>& first, const std::array<Vector, 3>& second,
                   bool canIntersect, NearestPair& nearest)
{
    const int firstEdges = EdgeCount(first);
    const int secondEdges = EdgeCount(second);
    for (int i = 0; i < firstEdges; ++i) {
        for (int k = 0; k < secondEdges; ++k) {
            ConsiderSegments(first[i], first[(i + 1) % 3], second[k], second[(k + 1) % 3], nearest);
        }
    }
    const auto considerCrossing = [&](const std::array<Vector, 3>& edges, int edgeCount,
                                      const std::array<Vector, 3>& triangle, int triangleEdges) {
        for (int i = 0; triangleEdges == 3 && i < edgeCount; ++i) {
            if (const auto point = SegmentThroughTriangle(edges[i], edges[(i + 1) % 3], triangle)) {
                nearest.consider(*point, *point);
            }
        }
    };
    if (canIntersect) {
        considerCrossing(first, firstEdges, second, secondEdges);
        considerCrossing(second, secondEdges, first, firstEdges);
    }
}

// 图元和它的包围盒
struct BoxedTriangle {
    const std::array<Vector, 3>* corners = nullptr;
    Vector low = {};
    Vector high = {};
};

std::vector<BoxedTriangle> BoxTriangles(const Shape& shape)
{
    std::vector<BoxedTriangle> boxed;
    boxed.reserve(shape.triangles.size());
    for (const auto& corners : shape.triangles) {
        BoxedTriangle item = {&corners, corners[0], corners[0]};
        for (int axis = 0; axis < 3; ++axis) {
            for (const Vector& corner : corners) {
                item.low[axis] = std::min(item.low[axis], corner[axis]);
                item.high[axis] = std::max(item.high[axis], corner[axis]);
            }
        }
        boxed.push_back(item);
    }
    return boxed;
}

// 图元沿一个坐标轴排好序，用来找出沿这个轴可能够近的那一段
struct AxisOrder {
    int axis = 0;
    std::vector<BoxedTriangle> items; // 按包围盒的下限排序
    std::vector<double> highest;      // 到这一项为止的最大上限，不减

    AxisOrder(int sortAxis, std::vector<BoxedTriangle> unsorted)
        : axis(sortAxis), items(std::move(unsorted))
    {
        std::sort(items.begin(), items.end(), [this](const BoxedTriangle& a, const BoxedTriangle& b) {
            return a.low[axis] < b.low[axis];
        });
        double high = -std::numeric_limits<double>::infinity();
        for (const BoxedTriangle& item : items) {
            high = std::max(high, item.high[axis]);
            highest.push_back(high);
        }
    }

    // 沿这个轴与 other 的间距可能不超过 distance 的一段，[first, second)
    std::pair<std::size_t, std::size_t> range(const BoxedTriangle& other, double distance) const
    {
        const auto begin =
            std::lower_bound(highest.begin(), highest.end(), other.low[axis] - distance);
        const auto end = std::upper_bound(
            items.begin(), items.end(), other.high[axis] + distance,
            [this](double value, const BoxedTriangle& item) { return value < item.low[axis]; });
        const auto first = static_cast<std::size_t>(begin - highest.begin());
        return {first, std::max(first, static_cast<std::size_t>(end - items.begin()))};
    }
};

double BoxGapSquared(const BoxedTriangle& a, const BoxedTriangle& b)
{
    double squared = 0.0;
    for (int axis = 0; axis < 3; ++axis) {
        const double gap = std::max({0.0, a.low[axis] - b.high[axis], b.low[axis] - a.high[axis]});
        squared += gap * gap;
    }
    return squared;
}

// 两个网格的最近点。先算一个的顶点到另一个的图元得到上界，再对包围盒间距小于当前最优值的
// 图元对算边对边和相互穿过
Span NearestPoints(const Shape& first, const Shape& second)
{
    constexpr std::size_t kMaxPointPairs = 5000000; // 每个方向；超过时对顶点等间隔抽样
    // 以下两项超过时停止细化，用已经得到的最优值。几万个三角形的单个面才会碰到
    constexpr std::size_t kMaxTrianglePairs = 20000000;  // 算了边对边的图元对
    constexpr std::size_t kMaxScannedPairs = 200000000; // 比较过包围盒的图元对
    NearestPair nearest;
    bool isSampled = false;
    const auto searchPoints = [&](const Shape& from, const Shape& to, bool isSwapped) {
        const std::size_t maxPoints = std::max<std::size_t>(1, kMaxPointPairs / to.triangles.size());
        const std::size_t step = (from.points.size() + maxPoints - 1) / maxPoints;
        isSampled = isSampled || step > 1;
        for (std::size_t i = 0; i < from.points.size(); i += step) {
            const Vector& point = from.points[i];
            for (const auto& triangle : to.triangles) {
                const Vector found = NearestOnTriangle(point, triangle);
                nearest.consider(isSwapped ? found : point, isSwapped ? point : found);
            }
        }
    };
    searchPoints(first, second, false);
    searchPoints(second, first, true);

    // 三个坐标轴里取要检查的图元对最少的
    const std::vector<BoxedTriangle> firstBoxes = BoxTriangles(first);
    const std::vector<BoxedTriangle> secondBoxes = BoxTriangles(second);
    std::optional<AxisOrder> order;
    std::size_t fewest = 0;
    for (int axis = 0; axis < 3; ++axis) {
        AxisOrder candidate(axis, secondBoxes);
        std::size_t count = 0;
        for (const BoxedTriangle& item : firstBoxes) {
            const auto [begin, end] = candidate.range(item, std::sqrt(nearest.squared));
            count += end - begin;
        }
        if (!order || count < fewest) {
            fewest = count;
            order = std::move(candidate);
        }
    }

    std::size_t pairCount = 0;
    std::size_t scannedCount = 0;
    for (const BoxedTriangle& item : firstBoxes) {
        const auto [begin, end] = order->range(item, std::sqrt(nearest.squared));
        scannedCount += end - begin;
        if (scannedCount > kMaxScannedPairs) {
            return nearest.points;
        }
        for (std::size_t i = begin; i < end; ++i) {
            const BoxedTriangle& other = order->items[i];
            const double gapSquared = BoxGapSquared(item, other);
            if (gapSquared >= nearest.squared) { // 最优值已经是 0 时也从这里跳过
                continue;
            }
            if (++pairCount > kMaxTrianglePairs) {
                return nearest.points;
            }
            if (isSampled) { // 上面没有算全的顶点到图元
                for (int k = 0; k < 3; ++k) {
                    const Vector& a = (*item.corners)[k];
                    const Vector& b = (*other.corners)[k];
                    nearest.consider(a, NearestOnTriangle(a, *other.corners));
                    nearest.consider(NearestOnTriangle(b, *item.corners), b);
                }
            }
            ConsiderEdges(*item.corners, *other.corners, gapSquared == 0.0, nearest);
        }
    }
    return nearest.points;
}

// 两个方向的夹角，0 到 90 度。接近 0 度时 acos 的精度不够，所以用 atan2
double AngleBetween(const Vector& a, const Vector& b)
{
    return std::atan2(Length(Cross(a, b)), std::abs(Dot(a, b))) * kDegreesPerRadian;
}

// 两条不平行的直线的公垂线的两个垂足
Span CommonPerpendicular(const Target& first, const Target& second)
{
    const Vector normal = Cross(first.direction, second.direction);
    const double normalSquared = Dot(normal, normal);
    const Vector offset = Subtract(second.info.anchor, first.info.anchor);
    const double alongFirst = Dot(Cross(offset, second.direction), normal) / normalSquared;
    const double alongSecond = Dot(Cross(offset, first.direction), normal) / normalSquared;
    return {Add(first.info.anchor, Scaled(first.direction, alongFirst)),
            Add(second.info.anchor, Scaled(second.direction, alongSecond))};
}

// 两个解析基准之间的夹角（没有点的时候）和实现距离的两个点（有距离的时候）
void MeasureBases(const Target& first,
                  const Target& second,
                  std::optional<double>& angle,
                  std::optional<Span>& span)
{
    const auto fromFirst = [&] {
        return Span{first.info.anchor, FootOnBasis(first.info.anchor, second)};
    };
    const auto fromSecond = [&] {
        return Span{FootOnBasis(second.info.anchor, first), second.info.anchor};
    };
    if (first.basis == BasisKind::Point) {
        span = fromFirst();
        return;
    }
    if (second.basis == BasisKind::Point) {
        span = fromSecond();
        return;
    }

    angle = AngleBetween(first.direction, second.direction);
    if (first.basis != second.basis) { // 直线与平面：减去的是与法向的夹角
        angle = std::atan2(std::abs(Dot(first.direction, second.direction)),
                           Length(Cross(first.direction, second.direction)))
                * kDegreesPerRadian;
    }
    if (*angle < kParallelDegrees) {
        // 平面在前、直线在后时从直线作垂足：从平面上的点向直线作垂线，一般不垂直于平面
        const bool isPlaneThenLine =
            first.basis == BasisKind::Plane && second.basis == BasisKind::Line;
        span = isPlaneThenLine ? fromSecond() : fromFirst();
    } else if (first.basis == BasisKind::Line && second.basis == BasisKind::Line) {
        span = CommonPerpendicular(first, second);
    }
}

} // namespace

Measurement Measure(const LoadedModel& model, const std::vector<MeasureTarget>& targets)
{
    if (targets.empty() || targets.size() > 2) {
        return {};
    }
    std::vector<Target> resolved;
    Measurement result;
    for (const MeasureTarget& picked : targets) {
        auto target = ResolveTarget(model, picked);
        if (!target) {
            return {};
        }
        result.targets.push_back(target->info);
        resolved.push_back(std::move(*target));
    }

    const Target& first = resolved.front();
    if (resolved.size() == 1) {
        return AddOwnValues(first, result.values) ? result : Measurement{};
    }

    const Target& second = resolved.back();
    const bool isApproximate =
        first.basis == BasisKind::None || second.basis == BasisKind::None;
    std::optional<double> angle;
    if (isApproximate) {
        const auto firstShape = CollectShape(first);
        const auto secondShape = CollectShape(second);
        if (!firstShape || !secondShape) {
            return {};
        }
        result.span = NearestPoints(*firstShape, *secondShape);
    } else {
        MeasureBases(first, second, angle, result.span);
    }

    if (result.span) {
        const Vector delta = Subtract((*result.span)[1], (*result.span)[0]);
        const Quantity distance = isApproximate ? Quantity::NearestDistance
                                  : first.isCentered && second.isCentered
                                      ? Quantity::CenterDistance
                                      : Quantity::Distance;
        result.values = {{distance, Length(delta), 0, isApproximate},
                         {Quantity::DeltaX, std::abs(delta[0]), 0, isApproximate},
                         {Quantity::DeltaY, std::abs(delta[1]), 0, isApproximate},
                         {Quantity::DeltaZ, std::abs(delta[2]), 0, isApproximate}};
    }
    if (angle) {
        result.values.push_back({Quantity::Angle, *angle, 0, false});
    }
    AddDiameter(first, 1, result.values);
    AddDiameter(second, 2, result.values);
    return result;
}
