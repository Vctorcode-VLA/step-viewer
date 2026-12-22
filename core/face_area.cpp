#include "core/face_area.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Face.hxx>
#include <NCollection_HArray1.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>
#include <gp_Vec2d.hxx>
#include <math_Function.hxx>
#include <math_KronrodSingleIntegration.hxx>

namespace {

constexpr double kSmallestInterval = 1.0e-9; // 参数区间短于此值时忽略，与 OCCT 相同
constexpr int kKronrodPoints = 15;
constexpr int kMaxIterations = 1000;

double Integrate(math_Function& function, double lower, double upper, double tolerance)
{
    const math_KronrodSingleIntegration integral(
        function, lower, upper, kKronrodPoints, tolerance, kMaxIterations);
    if (!integral.IsDone()) {
        throw std::runtime_error("面积积分不收敛");
    }
    return integral.Value();
}

// 固定 V 时的面积微元 |dS/dU x dS/dV|
class AreaDensity : public math_Function {
public:
    explicit AreaDensity(const BRepGProp_Face& surface) : surface_(surface) {}
    void SetV(double v) { v_ = v; }

    bool Value(const double u, double& result) override
    {
        gp_Pnt point;
        gp_Vec normal;
        surface_.Normal(u, v_, point, normal);
        result = normal.Magnitude();
        return true;
    }

private:
    const BRepGProp_Face& surface_;
    double v_ = 0.0;
};

// 按格林公式把面积化为边界积分：沿参数域边界 (u(t), v(t)) 积分 v'(t) * ∫[uMin, u(t)] |N| du
class BoundaryIntegrand : public math_Function {
public:
    BoundaryIntegrand(const BRepGProp_Face& surface, double uMin, double tolerance)
        : surface_(surface), density_(surface), uMin_(uMin), tolerance_(tolerance)
    {
    }

    bool Value(const double t, double& result) override
    {
        gp_Pnt2d point;
        gp_Vec2d tangent;
        surface_.D12d(t, point, tangent);
        result = 0.0;
        if (point.X() - uMin_ < kSmallestInterval || tangent.Y() == 0.0) {
            return true;
        }
        density_.SetV(point.Y());
        // B 样条曲面和 B 样条的拉伸面按节点分段
        const occ::handle<NCollection_HArray1<double>> knots =
            surface_.GetUKnots(uMin_, point.X());
        for (int i = knots->Lower(); i < knots->Upper(); ++i) {
            if (knots->Value(i + 1) - knots->Value(i) >= kSmallestInterval) {
                result += Integrate(density_, knots->Value(i), knots->Value(i + 1), tolerance_);
            }
        }
        result *= tangent.Y();
        return true;
    }

private:
    const BRepGProp_Face& surface_;
    AreaDensity density_;
    double uMin_;
    double tolerance_;
};

// 沿 surface 当前载入的边界曲线积分
double IntegrateLoadedCurve(const BRepGProp_Face& surface, double uMin, double tolerance)
{
    // 内层比外层更准，否则外层误差估计会被内层误差干扰
    BoundaryIntegrand integrand(surface, uMin, 0.1 * tolerance);
    const occ::handle<NCollection_HArray1<double>> knots =
        surface.GetTKnots(surface.FirstParameter(), surface.LastParameter());
    double sum = 0.0;
    for (int i = knots->Lower(); i < knots->Upper(); ++i) {
        if (knots->Value(i + 1) - knots->Value(i) >= kSmallestInterval) {
            sum += Integrate(integrand, knots->Value(i), knots->Value(i + 1), tolerance);
        }
    }
    return sum;
}

} // namespace

double FaceArea(const TopoDS_Face& face, double relativeTolerance)
{
    BRepGProp_Face surface(true);
    surface.Load(face);
    double uMin = 0.0, uMax = 0.0, vMin = 0.0, vMax = 0.0;
    surface.Bounds(uMin, uMax, vMin, vMax);

    double area = 0.0;
    if (face.NbChildren() == 0) {
        // 没有边界的面以整个参数域为界，只有 U = uMax 这条边有贡献
        surface.Load(false, GeomAbs_IsoU);
        area = IntegrateLoadedCurve(surface, uMin, relativeTolerance);
    } else {
        for (BRepGProp_Domain domain(face); domain.More(); domain.Next()) {
            if (!surface.Load(domain.Value())) {
                throw std::runtime_error("面的边缺少参数曲线，无法求面积");
            }
            area += IntegrateLoadedCurve(surface, uMin, relativeTolerance);
        }
    }
    return std::abs(area);
}
