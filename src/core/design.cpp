#include "design.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "correlations.h"

namespace hx {

double DesignResult::objectiveValue(Objective o) const {
    switch (o) {
        case Objective::Area: return areaActual;
        case Objective::TubeMass: return tubeMass;
        case Objective::PumpingPower: return pumpingPower;
    }
    return areaActual;
}

std::string DesignResult::geometryString() const {
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(2);
    s << c.tube.label << " мм, n=" << nTubes << ", ходы " << c.tubePasses << "/" << c.shellPasses
      << ", L=" << c.length << " м, D=" << shellD << " м, B=" << baffleSpacing << " м, срез "
      << static_cast<int>(std::lround(c.baffleCut * 100)) << "%, t/d=" << c.pitchRatio;
    return s.str();
}

DesignContext DesignContext::make(const DesignRequirements& req, const ThermalDuty& duty) {
    DesignContext ctx;
    ctx.req = &req;
    ctx.duty = duty;
    const bool hotInTubes = req.tubeSide == TubeSide::Hot;
    const StreamSpec& t = hotInTubes ? req.hot : req.cold;
    const StreamSpec& s = hotInTubes ? req.cold : req.hot;
    ctx.tubeFluid = hotInTubes ? duty.hotProps : duty.coldProps;
    ctx.shellFluid = hotInTubes ? duty.coldProps : duty.hotProps;
    ctx.mTube = t.massFlow;
    ctx.mShell = s.massFlow;
    ctx.foulTube = t.fouling;
    ctx.foulShell = s.fouling;
    ctx.dpAllowTube = t.dpAllow;
    ctx.dpAllowShell = s.dpAllow;
    ctx.tubeFluidHeated = !hotInTubes;
    return ctx;
}

namespace {

// Теплоотдача и K для заданной (возможно, дробной на этапе итераций) геометрии.
// Возвращает K по наружной поверхности труб.
double heatTransfer(const DesignContext& ctx, const Candidate& c, double nTubes, double Ds, DesignResult& r) {
    const FluidProps& ft = ctx.tubeFluid;
    const FluidProps& fs = ctx.shellFluid;
    const double dO = c.tube.dOut;
    const double dI = c.tube.dIn();

    // Трубное пространство
    const double tubesPerPass = nTubes / c.tubePasses;
    const double areaTube = tubesPerPass * kPi * dI * dI / 4.0;
    r.wTube = ctx.mTube / (ft.rho * areaTube);
    r.ReTube = ft.rho * r.wTube * dI / ft.mu;
    r.PrTube = ft.Pr();
    r.NuTube = nusseltTube(r.ReTube, r.PrTube, dI, c.length, ctx.tubeFluidHeated);
    r.alphaTube = r.NuTube * ft.lambda / dI;

    // Межтрубное пространство (Керн + поправка на срез перегородки)
    r.pitch = c.pitchRatio * dO;
    r.baffleSpacing = c.baffleRatio * Ds;
    const double areaShell = (r.pitch - dO) * Ds * r.baffleSpacing / r.pitch / c.shellPasses;
    const double G = ctx.mShell / areaShell;
    const double De = kernEquivalentDiameter(dO, r.pitch);
    r.wShell = G / fs.rho;
    r.ReShell = G * De / fs.mu;
    r.PrShell = fs.Pr();
    r.NuShell = nusseltShellKern(r.ReShell, r.PrShell);
    r.alphaShell = r.NuShell * fs.lambda / De * baffleCutFactor(c.baffleCut);

    // Термические сопротивления стенки и загрязнений (приведены к наружной поверхности)
    return overallK(r.alphaTube, r.alphaShell, dI, dO, ctx.req->material.lambda, ctx.foulTube, ctx.foulShell);
}

void addFail(DesignResult& r, const std::string& why) {
    if (!r.failReason.empty()) r.failReason += "; ";
    r.failReason += why;
}

}  // namespace

DesignResult evaluateCandidate(const DesignContext& ctx, const Candidate& c) {
    const DesignRequirements& req = *ctx.req;
    DesignResult r;
    r.c = c;

    const double dO = c.tube.dOut;
    const double dI = c.tube.dIn();
    if (!(dI > 0.0) || !(c.length > 0.0) || c.tubePasses < 1 || c.shellPasses < 1) {
        addFail(r, "некорректная геометрия");
        return r;
    }

    // Поправка на схему течения
    r.F = 1.0;
    if (req.scheme == FlowScheme::MultiPass) r.F = correctionF(ctx.duty.R, ctx.duty.P, c.shellPasses);
    if (!(r.F >= 0.75)) {
        addFail(r, "F < 0.75 при " + std::to_string(c.shellPasses) + " ходе(ах) в межтрубном");
        return r;
    }
    r.dTm = r.F * ctx.duty.lmtd;
    const double Q = ctx.duty.Q;
    const double areaPerTube = kPi * dO * c.length;

    // --- Итерационный цикл по K (геометрия непрерывна, чтобы невязка сходилась гладко) ---
    double K = 300.0;  // начальное приближение
    double nTubesCont = c.tubePasses;
    // Границы корня g(K) = K_new(K) − K: lo — где g > 0, hi — где g < 0
    double lo = 0.0, hi = 0.0;
    const int kSimpleIters = 15;  // после стольких итераций без сходимости — бисекция
    r.residualHistory.reserve(32);
    for (int it = 1; it <= req.maxIter; ++it) {
        // K → требуемая площадь → число труб и D кожуха → скорости → α1, α2 → K_new
        const double aReq = Q / (K * r.dTm);
        nTubesCont = std::max(aReq * (1.0 + req.minAreaMargin) / areaPerTube, double(c.tubePasses));
        const double Ds = shellDiameterForTubes(nTubesCont, dO, c.pitchRatio, c.tubePasses);
        const double Knew = heatTransfer(ctx, c, nTubesCont, Ds, r);
        const double g = Knew - K;
        r.residual = std::fabs(g) / Knew;
        r.residualHistory.push_back(r.residual);
        r.iterations = it;
        if (r.residual < req.tolK) {
            K = Knew;
            r.converged = true;
            break;
        }
        if (g > 0.0) lo = (lo == 0.0) ? K : std::max(lo, K);
        else hi = (hi == 0.0) ? K : std::min(hi, K);

        if (it < kSimpleIters) {
            K = Knew;  // простая итерация (сжимающее отображение в обычном случае)
        } else if (lo == 0.0 || hi == 0.0 || lo >= hi) {
            // Медленное одностороннее приближение — увеличенный шаг, чтобы найти вилку корня
            K = std::min(std::max(K + 4.0 * g, 0.5 * K), 2.0 * K);
        } else {
            // Нет сжатия (обычно около перехода ламинарный/турбулентный режим в трубах) —
            // защищённая бисекция в логарифмическом масштабе по найденной вилке [lo, hi]
            K = std::sqrt(lo * hi);
        }
    }
    if (!r.converged) {
        addFail(r, "итерации по K не сошлись");
        return r;
    }

    // --- Переход к целым числам труб и стандартному кожуху, проверка запаса ---
    int n = static_cast<int>(std::ceil(nTubesCont / c.tubePasses - 1e-9)) * c.tubePasses;
    n = std::max(n, c.tubePasses);
    for (int attempt = 0; attempt < 60; ++attempt) {
        r.nTubes = n;
        r.bundleD = shellDiameterForTubes(n, dO, c.pitchRatio, c.tubePasses);
        r.shellD = standardShellDiameter(r.bundleD);
        if (r.shellD <= 0.0) break;
        r.K = heatTransfer(ctx, c, n, r.shellD, r);
        r.areaRequired = Q / (r.K * r.dTm);
        r.areaActual = n * areaPerTube;
        r.areaMargin = r.areaActual / r.areaRequired - 1.0;
        if (r.areaMargin >= req.minAreaMargin - 1e-9) break;
        n += c.tubePasses;  // не хватает поверхности после округления — добавляем трубы
    }
    if (r.shellD <= 0.0) {
        addFail(r, "диаметр кожуха больше 2.0 м");
        return r;
    }

    // --- Гидравлика ---
    const FluidProps& ft = ctx.tubeFluid;
    const FluidProps& fs = ctx.shellFluid;
    r.nBaffles = std::max(1, static_cast<int>(std::floor(c.length / r.baffleSpacing + 1e-9)) - 1);
    r.dpTube = tubeSidePressureDrop(r.ReTube, ft.rho, r.wTube, c.length, dI, c.tubePasses);
    {
        const double areaShell = (r.pitch - dO) * r.shellD * r.baffleSpacing / r.pitch / c.shellPasses;
        const double G = ctx.mShell / areaShell;
        const double De = kernEquivalentDiameter(dO, r.pitch);
        r.dpShell = shellSidePressureDrop(r.ReShell, G, fs.rho, r.shellD, De, r.nBaffles, c.shellPasses);
    }
    r.dpTubeMargin = 1.0 - r.dpTube / ctx.dpAllowTube;
    r.dpShellMargin = 1.0 - r.dpShell / ctx.dpAllowShell;
    r.pumpingPower = ctx.mTube / ft.rho * r.dpTube + ctx.mShell / fs.rho * r.dpShell;
    r.tubeMass = r.nTubes * kPi / 4.0 * (dO * dO - dI * dI) * c.length * req.material.density;

    // Требуемая толщина стенки трубы под давлением: s = p·d/(2[σ] + p) + c
    const double p = req.designPressure;
    r.wallRequired = p * dO / (2.0 * req.material.sigmaAllow + p) + req.corrosionAllowance;

    // --- Ограничения ---
    if (r.areaMargin < req.minAreaMargin - 1e-9) addFail(r, "недостаточный запас по площади");
    if (r.dpTube > ctx.dpAllowTube) addFail(r, "ΔP в трубах больше допустимого");
    if (r.dpShell > ctx.dpAllowShell) addFail(r, "ΔP в межтрубном больше допустимого");
    if (r.ReShell < 2000.0) addFail(r, "Re в межтрубном < 2000 (вне области метода Керна)");
    if (c.tube.wall < r.wallRequired) addFail(r, "стенка трубы тоньше требуемой по давлению");
    const double LD = c.length / r.shellD;
    if (LD < req.minLD || LD > req.maxLD) addFail(r, "L/D кожуха вне допустимого диапазона");

    r.feasible = r.failReason.empty();
    return r;
}

}  // namespace hx
