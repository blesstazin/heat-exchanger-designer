// Параллельный (OpenMP) подбор проектного варианта: полный перебор сетки и генетический алгоритм.
#pragma once

#include <atomic>
#include <vector>

#include "design.h"

namespace hx {

struct GridSpec {
    std::vector<TubeSize> tubes;
    std::vector<int> tubePasses{1, 2, 4, 6};
    std::vector<int> shellPasses{1, 2};
    std::vector<double> lengths{1.0, 1.5, 2.0, 3.0, 4.0, 6.0};
    std::vector<double> baffleRatios{0.2, 0.3, 0.4, 0.5, 0.6, 0.8, 1.0};
    std::vector<double> baffleCuts{0.20, 0.25, 0.30, 0.35};
    std::vector<double> pitchRatios{1.25, 1.33};

    // Допустимые сочетания ходов (трубы/межтрубное) для выбранной схемы
    std::vector<std::pair<int, int>> passCombos(FlowScheme s) const;
    std::vector<Candidate> build(FlowScheme s) const;
    size_t size(FlowScheme s) const;
};

struct SearchResult {
    std::vector<DesignResult> all;  // все рассчитанные варианты
    int best = -1;                  // индекс лучшего допустимого
    int feasibleCount = 0;
    int evaluations = 0;
    int threads = 1;
    double seconds = 0.0;
    std::vector<int> pareto;        // индексы Парето-оптимальных (площадь vs мощность на прокачку)
    std::vector<double> gaHistory;  // ГА: лучшее значение цели по поколениям
};

// Полный перебор: #pragma omp parallel for по всем кандидатам.
// progress — счётчик рассчитанных вариантов (для прогресс-бара), cancel — флаг отмены.
SearchResult bruteForceSearch(const DesignContext& ctx, const std::vector<Candidate>& cands, int threads,
                              std::atomic<int>* progress = nullptr, std::atomic<bool>* cancel = nullptr);

struct GAOptions {
    int population = 48;
    int generations = 40;
    double mutation = 0.15;
    int elite = 2;
    unsigned seed = 12345;
};

// Генетический алгоритм по той же дискретной сетке; популяция оценивается параллельно (OpenMP).
SearchResult geneticSearch(const DesignContext& ctx, const GridSpec& grid, const GAOptions& opt, int threads,
                           std::atomic<int>* progress = nullptr, std::atomic<bool>* cancel = nullptr);

// Индексы Парето-фронта среди допустимых решений: min площадь, min мощность на прокачку
std::vector<int> paretoFront(const std::vector<DesignResult>& rs);

// Индекс лучшего допустимого по критерию (−1, если нет)
int pickBest(const std::vector<DesignResult>& rs, Objective o);

int maxThreads();

}  // namespace hx
