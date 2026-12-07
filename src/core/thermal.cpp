#include "thermal.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace hx {

namespace {
const double kNaN = std::numeric_limits<double>::quiet_NaN();

std::string fmt(double v, int prec = 2) {
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(prec);
    s << v;
    return s.str();
}
}  // namespace

const char* schemeName(FlowScheme s) {
    switch (s) {
        case FlowScheme::Counter: return "Противоток (1 ход)";
        case FlowScheme::Parallel: return "Прямоток (1 ход)";
        case FlowScheme::MultiPass: return "Многоходовой (смешанный ток)";
    }
    return "?";
}

double logMeanDT(double dT1, double dT2) {
    if (!(dT1 > 0.0) || !(dT2 > 0.0)) return kNaN;
    const double x = dT1 / dT2 - 1.0;
    // При dT1 ≈ dT2 формула (dT1−dT2)/ln(dT1/dT2) теряет точность — используем ряд Тейлора
    if (std::fabs(x) < 1e-4) return dT2 * (1.0 + x / 2.0 - x * x / 12.0);
    return (dT1 - dT2) / std::log(dT1 / dT2);
}

double correctionF(double R, double P, int nShell) {
    if (nShell < 1) return kNaN;
    if (P <= 0.0) return 1.0;
    if (P >= 1.0 || R <= 0.0) return kNaN;
    if (1.0 - P * R <= 0.0) return kNaN;

    // Пересчёт P на один корпус (N одинаковых корпусов, последовательно в противоток)
    double P1;
    if (std::fabs(R - 1.0) < 1e-6) {
        P1 = P / (nShell - P * (nShell - 1));
    } else {
        const double X = std::pow((1.0 - P * R) / (1.0 - P), 1.0 / nShell);
        P1 = (X - 1.0) / (X - R);
    }
    if (!(P1 > 0.0) || P1 >= 1.0) return kNaN;

    const double S = std::sqrt(R * R + 1.0);
    const double a = 2.0 - P1 * (R + 1.0 - S);
    const double b = 2.0 - P1 * (R + 1.0 + S);
    if (a <= 0.0 || b <= 0.0) return kNaN;  // физически недостижимо (пересечение температур)
    const double den = std::log(a / b);
    if (!(den > 0.0)) return kNaN;

    double F;
    if (std::fabs(R - 1.0) < 1e-6) {
        F = (P1 * std::sqrt(2.0) / (1.0 - P1)) / den;
    } else {
        const double q = (1.0 - P1) / (1.0 - P1 * R);
        if (q <= 0.0) return kNaN;
        F = S / (R - 1.0) * std::log(q) / den;
    }
    if (!(F > 0.0) || F > 1.0 + 1e-9) return kNaN;
    return std::min(F, 1.0);
}

