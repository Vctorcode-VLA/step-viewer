// 检查点选：射线命中最近的零件实例，跳过被排除的，偏开或背后的不算。不依赖 OpenCASCADE。
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>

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
    const bool isPassed = Check() && CheckClosure() && CheckClippedPicking();
    std::puts(isPassed ? "通过" : "未通过");
    return isPassed ? 0 : 1;
}
