// 检查点选：射线命中最近的零件实例，跳过被排除的，偏开或背后的不算；
// 测量用的点选吸附到看得见的边和顶点。不依赖 OpenCASCADE。
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <vector>

#include "core/mesh_closure.h"
#include "core/model_picking.h"

namespace {

using Vector = std::array<double, 3>;

// z = 0 平面上的矩形，两个三角形
ModelPart MakeRectangle(float width, float height)
{
    ModelPart part;
    part.mesh.positions = {0, 0, 0, width, 0, 0, width, height, 0, 0, height, 0};
    part.mesh.normals = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    part.mesh.indices = {0, 1, 2, 0, 2, 3};
    part.mesh.faces = {{0, 2}};
    part.bbox = {0, 0, 0, width, height, 0};
    return part;
}

// 沿 +X 看过去，前面是零件 1，后面是零件 0 的第 2 个实例。矩形都很窄，矩阵用反了就打不中
LoadedModel MakeModel()
{
    LoadedModel model;
    model.parts = {MakeRectangle(10, 2), MakeRectangle(6, 1)};
    model.parts[0].instances = {
        // 只平移，在射线经过的范围之外
        {1, 0, 0, 0, 0, 1, 0, 100, 0, 0, 1, 0},
        // 零件的 (x, y, z) 变到世界的 (z, x, y) 再平移：占 y 20 到 30、z 5 到 7，在 x = 50 处
        {0, 0, 1, 50, 1, 0, 0, 20, 0, 1, 0, 5},
    };
    // 同样的旋转，再放大 2 倍：占 y 18 到 30、z 5 到 7，在 x = 40 处
    model.parts[1].instances = {{0, 0, 2, 40, 2, 0, 0, 18, 0, 2, 0, 5}};
    return model;
}

bool Expect(const char* title,
            const std::optional<PickHit>& hit,
            const std::optional<PickHit>& expected)
{
    const bool isSame = hit.has_value() == expected.has_value()
                        && (!hit
                            || (hit->part == expected->part && hit->instance == expected->instance
                                && std::abs(hit->distance - expected->distance) < 1e-9));
    if (!isSame) {
        std::printf("错误：%s的结果不对\n", title);
    }
    return isSame;
}

// 边长 10 的方块，和读入的网格一样各面不共享顶点；x = 0 的面写成 -0.0，也要能与邻面对上
ModelPart MakeBox()
{
    ModelPart part;
    for (int axis = 0; axis < 3; ++axis) {
        for (const float side : {0.0f, 10.0f}) {
            const auto first = static_cast<std::uint32_t>(part.mesh.positions.size() / 3);
            for (const auto& corner : {std::array<float, 2>{0, 0}, {10, 0}, {10, 10}, {0, 10}}) {
                float point[3] = {};
                point[axis] = axis == 0 && side == 0.0f ? -0.0f : side;
                point[(axis + 1) % 3] = corner[0];
                point[(axis + 2) % 3] = corner[1];
                part.mesh.positions.insert(part.mesh.positions.end(), point, point + 3);
            }
            for (const std::uint32_t offset : {0, 1, 2, 0, 2, 3}) {
                part.mesh.indices.push_back(first + offset);
            }
        }
    }
    part.bbox = {0, 0, 0, 10, 10, 10};
    part.meshIsClosed = true;
    return part;
}

// 两个方块，分别从 x = first 和 x = second 开始
LoadedModel MakeBoxes(double first, double second)
{
    LoadedModel model;
    model.parts = {MakeBox(), MakeBox()};
    model.parts[0].instances = {{1, 0, 0, first, 0, 1, 0, 0, 0, 0, 1, 0}};
    model.parts[1].instances = {{1, 0, 0, second, 0, 1, 0, 0, 0, 0, 1, 0}};
    return model;
}

bool CheckClosure()
{
    MeshData mesh = MakeBox().mesh;
    const bool isBoxClosed = IsClosedMesh(mesh);
    mesh.indices.resize(mesh.indices.size() - 6); // 去掉一个面
    if (!isBoxClosed || IsClosedMesh(mesh) || IsClosedMesh(MeshData{})) {
        std::puts("错误：网格是否封闭判断得不对");
        return false;
    }
    return true;
}

bool CheckClippedPicking()
{
    const auto all = [](std::size_t, std::size_t) { return true; };
    // 零件 0 在 x 0 到 10，零件 1 在 x 20 到 30。射线避开各面的棱和对角线
    LoadedModel model = MakeBoxes(0, 20);
    const Vector origin = {-5, 3, 4};
    const Vector forward = {1, 0, 0};
    // 保留 x >= position 的一侧，视线从切掉的一侧来
    const auto keepBeyond = [](double position) { return ClipPlane{{1, 0, 0}, -position}; };
    // 保留 x <= position 的一侧，视线从保留的一侧来
    const auto keepBefore = [](double position) { return ClipPlane{{-1, 0, 0}, position}; };
    const auto pick = [&](const ClipPlane& clip) {
        return PickInstance(model, origin, forward, all, &clip);
    };
    bool isPassed = Expect("前面的方块整个切掉时", pick(keepBeyond(15)), PickHit{1, 0, 25.0});
    isPassed = Expect("点在截面上", pick(keepBeyond(5)), PickHit{0, 0, 10.0}) && isPassed;
    isPassed = Expect("从保留的一侧看", pick(keepBefore(5)), PickHit{0, 0, 5.0}) && isPassed;
    isPassed = Expect("全部切掉时", pick(keepBefore(-2)), std::nullopt) && isPassed;
    model.parts[0].meshIsClosed = false;
    isPassed = Expect("网格不封闭时", pick(keepBeyond(5)), PickHit{0, 0, 15.0}) && isPassed;

    // 两个方块在 x = 10 贴合，零件 0 在切掉的一侧；平面比贴合面向保留的一侧偏了一点
    const LoadedModel touching = MakeBoxes(10, 0);
    const ClipPlane clip = keepBefore(10 - 1e-4);
    return Expect("剖切面在贴合面上",
                  PickInstance(touching, {30, 3, 4}, {-1, 0, 0}, all, &clip),
                  PickHit{1, 0, 20 + 1e-4})
           && isPassed;
}

std::uint32_t FindVertex(const PartGeometry& geometry, const Vector& point)
{
    return static_cast<std::uint32_t>(
        std::find(geometry.vertices.begin(), geometry.vertices.end(), point)
        - geometry.vertices.begin());
}

// 以两个角点为端点的边
std::uint32_t FindEdge(const PartGeometry& geometry, const Vector& from, const Vector& to)
{
    const auto a = static_cast<std::int32_t>(FindVertex(geometry, from));
    const auto b = static_cast<std::int32_t>(FindVertex(geometry, to));
    const auto edge = std::find_if(
        geometry.edges.begin(), geometry.edges.end(), [a, b](const EdgeGeometry& candidate) {
            return (candidate.startVertex == a && candidate.endVertex == b)
                   || (candidate.startVertex == b && candidate.endVertex == a);
        });
    return static_cast<std::uint32_t>(edge - geometry.edges.begin());
}

constexpr std::uint32_t kFrontFace = 1; // x = 0
constexpr std::uint32_t kBackFace = 2;  // x = 10

// MakeBox 的方块加上面、边、顶点。第 0 个面没有三角形，后面依次是 x、y、z 方向的六个面
ModelPart MakeBoxWithGeometry()
{
    ModelPart part = MakeBox();
    PartGeometry& geometry = part.geometry;
    part.mesh.faces = {{0, 0}};
    geometry.faceEdgeStarts = {0, 0};
    for (std::uint32_t face = 0; face < 6; ++face) {
        part.mesh.faces.push_back({2 * face, 2});
        const auto corner = [&](std::uint32_t k) {
            const float* p = &part.mesh.positions[std::size_t{3} * (4 * face + k % 4)];
            return Vector{p[0], p[1], p[2]};
        };
        for (std::uint32_t k = 0; k < 4; ++k) {
            if (FindVertex(geometry, corner(k)) == geometry.vertices.size()) {
                geometry.vertices.push_back(corner(k));
            }
        }
        for (std::uint32_t k = 0; k < 4; ++k) {
            const std::uint32_t found = FindEdge(geometry, corner(k), corner(k + 1));
            if (found == geometry.edges.size()) {
                EdgeGeometry edge;
                edge.startVertex = static_cast<std::int32_t>(FindVertex(geometry, corner(k)));
                edge.endVertex = static_cast<std::int32_t>(FindVertex(geometry, corner(k + 1)));
                edge.firstPoint = static_cast<std::uint32_t>(geometry.edgePoints.size());
                edge.pointCount = 2;
                geometry.edges.push_back(edge);
                geometry.edgePoints.insert(geometry.edgePoints.end(),
                                           {4 * face + k, 4 * face + (k + 1) % 4});
            }
            geometry.faceEdges.push_back(found);
        }
        geometry.faceEdgeStarts.push_back(static_cast<std::uint32_t>(geometry.faceEdges.size()));
    }
    geometry.faces.resize(part.mesh.faces.size());
    return part;
}

// 给一个面加一条没有端点的边，折线经过 points（作为新的网格顶点）。返回边的序号
std::uint32_t AddEdge(ModelPart& part, std::uint32_t face, const std::vector<Vector>& points)
{
    PartGeometry& geometry = part.geometry;
    EdgeGeometry edge;
    edge.firstPoint = static_cast<std::uint32_t>(geometry.edgePoints.size());
    edge.pointCount = static_cast<std::uint32_t>(points.size());
    for (const Vector& point : points) {
        geometry.edgePoints.push_back(static_cast<std::uint32_t>(part.mesh.positions.size() / 3));
        for (const double value : point) {
            part.mesh.positions.push_back(static_cast<float>(value));
        }
    }
    const auto index = static_cast<std::uint32_t>(geometry.edges.size());
    geometry.edges.push_back(edge);
    geometry.faceEdges.insert(geometry.faceEdges.begin() + geometry.faceEdgeStarts[face + 1], index);
    for (std::size_t i = face + 1; i < geometry.faceEdgeStarts.size(); ++i) {
        ++geometry.faceEdgeStarts[i];
    }
    return index;
}

bool ExpectEntity(const char* title,
                  const std::optional<EntityHit>& hit,
                  EntityKind kind,
                  std::uint32_t index,
                  const Vector& point)
{
    const EntityRef expected = {0, 0, kind, index};
    bool isSame = hit && hit->entity == expected;
    for (int axis = 0; isSame && axis < 3; ++axis) {
        isSame = std::abs(hit->point[axis] - point[axis]) < 1e-6;
    }
    if (!isSame) {
        std::printf("错误：%s，选中的对象不对\n", title);
    }
    return isSame;
}

bool CheckEntityPicking()
{
    // 沿 +X 看方块 x = 0 的面。顶点的吸附半径是 1，边是 0.5（世界长度）
    const auto pick = [](const ModelPart& part, const Vector& origin, const ClipPlane* clip = nullptr) {
        LoadedModel model;
        model.parts = {part};
        const auto all = [](std::size_t, std::size_t) { return true; };
        return PickEntity(model, origin, {1, 0, 0}, all, clip, 1.0, 0.5);
    };
    ModelPart box = MakeBoxWithGeometry();
    box.instances = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
    const std::uint32_t edgeAlongZ = FindEdge(box.geometry, {0, 0, 0}, {0, 0, 10});
    const std::uint32_t edgeAlongY = FindEdge(box.geometry, {0, 0, 0}, {0, 10, 0});
    const std::uint32_t corner = FindVertex(box.geometry, {0, 0, 0});

    bool isPassed = ExpectEntity(
        "对着面的中间", pick(box, {-5, 3, 4}), EntityKind::Face, kFrontFace, {0, 3, 4});
    isPassed = ExpectEntity("靠近边", pick(box, {-5, 0.4, 4}), EntityKind::Edge, edgeAlongZ, {0, 0, 4})
               && isPassed;
    isPassed = ExpectEntity(
                   "靠近顶点", pick(box, {-5, 0.4, 0.5}), EntityKind::Vertex, corner, {0, 0, 0})
               && isPassed;

    // 背面的对角线放进正面的边表，它在屏幕上从正面的中间穿过
    ModelPart hiddenEdge = box;
    AddEdge(hiddenEdge, kFrontFace, {{10, 0, 0}, {10, 10, 10}});
    isPassed = ExpectEntity("边被挡住", pick(hiddenEdge, {-5, 5.1, 5}), EntityKind::Face, kFrontFace,
                            {0, 5.1, 5})
               && isPassed;
    // 同一条边近的一段在背面，远一点的一段在正面
    ModelPart partlyHidden = box;
    const std::uint32_t partlyHiddenEdge =
        AddEdge(partlyHidden, kFrontFace, {{10, 0, 0}, {10, 10, 10}, {0, 6, 5.25}, {0, 4, 5.25}});
    isPassed = ExpectEntity("边近的一段被挡住", pick(partlyHidden, {-5, 5.1, 5}), EntityKind::Edge,
                            partlyHiddenEdge, {0, 5.1, 5.25})
               && isPassed;

    // 保留 y >= 0.3：顶点和 y = 0 的边已经切掉，z = 0 的边还在
    const ClipPlane keepAbove = {{0, 1, 0}, -0.3};
    isPassed = ExpectEntity("顶点已经切掉", pick(box, {-5, 0.5, 0.4}, &keepAbove), EntityKind::Edge,
                            edgeAlongY, {0, 0.5, 0})
               && isPassed;

    // 切掉正面，看到背面的内侧。网格算作不封闭，否则命中的是截面
    ModelPart open = box;
    open.meshIsClosed = false;
    const std::uint32_t diagonal = AddEdge(open, kBackFace, {{10, 0, 0}, {10, 10, 10}});
    const ClipPlane keepBeyond = {{1, 0, 0}, -5};
    isPassed = ExpectEntity("切掉的表面在边的前面", pick(open, {-5, 5.25, 5}, &keepBeyond),
                            EntityKind::Edge, diagonal, {10, 5.125, 5.125})
               && isPassed;
    // 剖切面斜着：光标处的正面切掉了，边上最近的那一点前面的正面还在
    const ClipPlane oblique = {{1, -4, 0}, 21.5};
    isPassed = ExpectEntity("斜的剖切面留下的表面挡住边", pick(open, {-5, 5.5, 5}, &oblique),
                            EntityKind::Face, kBackFace, {10, 5.5, 5})
               && isPassed;
    LoadedModel closedModel;
    closedModel.parts = {box};
    const auto all = [](std::size_t, std::size_t) { return true; };
    if (PickEntity(closedModel, {-5, 0.4, 4}, {1, 0, 0}, all, &keepBeyond, 1.0, 0.5)) {
        std::puts("错误：点在截面上时选中了对象");
        isPassed = false;
    }

    // 零件的 (x, y, z) 放大 2 倍后变到世界的 (z, x, y) 再平移，沿世界的 +Y 看。direction 的长度不是 1
    LoadedModel turned;
    turned.parts = {box};
    turned.parts[0].instances = {{0, 0, 2, 50, 2, 0, 0, 20, 0, 2, 0, 5}};
    const auto pickTurned = [&](double y, double z, double vertexRadius, double edgeRadius) {
        return PickEntity(turned, {2 * z + 50, 0, 2 * y + 5}, {0, 3, 0}, all, nullptr, vertexRadius,
                          edgeRadius);
    };
    // 离边 0.4，世界里是 0.8；离顶点约 0.57，世界里约 1.13
    isPassed = ExpectEntity("放大后边在半径外", pickTurned(0.4, 4, 1.0, 0.7), EntityKind::Face,
                            kFrontFace, {58, 20, 5.8})
               && isPassed;
    isPassed = ExpectEntity("放大后边在半径内", pickTurned(0.4, 4, 1.0, 0.9), EntityKind::Edge,
                            edgeAlongZ, {58, 20, 5})
               && isPassed;
    isPassed = ExpectEntity("放大后顶点在半径外", pickTurned(0.4, 0.4, 1.1, 0.7), EntityKind::Face,
                            kFrontFace, {50.8, 20, 5.8})
               && isPassed;
    return ExpectEntity("放大后顶点在半径内", pickTurned(0.4, 0.4, 1.2, 0.7), EntityKind::Vertex,
                        corner, {50, 20, 5})
           && isPassed;
}

bool Check()
{
    const LoadedModel model = MakeModel();
    const auto all = [](std::size_t, std::size_t) { return true; };
    const auto withoutFront = [](std::size_t part, std::size_t) { return part != 1; };
    const Vector origin = {0, 28, 6};
    const Vector forward = {2, 0, 0}; // 长度为 2，距离以它为单位
    const bool results[] = {
        Expect("最近的命中", PickInstance(model, origin, forward, all), PickHit{1, 0, 20.0}),
        Expect("排除前面的零件后",
               PickInstance(model, origin, forward, withoutFront),
               PickHit{0, 1, 25.0}),
        Expect("射线偏开时", PickInstance(model, {0, 28, 8}, forward, all), std::nullopt),
        Expect("模型在背后时", PickInstance(model, origin, {-2, 0, 0}, all), std::nullopt),
    };
    for (const bool isPassed : results) {
        if (!isPassed) {
            return false;
        }
    }
    return true;
}

} // namespace

int main()
{
    const bool isPassed = Check() && CheckClosure() && CheckClippedPicking() && CheckEntityPicking();
    std::puts(isPassed ? "通过" : "未通过");
    return isPassed ? 0 : 1;
}
