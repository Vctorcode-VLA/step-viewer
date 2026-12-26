#include "app/part_axes.h"

#include <cmath>

PartAxes PartAxesOf(const std::array<double, 12>& matrix)
{
    PartAxes axes;
    for (int row = 0; row < 3; ++row) {
        axes.origin[row] = matrix[row * 4 + 3];
    }
    for (int column = 0; column < 3; ++column) {
        const double length = std::hypot(matrix[column], matrix[4 + column], matrix[8 + column]);
        if (length > 0.0) { // 缩放为 0 时方向保持为零向量
            for (int row = 0; row < 3; ++row) {
                axes.directions[column][row] = matrix[row * 4 + column] / length;
            }
        }
    }
    return axes;
}
