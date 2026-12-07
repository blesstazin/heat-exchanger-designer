// Теплофизические свойства сред и справочные структуры (без зависимостей от Qt).
#pragma once

#include <string>
#include <vector>

namespace hx {

constexpr double kPi = 3.14159265358979323846;

// Свойства среды в одной точке. Все величины в СИ.
struct FluidProps {
    double rho = 0.0;     // плотность, кг/м3
    double cp = 0.0;      // теплоёмкость, Дж/(кг*К)
    double lambda = 0.0;  // теплопроводность, Вт/(м*К)
    double mu = 0.0;      // динамическая вязкость, Па*с

    double Pr() const { return cp * mu / lambda; }
    bool valid() const { return rho > 0 && cp > 0 && lambda > 0 && mu > 0; }
};

struct PropertyPoint {
    double T;  // °C
    FluidProps p;
};

// Табличная зависимость свойств от температуры (из БД).
// rho, cp, lambda — линейная интерполяция; mu — интерполяция по ln(mu),
// т.к. вязкость жидкостей меняется с температурой примерно экспоненциально.
class PropertyTable {
public:
    std::string name;
    std::vector<PropertyPoint> points;  // отсортированы по T

    void sortPoints();
    bool empty() const { return points.empty(); }
    double tMin() const;
    double tMax() const;
    bool covers(double T) const;
    FluidProps at(double T) const;  // вне диапазона — по крайним точкам (с предупреждением выше)
};

struct Material {
    std::string name;
    double lambda = 50.0;       // Вт/(м*К)
    double sigmaAllow = 147.0;  // допускаемое напряжение, МПа
    double density = 7850.0;    // кг/м3
};

struct TubeSize {
    std::string label;  // например "25x2"
    double dOut = 0.025;  // м
    double wall = 0.002;  // м
    double dIn() const { return dOut - 2.0 * wall; }
};

}  // namespace hx