ThermalDuty computeDuty(const DesignRequirements& req) {
    ThermalDuty d;
    const StreamSpec& h = req.hot;
    const StreamSpec& c = req.cold;
    auto error = [&](const std::string& s) { d.errors.push_back(s); };
    auto warn = [&](const std::string& s) { d.warnings.push_back(s); };

    if (!h.manual && h.table.empty()) error("Не заданы свойства горячего потока.");
    if (!c.manual && c.table.empty()) error("Не заданы свойства холодного потока.");
    if (h.manual && !h.manualProps.valid()) error("Свойства горячего потока должны быть > 0.");
    if (c.manual && !c.manualProps.valid()) error("Свойства холодного потока должны быть > 0.");
    if (!(h.massFlow > 0.0)) error("Расход горячего потока должен быть > 0.");
    if (!(c.massFlow > 0.0)) error("Расход холодного потока должен быть > 0.");
    if (!(h.dpAllow > 0.0) || !(c.dpAllow > 0.0)) error("Допустимые потери давления должны быть > 0.");
    if (!d.errors.empty()) return d;

    // --- Проверка физической состоятельности температур ---
    if (!(h.tIn > h.tOut)) error("Горячий поток должен охлаждаться: t1' > t1''.");
    if (!(c.tIn < h.tIn))
        error("Холодный поток на входе (" + fmt(c.tIn) + " °C) не холоднее горячего (" + fmt(h.tIn) +
              " °C): теплообмен невозможен.");
    if (!(h.tOut > c.tIn))
        error("Горячий поток не может охладиться до температуры входа холодного и ниже (t1'' ≤ t2').");
    if (!d.errors.empty()) return d;

    d.hotProps = h.propsMean();
    d.Q = h.massFlow * d.hotProps.cp * (h.tIn - h.tOut);

    if (req.computeColdOutlet) {
        // t2'' из баланса; cp холодного берём при средней температуре — несколько итераций
        double tOut = c.tIn + d.Q / (c.massFlow * c.propsAt(c.tIn).cp);
        for (int i = 0; i < 20; ++i) {
            const double cp = c.propsAt(0.5 * (c.tIn + tOut)).cp;
            tOut = c.tIn + d.Q / (c.massFlow * cp);
        }
        d.tColdOut = tOut;
    } else {
        d.tColdOut = c.tOut;
    }

    if (!(d.tColdOut > c.tIn)) error("Холодный поток должен нагреваться: t2'' > t2'.");
    if (d.tColdOut >= h.tIn)
        error("Холодный поток не может нагреться выше горячего: t2'' = " + fmt(d.tColdOut) +
              " °C ≥ t1' = " + fmt(h.tIn) + " °C.");
    if (!d.errors.empty()) return d;

    d.coldProps = c.propsAt(0.5 * (c.tIn + d.tColdOut));
    d.Qcold = c.massFlow * d.coldProps.cp * (d.tColdOut - c.tIn);
    d.imbalance = std::fabs(d.Q - d.Qcold) / d.Q;
    if (!req.computeColdOutlet) {
        if (d.imbalance > 0.05)
            error("Тепловой баланс не сходится: Qгор = " + fmt(d.Q / 1e3, 1) + " кВт, Qхол = " +
                  fmt(d.Qcold / 1e3, 1) + " кВт (расхождение " + fmt(100 * d.imbalance, 1) +
                  "% > 5%). Исправьте расход/температуры или включите расчёт t2'' из баланса.");
        else if (d.imbalance > 0.02)
            warn("Расхождение теплового баланса " + fmt(100 * d.imbalance, 1) + "% (принята Q по горячему потоку).");
    }

    // Диапазон справочных таблиц
    auto checkRange = [&](const StreamSpec& s, double t1, double t2, const char* who) {
        if (s.manual) return;
        if (!s.table.covers(t1) || !s.table.covers(t2))
            warn(std::string("Температуры ") + who + " потока выходят за диапазон таблицы свойств '" +
                 s.table.name + "' (" + fmt(s.table.tMin(), 0) + "…" + fmt(s.table.tMax(), 0) +
                 " °C): используются крайние значения.");
    };
    checkRange(h, h.tIn, h.tOut, "горячего");
    checkRange(c, c.tIn, d.tColdOut, "холодного");

    // --- Движущая сила ---
    switch (req.scheme) {
        case FlowScheme::Parallel:
            d.dTbig = h.tIn - c.tIn;
            d.dTsmall = h.tOut - d.tColdOut;
            if (!(d.dTsmall > 0.0))
                error("При прямотоке горячий поток на выходе должен быть горячее холодного (t1'' > t2''). "
                      "Выберите противоток или многоходовую схему.");
            break;
        case FlowScheme::Counter:
        case FlowScheme::MultiPass:
            d.dTbig = h.tIn - d.tColdOut;
            d.dTsmall = h.tOut - c.tIn;
            break;
    }
    if (!d.errors.empty()) return d;
    if (d.dTsmall > d.dTbig) std::swap(d.dTbig, d.dTsmall);
    d.lmtd = logMeanDT(d.dTbig, d.dTsmall);

    d.R = (h.tIn - h.tOut) / (d.tColdOut - c.tIn);
    d.P = (d.tColdOut - c.tIn) / (h.tIn - c.tIn);

    if (req.scheme == FlowScheme::MultiPass) {
        d.minShellPasses = 0;
        for (int n = 1; n <= 4; ++n) {
            const double F = correctionF(d.R, d.P, n);
            if (F == F && F >= 0.75) {
                d.minShellPasses = n;
                d.fBest = F;
                break;
            }
        }
        if (d.minShellPasses == 0)
            error("Многоходовая схема нереализуема: поправка F < 0.75 даже при 4 ходах в межтрубном "
                  "пространстве (пересечение температур). Используйте чистый противоток.");
        else if (d.minShellPasses > 2)
            error("Для F ≥ 0.75 нужно " + std::to_string(d.minShellPasses) +
                  " хода в межтрубном пространстве; программа подбирает 1–2. Используйте противоток.");
    }

    d.ok = d.errors.empty();
    return d;
}

}  // namespace hx
