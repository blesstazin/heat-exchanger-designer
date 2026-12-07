// Типовые исходные данные для тестов и бенчмарка.
#pragma once

#include "optimizer.h"
#include "test_data.h"

namespace hxcase {

// Охлаждение горячей воды оборотной водой: 10 кг/с, 90 → 50 °C; холодная 15 кг/с, 15 °C → (из баланса).
// Горячая вода — в межтрубном пространстве, оборотная — в трубах.
inline hx::DesignRequirements waterWater() {
    hx::DesignRequirements r;
    r.hot.fluidName = "Вода";
    r.hot.table = hxdata::kWater();
    r.hot.massFlow = 10.0;
    r.hot.tIn = 90.0;
    r.hot.tOut = 50.0;
    r.hot.dpAllow = 60e3;
    r.hot.fouling = 0.00017;

    r.cold.fluidName = "Вода";
    r.cold.table = hxdata::kWater();
    r.cold.massFlow = 15.0;
    r.cold.tIn = 15.0;
    r.cold.tOut = 0.0;  // рассчитывается из баланса
    r.cold.dpAllow = 60e3;
    r.cold.fouling = 0.00034;

    r.computeColdOutlet = true;
    r.scheme = hx::FlowScheme::MultiPass;
    r.tubeSide = hx::TubeSide::Cold;
    r.material = {"Сталь 20", 50.0, 147.0, 7850.0};
    r.minAreaMargin = 0.10;
    r.tolK = 1e-4;
    r.maxIter = 100;
    r.designPressure = 1.0;
    return r;
}

// Маслоохладитель: трансформаторное масло 6 кг/с, 80 → 45 °C (межтрубное), вода 20 → 30 °C (трубы).
inline hx::DesignRequirements oilCooler() {
    hx::DesignRequirements r;
    r.hot.fluidName = "Масло трансформаторное";
    r.hot.table = hxdata::kTransformerOil();
    r.hot.massFlow = 6.0;
    r.hot.tIn = 80.0;
    r.hot.tOut = 45.0;
    r.hot.dpAllow = 80e3;
    r.hot.fouling = 0.00017;

    r.cold.fluidName = "Вода";
    r.cold.table = hxdata::kWater();
    r.cold.massFlow = 8.6;
    r.cold.tIn = 20.0;
    r.cold.tOut = 30.0;
    r.cold.dpAllow = 50e3;
    r.cold.fouling = 0.00034;

    r.computeColdOutlet = false;
    r.scheme = hx::FlowScheme::MultiPass;
    r.tubeSide = hx::TubeSide::Cold;
    r.material = {"Сталь 20", 50.0, 147.0, 7850.0};
    return r;
}

inline hx::GridSpec defaultGrid() {
    hx::GridSpec g;
    g.tubes = {{"16x1.5", 0.016, 0.0015}, {"19x2", 0.019, 0.002}, {"20x2", 0.020, 0.002},
               {"25x2", 0.025, 0.002},    {"25x2.5", 0.025, 0.0025}, {"38x2", 0.038, 0.002}};
    return g;
}

// Плотная сетка для замеров ускорения (~ 100 тыс. вариантов)
inline hx::GridSpec denseGrid() {
    hx::GridSpec g = defaultGrid();
    g.lengths = {1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 4.5, 5.0, 6.0, 7.0, 9.0};
    g.baffleRatios = {0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0};
    g.baffleCuts = {0.15, 0.20, 0.25, 0.30, 0.35, 0.40};
    g.pitchRatios = {1.25, 1.30, 1.33, 1.40};
    return g;
}

}  // namespace hxcase
