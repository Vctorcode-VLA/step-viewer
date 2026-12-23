// 检查点选：射线命中最近的零件实例，跳过被排除的，偏开或背后的不算。不依赖 OpenCASCADE。
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>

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
    const bool isPassed = Check();
    std::puts(isPassed ? "通过" : "未通过");
    return isPassed ? 0 : 1;
}
