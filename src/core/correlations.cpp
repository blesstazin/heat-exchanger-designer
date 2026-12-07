#include "correlations.h"

#include <algorithm>
#include <cmath>

#include "properties.h"

namespace hx {

namespace {
double nuLaminar(double Re, double Pr, double dIn, double length) {
    // Зидер–Тейт для развивающегося течения; асимптота 3.66 для стабилизированного
    return std::max(3.66, 1.86 * std::cbrt(Re * Pr * dIn / length));
}
double nuGnielinski(double Re, double Pr) {
    const double f = std::pow(0.790 * std::log(Re) - 1.64, -2.0);
    return (f / 8.0) * (Re - 1000.0) * Pr / (1.0 + 12.7 * std::sqrt(f / 8.0) * (std::pow(Pr, 2.0 / 3.0) - 1.0));
}
double nuDittusBoelter(double Re, double Pr, bool fluidHeated) {
    return 0.023 * std::pow(Re, 0.8) * std::pow(Pr, fluidHeated ? 0.4 : 0.3);
}
}  // namespace

double nusseltTube(double Re, double Pr, double dIn, double length, bool fluidHeated) {
    // Границы режимов сглажены линейным смешением, чтобы Nu(Re) была непрерывной:
    // разрыв корреляций на границе режимов приводил к зацикливанию итераций по K
    // (см. docs/REPORT.md, раздел «Сходимость»).
    if (Re < 2300.0) return nuLaminar(Re, Pr, dIn, length);
    if (Re < 3000.0) {
        const double w = (Re - 2300.0) / 700.0;
        return (1.0 - w) * nuLaminar(Re, Pr, dIn, length) + w * nuGnielinski(Re, Pr);
    }
    if (Re < 8000.0) return nuGnielinski(Re, Pr);
    if (Re < 12000.0) {
        const double w = (Re - 8000.0) / 4000.0;
        return (1.0 - w) * nuGnielinski(Re, Pr) + w * nuDittusBoelter(Re, Pr, fluidHeated);
    }
    return nuDittusBoelter(Re, Pr, fluidHeated);
}

double darcyFriction(double Re) {
    if (Re < 2300.0) return 64.0 / Re;
    const double t = 1.82 * std::log10(Re) - 1.64;
    return 1.0 / (t * t);
}

double tubeSidePressureDrop(double Re, double rho, double w, double length, double dIn, int passes) {
    const double dyn = rho * w * w / 2.0;
    return passes * (darcyFriction(Re) * length / dIn + 4.0) * dyn;
}

double kernEquivalentDiameter(double dOut, double pitch) {
    // De = 4·(площадь сечения ячейки) / (смоченный периметр) для треугольной разбивки
    return 1.10 / dOut * (pitch * pitch - 0.917 * dOut * dOut);
}

double nusseltShellKern(double Re, double Pr) {
    return 0.36 * std::pow(Re, 0.55) * std::cbrt(Pr);
}

double baffleCutFactor(double cut) {
    cut = std::min(std::max(cut, 0.10), 0.45);
    const double theta = 2.0 * std::acos(1.0 - 2.0 * cut);
    const double Fw = theta / (2.0 * kPi) - std::sin(theta) / (2.0 * kPi);
    const double Fc = 1.0 - 2.0 * Fw;
    return 0.55 + 0.72 * Fc;
}

double shellFrictionKern(double Re) {
    return std::exp(0.576 - 0.19 * std::log(Re));
}

double shellSidePressureDrop(double Re, double G, double rho, double Ds, double De, int nBaffles, int shellPasses) {
    const double f = shellFrictionKern(Re);
    return shellPasses * f * G * G * (nBaffles + 1) * Ds / (2.0 * rho * De);
}

double overallK(double alphaIn, double alphaOut, double dIn, double dOut, double lambdaWall,
                double foulIn, double foulOut) {
    const double rWall = dOut * std::log(dOut / dIn) / (2.0 * lambdaWall);
    return 1.0 / (1.0 / alphaOut + foulOut + rWall + foulIn * dOut / dIn + dOut / (dIn * alphaIn));
}

double shellDiameterForTubes(double nTubes, double dOut, double pitchRatio, int tubePasses) {
    const double CL = 0.87;  // треугольная разбивка 30°
    double CTP = 0.93;       // доля площади, занятая трубами
    if (tubePasses == 2) CTP = 0.90;
    else if (tubePasses >= 3) CTP = 0.85;
    return std::sqrt(nTubes * pitchRatio * pitchRatio * dOut * dOut * CL / (0.785 * CTP));
}

double standardShellDiameter(double dRequired) {
    // Внутренние диаметры кожухов, м (ряд по ГОСТ 15118/15120 с расширением)
    static const double kStd[] = {0.159, 0.273, 0.325, 0.400, 0.500, 0.600, 0.700, 0.800,
                                  0.900, 1.000, 1.200, 1.400, 1.600, 1.800, 2.000};
    for (double d : kStd)
        if (d >= dRequired - 1e-9) return d;
    return 0.0;
}

}  // namespace hx
