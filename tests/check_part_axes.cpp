// 检查从实例矩阵取零件坐标系时行和列没有弄反。不需要 STEP 文件，也不依赖 Qt。
#include <array>
#include <cmath>
#include <cstdio>

#include "app/part_axes.h"

namespace {

bool Expect(const std::array<double, 3>& value, const std::array<double, 3>& expected, const char* message)
{
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(value[axis] - expected[axis]) > 1e-12) {
            std::printf("错误：%s 是 (%g, %g, %g)\n", message, value[0], value[1], value[2]);
            return false;
        }
    }
    return true;
}

} // namespace

int main()
{
    // 绕 Z 转 90°、放大 2 倍、平移 (10, 20, 30)
    const PartAxes axes = PartAxesOf({0, -2, 0, 10, 2, 0, 0, 20, 0, 0, 2, 30});
    bool passed = Expect(axes.origin, {10, 20, 30}, "原点");
    passed = Expect(axes.directions[0], {0, 1, 0}, "X 轴") && passed;
    passed = Expect(axes.directions[1], {-1, 0, 0}, "Y 轴") && passed;
    passed = Expect(axes.directions[2], {0, 0, 1}, "Z 轴") && passed;
    return passed ? 0 : 1;
}
