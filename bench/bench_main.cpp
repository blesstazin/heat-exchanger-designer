// Консольный замер ускорения OpenMP и сходимости итерационного расчёта.
// Использование: hx_bench [макс_потоков] [повторов]
// Вывод — таблицы в формате Markdown (вставляются в docs/REPORT.md).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "optimizer.h"
#include "sample_case.h"

#ifdef _OPENMP
#include <omp.h>
#endif

using namespace hx;

int main(int argc, char** argv) {
    const int hw = maxThreads();
    const int maxT = argc > 1 ? std::atoi(argv[1]) : std::max(hw, 4);
    const int reps = argc > 2 ? std::atoi(argv[2]) : 3;

    DesignRequirements req = hxcase::waterWater();
    ThermalDuty duty = computeDuty(req);
    DesignContext ctx = DesignContext::make(req, duty);
    const auto cands = hxcase::denseGrid().build(req.scheme);

    std::printf("## Ускорение OpenMP (полный перебор)\n\n");
    std::printf("Логических ядер: %d; вариантов в сетке: %zu; повторов: %d (берётся минимальное время)\n\n", hw,
                cands.size(), reps);
    std::printf("| Потоков | Время, с | Ускорение | Эффективность |\n|---:|---:|---:|---:|\n");

    std::vector<int> threadList;
    for (int t = 1; t <= maxT; t *= 2) threadList.push_back(t);
    if (threadList.back() != maxT) threadList.push_back(maxT);

    double t1 = 0.0;
    int bestRef = -2;
    for (int t : threadList) {
        double best = 1e30;
        for (int r = 0; r < reps; ++r) {
            SearchResult s = bruteForceSearch(ctx, cands, t);
            best = std::min(best, s.seconds);
            if (bestRef == -2) bestRef = s.best;
            if (s.best != bestRef) std::printf("ВНИМАНИЕ: результат зависит от числа потоков!\n");
        }
        if (t == 1) t1 = best;
        std::printf("| %d | %.3f | %.2f | %.0f%% |\n", t, best, t1 / best, 100.0 * t1 / best / t);
    }

    // --- Сходимость для лучшего варианта ---
    SearchResult s = bruteForceSearch(ctx, cands, hw);
    const DesignResult& b = s.all[s.best];
    std::printf("\n## Сходимость итерационного расчёта (лучший вариант)\n\n");
    std::printf("Вариант: %s\n\n", b.geometryString().c_str());
    std::printf("| Итерация | Невязка (K_new − K)/K_new |\n|---:|---:|\n");
    for (size_t i = 0; i < b.residualHistory.size(); ++i)
        std::printf("| %zu | %.3e |\n", i + 1, b.residualHistory[i]);

    // Статистика числа итераций по всем сошедшимся вариантам
    int minIt = 1 << 30, maxIt = 0, conv = 0;
    double sumIt = 0;
    for (const auto& r : s.all)
        if (r.converged) {
            ++conv;
            minIt = std::min(minIt, r.iterations);
            maxIt = std::max(maxIt, r.iterations);
            sumIt += r.iterations;
        }
    std::printf("\nСошлось %d из %zu вариантов; итераций: мин %d, среднее %.1f, макс %d (допуск %.0e)\n", conv,
                s.all.size(), minIt, sumIt / std::max(conv, 1), maxIt, req.tolK);

    // --- Влияние допуска на число итераций и результат ---
    std::printf("\n## Влияние допуска по K (лучший вариант при tol = 1e-4)\n\n");
    std::printf("| Допуск | Итераций | K, Вт/(м2·К) | Площадь факт., м2 | Запас, %% |\n|---:|---:|---:|---:|---:|\n");
    for (double tol : {1e-2, 1e-3, 1e-4, 1e-6, 1e-8}) {
        DesignRequirements r2 = req;
        r2.tolK = tol;
        DesignContext c2 = DesignContext::make(r2, duty);
        DesignResult x = evaluateCandidate(c2, b.c);
        std::printf("| %.0e | %d | %.2f | %.3f | %.2f |\n", tol, x.iterations, x.K, x.areaActual,
                    100 * x.areaMargin);
    }

    // --- Сравнение методов ---
    GAOptions ga;
    SearchResult g = geneticSearch(ctx, hxcase::denseGrid(), ga, hw);
    std::printf("\n## Сравнение методов подбора\n\n| Метод | Расчётов | Время, с | Лучшая площадь, м2 |\n|---|---:|---:|---:|\n");
    std::printf("| Полный перебор | %d | %.3f | %.2f |\n", s.evaluations, s.seconds, b.areaActual);
    if (g.best >= 0)
        std::printf("| Генетический алгоритм | %d | %.3f | %.2f |\n", g.evaluations, g.seconds,
                    g.all[g.best].areaActual);
    std::printf("\nПарето-фронт (площадь vs мощность на прокачку): %zu точек\n", s.pareto.size());
    return 0;
}
