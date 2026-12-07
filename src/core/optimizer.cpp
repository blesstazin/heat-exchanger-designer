#include "optimizer.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <limits>
#include <random>
#include <unordered_map>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace hx {

namespace {
double wallTime() {
#ifdef _OPENMP
    return omp_get_wtime();
#else
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
#endif
}

// a лучше b? Сначала допустимость, затем значение цели, затем индекс (детерминизм).
bool better(const DesignResult& a, int ia, const DesignResult& b, int ib, Objective o) {
    if (a.feasible != b.feasible) return a.feasible;
    const double va = a.objectiveValue(o), vb = b.objectiveValue(o);
    if (va != vb) return va < vb;
    return ia < ib;
}

// Мера нарушения ограничений для недопустимых решений (для ГА)
double violation(const DesignResult& r, const DesignRequirements& req) {
    if (!r.converged || r.shellD <= 0.0 || r.areaActual <= 0.0) return 1e6;
    double v = 0.0;
    v += std::max(0.0, req.minAreaMargin - r.areaMargin);
    v += std::max(0.0, -r.dpTubeMargin);
    v += std::max(0.0, -r.dpShellMargin);
    if (r.ReShell < 2000.0) v += (2000.0 - r.ReShell) / 2000.0;
    if (r.c.tube.wall < r.wallRequired) v += 1.0;
    const double LD = r.c.length / r.shellD;
    if (LD < req.minLD) v += (req.minLD - LD) / req.minLD;
    if (LD > req.maxLD) v += (LD - req.maxLD) / req.maxLD;
    return v;
}
}  // namespace

int maxThreads() {
#ifdef _OPENMP
    return omp_get_num_procs();
#else
    return 1;
#endif
}

std::vector<std::pair<int, int>> GridSpec::passCombos(FlowScheme s) const {
    std::vector<std::pair<int, int>> out;
    if (s != FlowScheme::MultiPass) {
        out.push_back({1, 1});  // чистый противоток/прямоток: 1 ход по трубам и межтрубному
        return out;
    }
    for (int ns : shellPasses)
        for (int nt : tubePasses)
            if (nt >= 2 * ns && nt % (2 * ns) == 0) out.push_back({nt, ns});
    return out;
}

size_t GridSpec::size(FlowScheme s) const {
    return tubes.size() * passCombos(s).size() * lengths.size() * baffleRatios.size() * baffleCuts.size() *
           pitchRatios.size();
}

std::vector<Candidate> GridSpec::build(FlowScheme s) const {
    std::vector<Candidate> out;
    out.reserve(size(s));
    const auto combos = passCombos(s);
    for (const auto& t : tubes)
        for (const auto& pc : combos)
            for (double L : lengths)
                for (double br : baffleRatios)
                    for (double cut : baffleCuts)
                        for (double pr : pitchRatios) {
                            Candidate c;
                            c.tube = t;
                            c.tubePasses = pc.first;
                            c.shellPasses = pc.second;
                            c.length = L;
                            c.baffleRatio = br;
                            c.baffleCut = cut;
                            c.pitchRatio = pr;
                            out.push_back(c);
                        }
    return out;
}

int pickBest(const std::vector<DesignResult>& rs, Objective o) {
    int best = -1;
    for (int i = 0; i < static_cast<int>(rs.size()); ++i) {
        if (!rs[i].feasible) continue;
        if (best < 0 || better(rs[i], i, rs[best], best, o)) best = i;
    }
    return best;
}

std::vector<int> paretoFront(const std::vector<DesignResult>& rs) {
    std::vector<int> idx;
    for (int i = 0; i < static_cast<int>(rs.size()); ++i)
        if (rs[i].feasible) idx.push_back(i);
    std::sort(idx.begin(), idx.end(), [&](int a, int b) {
        if (rs[a].areaActual != rs[b].areaActual) return rs[a].areaActual < rs[b].areaActual;
        return rs[a].pumpingPower < rs[b].pumpingPower;
    });
    std::vector<int> front;
    double bestPower = std::numeric_limits<double>::infinity();
    for (int i : idx) {
        if (rs[i].pumpingPower < bestPower) {
            front.push_back(i);
            bestPower = rs[i].pumpingPower;
        }
    }
    return front;
}

