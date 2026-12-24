// 点选和测量共用的三维向量计算。内部使用，界面代码不包含它。
#pragma once

#include <array>
#include <cmath>

using Vector = std::array<double, 3>;

inline Vector Add(const Vector& a, const Vector& b)
{
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

inline Vector Subtract(const Vector& a, const Vector& b)
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

inline Vector Scaled(const Vector& a, double factor)
{
    return {a[0] * factor, a[1] * factor, a[2] * factor};
}

inline Vector Cross(const Vector& a, const Vector& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

inline double Dot(const Vector& a, const Vector& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline double Length(const Vector& a)
{
    return std::sqrt(Dot(a, a));
}

// 下面的 matrix 是 ModelPart::instances 里的 3x4 实例矩阵：旋转、等比缩放加平移

inline Vector TransformDirection(const std::array<double, 12>& matrix, const Vector& a)
{
    return {matrix[0] * a[0] + matrix[1] * a[1] + matrix[2] * a[2],
            matrix[4] * a[0] + matrix[5] * a[1] + matrix[6] * a[2],
            matrix[8] * a[0] + matrix[9] * a[1] + matrix[10] * a[2]};
}

inline Vector TransformPoint(const std::array<double, 12>& matrix, const Vector& point)
{
    return Add(TransformDirection(matrix, point), {matrix[3], matrix[7], matrix[11]});
}

inline double MatrixScale(const std::array<double, 12>& matrix)
{
    return Length({matrix[0], matrix[1], matrix[2]});
}
