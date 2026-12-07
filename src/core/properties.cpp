#include "properties.h"

#include <algorithm>
#include <cmath>

namespace hx {

void PropertyTable::sortPoints() {
    std::sort(points.begin(), points.end(),
              [](const PropertyPoint& a, const PropertyPoint& b) { return a.T < b.T; });
}

double PropertyTable::tMin() const { return points.empty() ? 0.0 : points.front().T; }
double PropertyTable::tMax() const { return points.empty() ? 0.0 : points.back().T; }

bool PropertyTable::covers(double T) const {
    return !points.empty() && T >= tMin() - 1e-9 && T <= tMax() + 1e-9;
}

FluidProps PropertyTable::at(double T) const {
    if (points.empty()) return {};
    if (points.size() == 1 || T <= points.front().T) return points.front().p;
    if (T >= points.back().T) return points.back().p;

    // Поиск отрезка [i-1, i], содержащего T
    auto it = std::lower_bound(points.begin(), points.end(), T,
                               [](const PropertyPoint& a, double t) { return a.T < t; });
    const PropertyPoint& b = *it;
    const PropertyPoint& a = *(it - 1);
    const double s = (T - a.T) / (b.T - a.T);

    FluidProps r;
    r.rho = a.p.rho + s * (b.p.rho - a.p.rho);
    r.cp = a.p.cp + s * (b.p.cp - a.p.cp);
    r.lambda = a.p.lambda + s * (b.p.lambda - a.p.lambda);
    r.mu = std::exp(std::log(a.p.mu) + s * (std::log(b.p.mu) - std::log(a.p.mu)));
    return r;
}

}  // namespace hx