// ============================================================================
// Полный перебор. Каждый поток целиком считает свой кандидат: итерационный цикл,
// теплоотдачу и гидравлику. Данные кандидатов независимы, общих записей нет,
// кроме слияния локальных лучших результатов в критической секции.
// ============================================================================
SearchResult bruteForceSearch(const DesignContext& ctx, const std::vector<Candidate>& cands, int threads,
                              std::atomic<int>* progress, std::atomic<bool>* cancel) {
    SearchResult res;
    const int n = static_cast<int>(cands.size());
    res.all.resize(n);
    res.threads = std::max(1, threads);
    const Objective obj = ctx.req->objective;

    int globalBest = -1;
    int feasible = 0;
    const double t0 = wallTime();

#pragma omp parallel num_threads(res.threads)
    {
        int localBest = -1;

#pragma omp for schedule(dynamic, 16) reduction(+ : feasible)
        for (int i = 0; i < n; ++i) {
            if (cancel && cancel->load(std::memory_order_relaxed)) continue;
            res.all[i] = evaluateCandidate(ctx, cands[i]);
            if (res.all[i].feasible) {
                ++feasible;
                if (localBest < 0 || better(res.all[i], i, res.all[localBest], localBest, obj)) localBest = i;
            }
            if (progress) progress->fetch_add(1, std::memory_order_relaxed);
        }

#pragma omp critical(hx_merge_best)
        {
            if (localBest >= 0 &&
                (globalBest < 0 || better(res.all[localBest], localBest, res.all[globalBest], globalBest, obj)))
                globalBest = localBest;
        }
    }

    res.seconds = wallTime() - t0;
    res.best = globalBest;
    res.feasibleCount = feasible;
    res.evaluations = n;
    res.pareto = paretoFront(res.all);
    return res;
}

