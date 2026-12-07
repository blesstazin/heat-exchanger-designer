// Тепловая нагрузка, средняя движущая сила, поправка на схему течения,
// проверка физической состоятельности исходных данных.
#pragma once

#include <string>
#include <vector>

#include "properties.h"

namespace hx {

enum class FlowScheme { Counter = 0, Parallel = 1, MultiPass = 2 };
enum class TubeSide { Hot = 0, Cold = 1 };          // какой поток идёт в трубах
enum class Objective { Area = 0, TubeMass = 1, PumpingPower = 2 };

struct StreamSpec {
    std::string fluidName;   // имя среды из БД или "Вручную"
    bool manual = false;     // свойства введены вручную (постоянные)
    FluidProps manualProps;  // используются, если manual == true
    PropertyTable table;     // используется, если manual == false

    double massFlow = 1.0;   // кг/с
    double tIn = 20.0;       // °C
    double tOut = 40.0;      // °C
    double dpAllow = 50e3;   // допустимые потери давления, Па
    std::string foulingName;
    double fouling = 0.0;    // термическое сопротивление загрязнений, м2*К/Вт

    double tMean() const { return 0.5 * (tIn + tOut); }
    FluidProps propsAt(double T) const { return manual ? manualProps : table.at(T); }
    FluidProps propsMean() const { return propsAt(tMean()); }
};

struct DesignRequirements {
    StreamSpec hot;
    StreamSpec cold;
    FlowScheme scheme = FlowScheme::MultiPass;
    TubeSide tubeSide = TubeSide::Cold;
    Material material;
    bool computeColdOutlet = false;  // рассчитать t2'' из теплового баланса
    double minAreaMargin = 0.10;     // требуемый запас по площади (доля)
    double tolK = 1e-4;              // допуск по относительной невязке K
    int maxIter = 100;
    double designPressure = 1.0;     // расчётное давление, МПа (для проверки стенки трубы)
    double corrosionAllowance = 0.0005;  // прибавка на коррозию, м
    double minLD = 3.0, maxLD = 15.0;    // допустимое отношение L/Dкожуха
    Objective objective = Objective::Area;
};

struct ThermalDuty {
    bool ok = false;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;

    double Q = 0.0;         // тепловая нагрузка (по горячему потоку), Вт
    double Qcold = 0.0;     // по холодному потоку, Вт
    double imbalance = 0.0; // относительный дисбаланс |Qh-Qc|/Qh
    double tColdOut = 0.0;  // фактически используемая t2''
    double dTbig = 0.0, dTsmall = 0.0;
    double lmtd = 0.0;      // среднелогарифмический напор для выбранной базовой схемы, К
    double R = 0.0, P = 0.0;  // параметры для поправки F
    double fBest = 1.0;       // лучшая достижимая F для многоходовой схемы
    int minShellPasses = 1;   // минимальное число ходов в межтрубном, при котором F >= 0.75
    FluidProps hotProps, coldProps;  // свойства при средних температурах
};

// Среднелогарифмическая разность температур (с корректной обработкой dT1 ≈ dT2)
double logMeanDT(double dT1, double dT2);

// Поправочный коэффициент F для кожухотрубного аппарата с nShell ходами
// в межтрубном пространстве и 2*nShell*k ходами в трубах.
// Возвращает NaN, если схема физически нереализуема (пересечение температур).
double correctionF(double R, double P, int nShell);

// Расчёт тепловой нагрузки и движущей силы + проверки физической состоятельности
ThermalDuty computeDuty(const DesignRequirements& req);

const char* schemeName(FlowScheme s);

}  // namespace hx
