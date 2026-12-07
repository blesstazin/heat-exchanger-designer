// Итерационный проектный расчёт одного варианта геометрии.
#pragma once

#include <string>
#include <vector>

#include "properties.h"
#include "thermal.h"

namespace hx {

// Кандидат — точка сетки проектных переменных
struct Candidate {
    TubeSize tube;
    int tubePasses = 2;
    int shellPasses = 1;
    double length = 3.0;       // длина труб, м
    double baffleRatio = 0.4;  // шаг перегородок / D кожуха
    double baffleCut = 0.25;   // срез перегородки, доля D
    double pitchRatio = 1.25;  // шаг труб / d наружный
};

struct DesignResult {
    Candidate c;
    bool converged = false;
    bool feasible = false;
    std::string failReason;

    int iterations = 0;
    double residual = 0.0;               // итоговая относительная невязка по K
    std::vector<double> residualHistory; // невязка на каждой итерации

    // Геометрия
    int nTubes = 0;
    double shellD = 0.0;          // стандартный внутренний диаметр кожуха, м
    double bundleD = 0.0;         // требуемый диаметр по пучку, м
    double baffleSpacing = 0.0;   // м
    int nBaffles = 0;
    double pitch = 0.0;           // м

    // Гидродинамика и теплообмен
    double wTube = 0.0, wShell = 0.0;        // скорости, м/с
    double ReTube = 0.0, ReShell = 0.0;
    double PrTube = 0.0, PrShell = 0.0;
    double NuTube = 0.0, NuShell = 0.0;
    double alphaTube = 0.0, alphaShell = 0.0;  // Вт/(м2·К)
    double K = 0.0;                            // по наружной поверхности, Вт/(м2·К)
    double F = 1.0;                            // поправка на схему
    double dTm = 0.0;                          // средняя движущая сила с поправкой, К
    double areaRequired = 0.0, areaActual = 0.0, areaMargin = 0.0;  // м2, м2, доля

    // Гидравлика
    double dpTube = 0.0, dpShell = 0.0;                // Па
    double dpTubeMargin = 0.0, dpShellMargin = 0.0;    // 1 − ΔP/ΔPдоп
    double pumpingPower = 0.0;                         // Вт
    double tubeMass = 0.0;                             // кг
    double wallRequired = 0.0;                         // требуемая толщина стенки трубы, м

    double objectiveValue(Objective o) const;
    std::string geometryString() const;
};

// Готовые к расчёту данные, не зависящие от кандидата (считаются один раз до перебора)
struct DesignContext {
    const DesignRequirements* req = nullptr;
    ThermalDuty duty;
    FluidProps tubeFluid, shellFluid;
    double mTube = 0.0, mShell = 0.0;
    double foulTube = 0.0, foulShell = 0.0;
    double dpAllowTube = 0.0, dpAllowShell = 0.0;
    bool tubeFluidHeated = true;

    static DesignContext make(const DesignRequirements& req, const ThermalDuty& duty);
};

// Полный проектный расчёт одного варианта (потокобезопасен: читает только const-данные)
DesignResult evaluateCandidate(const DesignContext& ctx, const Candidate& c);

}  // namespace hx