// ============================================================================
// Генетический алгоритм на дискретной сетке.
// Хромосома — индексы по осям сетки. Селекция/скрещивание/мутация — последовательно
// (дёшево), оценка популяции — параллельно (#pragma omp parallel for).
// ============================================================================
SearchResult geneticSearch(const DesignContext& ctx, const GridSpec& grid, const GAOptions& opt, int threads,
                           std::atomic<int>* progress, std::atomic<bool>* cancel) {
    SearchResult res;
    res.threads = std::max(1, threads);
    const DesignRequirements& req = *ctx.req;
    const Objective obj = req.objective;
    const auto combos = grid.passCombos(req.scheme);

    const int dims[6] = {static_cast<int>(grid.tubes.size()),       static_cast<int>(combos.size()),
                         static_cast<int>(grid.lengths.size()),     static_cast<int>(grid.baffleRatios.size()),
                         static_cast<int>(grid.baffleCuts.size()),  static_cast<int>(grid.pitchRatios.size())};
    for (int d : dims)
        if (d == 0) return res;

    using Genome = std::array<int, 6>;
    auto key = [&](const Genome& g) {
        long long k = 0;
        for (int i = 0; i < 6; ++i) k = k * dims[i] + g[i];
        return k;
    };
    auto toCandidate = [&](const Genome& g) {
        Candidate c;
        c.tube = grid.tubes[g[0]];
        c.tubePasses = combos[g[1]].first;
        c.shellPasses = combos[g[1]].second;
        c.length = grid.lengths[g[2]];
        c.baffleRatio = grid.baffleRatios[g[3]];
        c.baffleCut = grid.baffleCuts[g[4]];
        c.pitchRatio = grid.pitchRatios[g[5]];
        return c;
    };

    std::mt19937 rng(opt.seed);
    auto randGene = [&](int d) { return std::uniform_int_distribution<int>(0, dims[d] - 1)(rng); };

    std::unordered_map<long long, int> cache;  // ключ генома -> индекс в res.all
    std::vector<Genome> pop(opt.population);
    for (auto& g : pop)
        for (int d = 0; d < 6; ++d) g[d] = randGene(d);

    const double t0 = wallTime();
    std::vector<int> popIdx(opt.population);

    for (int gen = 0; gen < opt.generations; ++gen) {
        if (cancel && cancel->load()) break;

        // 1) Отбираем ещё не рассчитанные геномы
        std::vector<Genome> todo;
        std::vector<long long> todoKeys;
        for (const auto& g : pop) {
            const long long k = key(g);
            if (cache.count(k) == 0 && std::find(todoKeys.begin(), todoKeys.end(), k) == todoKeys.end()) {
                todo.push_back(g);
                todoKeys.push_back(k);
            }
        }
        // 2) Параллельная оценка
        std::vector<DesignResult> evaluated(todo.size());
        const int m = static_cast<int>(todo.size());
#pragma omp parallel for schedule(dynamic, 1) num_threads(res.threads)
        for (int i = 0; i < m; ++i) {
            evaluated[i] = evaluateCandidate(ctx, toCandidate(todo[i]));
            if (progress) progress->fetch_add(1, std::memory_order_relaxed);
        }
        for (int i = 0; i < m; ++i) {
            cache[todoKeys[i]] = static_cast<int>(res.all.size());
            res.all.push_back(std::move(evaluated[i]));
        }
        for (int i = 0; i < opt.population; ++i) popIdx[i] = cache[key(pop[i])];

        // Сравнение особей: допустимые лучше; среди недопустимых — меньше нарушение
        auto fitterThan = [&](int a, int b) {
            const DesignResult& ra = res.all[a];
            const DesignResult& rb = res.all[b];
            if (ra.feasible && rb.feasible) return better(ra, a, rb, b, obj);
            if (ra.feasible != rb.feasible) return ra.feasible;
            return violation(ra, req) < violation(rb, req);
        };

        // Сортировка популяции по приспособленности
        std::vector<int> order(opt.population);
        for (int i = 0; i < opt.population; ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return fitterThan(popIdx[a], popIdx[b]); });
        const DesignResult& top = res.all[popIdx[order[0]]];
        res.gaHistory.push_back(top.feasible ? top.objectiveValue(obj) : -1.0);

        if (gen == opt.generations - 1) break;

        // 3) Новое поколение: элита + турнир + равномерное скрещивание + мутация
        std::vector<Genome> next;
        for (int e = 0; e < opt.elite && e < opt.population; ++e) next.push_back(pop[order[e]]);
        auto tournament = [&]() {
            int a = std::uniform_int_distribution<int>(0, opt.population - 1)(rng);
            int b = std::uniform_int_distribution<int>(0, opt.population - 1)(rng);
            return fitterThan(popIdx[a], popIdx[b]) ? a : b;
        };
        std::uniform_real_distribution<double> u01(0.0, 1.0);
        while (static_cast<int>(next.size()) < opt.population) {
            const Genome& p1 = pop[tournament()];
            const Genome& p2 = pop[tournament()];
            Genome child;
            for (int d = 0; d < 6; ++d) {
                child[d] = (u01(rng) < 0.5) ? p1[d] : p2[d];
                if (u01(rng) < opt.mutation) {
                    // мутация: шаг к соседнему значению или случайное значение
                    if (u01(rng) < 0.7 && dims[d] > 1) {
                        const int step = (u01(rng) < 0.5) ? -1 : 1;
                        child[d] = std::min(std::max(child[d] + step, 0), dims[d] - 1);
                    } else {
                        child[d] = randGene(d);
                    }
                }
            }
            next.push_back(child);
        }
        pop.swap(next);
    }

    res.seconds = wallTime() - t0;
    res.evaluations = static_cast<int>(res.all.size());
    res.best = pickBest(res.all, obj);
    for (const auto& r : res.all) res.feasibleCount += r.feasible ? 1 : 0;
    res.pareto = paretoFront(res.all);
    return res;
}

}  // namespace hx
