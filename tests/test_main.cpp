// Модульные тесты ядра с известными аналитическими/справочными ответами.
// Запуск: ctest или ./hx_tests
#include <cmath>
#include <cstdio>
#include <string>

#include "correlations.h"
#include "optimizer.h"
#include "sample_case.h"

using namespace hx;

static int g_fail = 0, g_pass = 0;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (cond) ++g_pass;                                                          \
        else { ++g_fail; std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

#define CHECK_NEAR(a, b, relTol)                                                              \
    do {                                                                                      \
        const double _a = (a), _b = (b);                                                      \
        const double _e = std::fabs(_a - _b) / std::max(std::fabs(_b), 1e-300);               \
        if (_e <= (relTol)) ++g_pass;                                                         \
        else { ++g_fail; std::printf("  FAIL %s:%d: %s = %.8g, ожидалось %.8g (отн. ошибка %.2e)\n", \
                                     __FILE__, __LINE__, #a, _a, _b, _e); }                  \
    } while (0)

#define TEST(name) static void name()
#define RUN(name) do { std::printf("[ RUN ] %s\n", #name); name(); } while (0)

// ---------------------------------------------------------------------------
// Среднелогарифмический напор: dT1 = 80, dT2 = 60 → 20 / ln(4/3) = 69.5212 К
TEST(lmtd_analytic) {
    CHECK_NEAR(logMeanDT(80.0, 60.0), 69.52118993564416, 1e-12);
    CHECK_NEAR(logMeanDT(60.0, 80.0), 69.52118993564416, 1e-12);  // симметрия
    CHECK_NEAR(logMeanDT(50.0, 50.0), 50.0, 1e-12);                // предел dT1 → dT2
    CHECK_NEAR(logMeanDT(50.0, 50.0 + 1e-7), 50.0, 1e-8);
    CHECK(std::isnan(logMeanDT(-1.0, 10.0)));                       // пересечение температур
}

// ---------------------------------------------------------------------------
// Поправка F сверяется с независимым аналитическим решением ε–NTU
// для аппарата 1–2 (и N корпусов): Q = K·A·F·Δtлог ⇒ F = ε·ΔTmax·Cmin / (NTU·Cmin·Δtлог)
static double epsShell12(double NTU, double Cr) {
    const double S = std::sqrt(1.0 + Cr * Cr);
    const double e = std::exp(-NTU * S);
    return 2.0 / (1.0 + Cr + S * (1.0 + e) / (1.0 - e));
}
static double epsNShells(double NTU, double Cr, int N) {
    const double e1 = epsShell12(NTU / N, Cr);
    if (std::fabs(Cr - 1.0) < 1e-12) return N * e1 / (1.0 + (N - 1) * e1);
    const double x = std::pow((1.0 - e1 * Cr) / (1.0 - e1), N);
    return (x - 1.0) / (x - Cr);
}
TEST(correction_factor_vs_eps_ntu) {
    const double cases[][2] = {{0.5, 0.3}, {1.0, 0.5}, {1.5, 0.8}, {0.8, 1.0}, {2.0, 0.25}, {1.2, 0.6}};
    for (int N = 1; N <= 2; ++N) {
        for (auto& cs : cases) {
            const double NTU = cs[0], Cr = cs[1];
            const double eps = epsNShells(NTU, Cr, N);
            // Cmin = горячий поток, ΔTmax = 1
            const double dTh = eps, dTc = Cr * eps;
            const double R = dTh / dTc, P = dTc;  // R = 1/Cr, P = Cr·ε
            const double lm = logMeanDT(1.0 - dTc, 1.0 - dTh);
            const double Fexact = eps / (NTU * lm);
            CHECK_NEAR(correctionF(R, P, N), Fexact, 1e-9);
        }
    }
    // Непрерывность при R → 1
    CHECK_NEAR(correctionF(1.0, 0.4, 1), correctionF(1.0 + 2e-6, 0.4, 1), 1e-4);
    // Пересечение температур — схема нереализуема
    CHECK(std::isnan(correctionF(1.0, 0.7, 1)));
    // Противоток в пределе малого P: F → 1
    CHECK_NEAR(correctionF(1.0, 1e-4, 1), 1.0, 1e-3);
}

// ---------------------------------------------------------------------------
// Критериальные уравнения
TEST(nusselt_tube) {
    // Диттус–Болтер, Re = 5·10^4, Pr = 7, нагрев: 0.023·Re^0.8·Pr^0.4 = 287.70
    CHECK_NEAR(nusseltTube(5e4, 7.0, 0.02, 3.0, true), 287.70211562119715, 1e-9);
    // охлаждение: показатель 0.3
    CHECK_NEAR(nusseltTube(5e4, 7.0, 0.02, 3.0, false), 0.023 * std::pow(5e4, 0.8) * std::pow(7.0, 0.3), 1e-12);
    // Ламинарный стабилизированный теплообмен в длинной трубе: Nu = 3.66
    CHECK_NEAR(nusseltTube(500.0, 0.7, 0.01, 100.0, true), 3.66, 1e-12);
    // Непрерывность Nu(Re) на границах режимов (иначе итерации по K зацикливаются)
    for (double ReB : {2300.0, 3000.0, 8000.0, 12000.0}) {
        const double lo = nusseltTube(ReB * (1 - 1e-9), 5.0, 0.02, 3.0, true);
        const double hi = nusseltTube(ReB * (1 + 1e-9), 5.0, 0.02, 3.0, true);
        CHECK_NEAR(lo, hi, 1e-6);
    }
    // В переходной области — Гнилинский: при Re = 5000, Pr = 5 сверяем с формулой напрямую
    {
        const double f = std::pow(0.790 * std::log(5000.0) - 1.64, -2.0);
        const double nu = (f / 8) * 4000.0 * 5.0 / (1 + 12.7 * std::sqrt(f / 8) * (std::pow(5.0, 2.0 / 3) - 1));
        CHECK_NEAR(nusseltTube(5000.0, 5.0, 0.02, 3.0, true), nu, 1e-12);
    }
}

TEST(friction) {
    CHECK_NEAR(darcyFriction(1000.0), 0.064, 1e-12);  // Хаген–Пуазейль 64/Re
    // Гладкая труба, Re = 10^5: Филоненко 0.01797; Блазиус 0.3164/Re^0.25 = 0.01779 (расхождение < 2%)
    CHECK_NEAR(darcyFriction(1e5), 1.0 / std::pow(1.82 * 5.0 - 1.64, 2), 1e-12);
    CHECK_NEAR(darcyFriction(1e5), 0.3164 / std::pow(1e5, 0.25), 0.02);
    // Ламинарный перепад: ΔP = 32·μ·L·w/d² (+ местные потери на поворот 4·ρw²/2)
    const double rho = 1000, mu = 1e-3, d = 0.01, w = 0.1, L = 2.0;
    const double Re = rho * w * d / mu;  // 1000
    const double dp = tubeSidePressureDrop(Re, rho, w, L, d, 1);
    CHECK_NEAR(dp, 32.0 * mu * L * w / (d * d) + 4.0 * rho * w * w / 2.0, 1e-12);
}

TEST(kern_geometry) {
    // Sinnott (Coulson & Richardson Vol. 6), пример 12.2: трубы 20 мм, шаг 25 мм ⇒ de = 14.2 мм
    CHECK_NEAR(kernEquivalentDiameter(0.020, 0.025), 0.0142, 0.001);
    // Срез 25% — область калибровки Керна, поправка ≈ 1
    CHECK_NEAR(baffleCutFactor(0.25), 1.0, 0.02);
    CHECK(baffleCutFactor(0.40) < baffleCutFactor(0.20));
    // Обратная формула числа труб: Nt = 0.785·(CTP/CL)·Ds²/(PR²·do²)
    const double Ds = shellDiameterForTubes(300, 0.025, 1.25, 2);
    CHECK_NEAR(0.785 * (0.90 / 0.87) * Ds * Ds / (1.25 * 1.25 * 0.025 * 0.025), 300.0, 1e-12);
    CHECK_NEAR(standardShellDiameter(0.55), 0.6, 1e-12);
    CHECK(standardShellDiameter(2.5) == 0.0);
}

TEST(overall_k) {
    // Тонкая стенка большого диаметра → плоская стенка:
    // α1 = 1000, α2 = 5000, δ = 2 мм, λ = 50 ⇒ 1/K = 0.001 + 0.00004 + 0.0002 ⇒ K = 806.45
    const double K = overallK(5000.0, 1000.0, 9.996, 10.0, 50.0, 0.0, 0.0);
    CHECK_NEAR(K, 1.0 / (0.001 + 0.002 / 50.0 + 0.0002), 5e-4);
    // Загрязнения складываются как последовательные сопротивления
    const double K2 = overallK(5000.0, 1000.0, 9.996, 10.0, 50.0, 0.0002, 0.0003);
    CHECK_NEAR(1.0 / K2 - 1.0 / K, 0.0003 + 0.0002 * 10.0 / 9.996, 1e-9);
}

TEST(property_interpolation) {
    const PropertyTable w = hxdata::kWater();
    CHECK_NEAR(w.at(30.0).rho, 0.5 * (998.2 + 992.2), 1e-12);
    CHECK_NEAR(w.at(30.0).mu, 0.797e-3, 0.02);  // справочное значение 0.797 мПа·с
    CHECK_NEAR(w.at(20.0).cp, 4182.0, 1e-12);
    CHECK_NEAR(w.at(20.0).Pr(), 7.0, 0.01);     // Pr воды при 20 °C ≈ 7.0
    CHECK(w.covers(150.0) && !w.covers(250.0));
}

// ---------------------------------------------------------------------------
// Тепловой баланс и проверки физической состоятельности
TEST(duty_and_balance) {
    DesignRequirements r = hxcase::waterWater();
    ThermalDuty d = computeDuty(r);
    CHECK(d.ok);
    // Q = G·cp·Δt, cp(70 °C) = (4185+4197)/2
    CHECK_NEAR(d.Q, 10.0 * 4191.0 * 40.0, 1e-9);
    CHECK_NEAR(d.Qcold, d.Q, 1e-6);  // t2'' рассчитана из баланса
    CHECK(d.tColdOut > 25.0 && d.tColdOut < 45.0);
    CHECK(d.fBest >= 0.75 && d.minShellPasses == 1);
}

TEST(physical_consistency) {
    {   // холодный поток «нагревается» выше горячего
        DesignRequirements r = hxcase::waterWater();
        r.computeColdOutlet = false;
        r.cold.tOut = 95.0;
        ThermalDuty d = computeDuty(r);
        CHECK(!d.ok);
    }
    {   // холодный вход горячее горячего входа
        DesignRequirements r = hxcase::waterWater();
        r.cold.tIn = 95.0;
        CHECK(!computeDuty(r).ok);
    }
    {   // горячий поток «нагревается»
        DesignRequirements r = hxcase::waterWater();
        r.hot.tOut = 95.0;
        CHECK(!computeDuty(r).ok);
    }
    {   // несходящийся тепловой баланс (> 5%)
        DesignRequirements r = hxcase::oilCooler();
        r.cold.massFlow = 20.0;
        CHECK(!computeDuty(r).ok);
    }
    {   // прямоток при t1'' < t2'' невозможен
        DesignRequirements r = hxcase::waterWater();
        r.computeColdOutlet = false;
        r.cold.massFlow = 6.0;
        r.cold.tOut = 15.0 + 10.0 * 4191.0 * 40.0 / (6.0 * 4182.0);  // ≈ 81.8 °C > 50 °C
        r.scheme = FlowScheme::Parallel;
        CHECK(!computeDuty(r).ok);
        r.scheme = FlowScheme::Counter;
        CHECK(computeDuty(r).ok);
    }
}

// ---------------------------------------------------------------------------
// Итерационный проектный расчёт одного варианта
TEST(single_design_converges) {
    DesignRequirements r = hxcase::waterWater();
    ThermalDuty d = computeDuty(r);
    DesignContext ctx = DesignContext::make(r, d);
    Candidate c;
    c.tube = {"25x2", 0.025, 0.002};
    c.tubePasses = 2;
    c.shellPasses = 1;
    c.length = 4.0;
    c.baffleRatio = 0.4;
    DesignResult res = evaluateCandidate(ctx, c);
    CHECK(res.converged);
    CHECK(res.residual < r.tolK);
    CHECK(res.iterations > 1 && res.iterations < 50);
    // невязка убывает (сжимающее отображение)
    for (size_t i = 2; i < res.residualHistory.size(); ++i)
        CHECK(res.residualHistory[i] < res.residualHistory[i - 1] * 1.0001);
    // согласованность: K·Aфакт·F·Δtлог ≥ Q·(1 + запас)
    CHECK(res.K * res.areaActual * res.dTm >= d.Q * (1.0 + r.minAreaMargin) * (1.0 - 1e-9));
    CHECK_NEAR(res.areaActual, res.nTubes * kPi * 0.025 * 4.0, 1e-12);
    CHECK(res.nTubes % 2 == 0);
    std::printf("        n=%d D=%.3f K=%.1f A=%.2f запас=%.1f%% ΔPт=%.1f кПа ΔPм=%.1f кПа, итераций %d\n",
                res.nTubes, res.shellD, res.K, res.areaActual, 100 * res.areaMargin, res.dpTube / 1e3,
                res.dpShell / 1e3, res.iterations);
}

// ---------------------------------------------------------------------------
// Параллельный перебор даёт тот же результат, что и последовательный
TEST(parallel_equals_serial) {
    DesignRequirements r = hxcase::waterWater();
    ThermalDuty d = computeDuty(r);
    DesignContext ctx = DesignContext::make(r, d);
    const auto cands = hxcase::defaultGrid().build(r.scheme);
    SearchResult s1 = bruteForceSearch(ctx, cands, 1);
    SearchResult s4 = bruteForceSearch(ctx, cands, 4);
    CHECK(s1.best >= 0);
    CHECK(s1.best == s4.best);
    CHECK(s1.feasibleCount == s4.feasibleCount);
    bool same = s1.all.size() == s4.all.size();
    for (size_t i = 0; same && i < s1.all.size(); ++i)
        same = s1.all[i].areaActual == s4.all[i].areaActual && s1.all[i].feasible == s4.all[i].feasible;
    CHECK(same);
    std::printf("        вариантов %zu, допустимых %d, лучший: %s, A=%.2f м2\n", cands.size(), s1.feasibleCount,
                s1.all[s1.best].geometryString().c_str(), s1.all[s1.best].areaActual);

    // Парето-фронт: ни одна точка фронта не доминируется другой допустимой точкой
    bool ok = !s1.pareto.empty();
    for (int i : s1.pareto)
        for (size_t j = 0; ok && j < s1.all.size(); ++j) {
            const auto& a = s1.all[i];
            const auto& b = s1.all[j];
            if (!b.feasible) continue;
            if (b.areaActual <= a.areaActual && b.pumpingPower <= a.pumpingPower &&
                (b.areaActual < a.areaActual || b.pumpingPower < a.pumpingPower))
                ok = false;
        }
    CHECK(ok);

    // ГА находит допустимое решение, близкое к глобальному оптимуму, за меньшее число расчётов
    GAOptions ga;
    SearchResult g = geneticSearch(ctx, hxcase::defaultGrid(), ga, 4);
    CHECK(g.best >= 0);
    if (g.best >= 0) {
        const double gap = g.all[g.best].areaActual / s1.all[s1.best].areaActual - 1.0;
        std::printf("        ГА: %d расчётов, A=%.2f м2 (отклонение от перебора %.1f%%)\n", g.evaluations,
                    g.all[g.best].areaActual, 100 * gap);
        CHECK(gap >= -1e-12);  // ГА не может найти лучше полного перебора
        CHECK(g.evaluations < static_cast<int>(cands.size()));
    }
}

TEST(oil_cooler_case) {
    DesignRequirements r = hxcase::oilCooler();
    ThermalDuty d = computeDuty(r);
    CHECK(d.ok);
    DesignContext ctx = DesignContext::make(r, d);
    SearchResult s = bruteForceSearch(ctx, hxcase::defaultGrid().build(r.scheme), 2);
    CHECK(s.best >= 0);
    if (s.best >= 0) {
        const auto& b = s.all[s.best];
        CHECK(b.dpTube <= r.cold.dpAllow && b.dpShell <= r.hot.dpAllow);
        std::printf("        Q=%.1f кВт, лучший: %s, K=%.0f, A=%.2f м2\n", d.Q / 1e3, b.geometryString().c_str(),
                    b.K, b.areaActual);
    }
}

int main() {
    RUN(lmtd_analytic);
    RUN(correction_factor_vs_eps_ntu);
    RUN(nusselt_tube);
    RUN(friction);
    RUN(kern_geometry);
    RUN(overall_k);
    RUN(property_interpolation);
    RUN(duty_and_balance);
    RUN(physical_consistency);
    RUN(single_design_converges);
    RUN(parallel_equals_serial);
    RUN(oil_cooler_case);
    std::printf("\nПроверок пройдено: %d, провалено: %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
