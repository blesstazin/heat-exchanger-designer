#include "serialization.h"

#include <QJsonArray>
#include <QList>
#include <QPair>

#include <cmath>
#include <QStringList>

namespace ser {

namespace {

QString s(const std::string& v) { return QString::fromStdString(v); }
std::string s(const QString& v) { return v.toStdString(); }

QJsonObject propsToJson(const hx::FluidProps& p) {
    QJsonObject o;
    o["rho"] = p.rho;
    o["cp"] = p.cp;
    o["lambda"] = p.lambda;
    o["mu"] = p.mu;
    return o;
}

hx::FluidProps propsFromJson(const QJsonObject& o) {
    hx::FluidProps p;
    p.rho = o["rho"].toDouble();
    p.cp = o["cp"].toDouble();
    p.lambda = o["lambda"].toDouble();
    p.mu = o["mu"].toDouble();
    return p;
}

QJsonObject streamToJson(const hx::StreamSpec& st) {
    QJsonObject o;
    o["fluid"] = s(st.fluidName);
    o["manual"] = st.manual;
    o["manualProps"] = propsToJson(st.manualProps);
    o["tableName"] = s(st.table.name);
    QJsonArray pts;
    for (const auto& p : st.table.points)
        pts.append(QJsonArray{p.T, p.p.rho, p.p.cp, p.p.lambda, p.p.mu});
    o["table"] = pts;
    o["massFlow"] = st.massFlow;
    o["tIn"] = st.tIn;
    o["tOut"] = st.tOut;
    o["dpAllow"] = st.dpAllow;
    o["foulingName"] = s(st.foulingName);
    o["fouling"] = st.fouling;
    return o;
}

hx::StreamSpec streamFromJson(const QJsonObject& o) {
    hx::StreamSpec st;
    st.fluidName = s(o["fluid"].toString());
    st.manual = o["manual"].toBool();
    st.manualProps = propsFromJson(o["manualProps"].toObject());
    st.table.name = s(o["tableName"].toString());
    for (const auto& v : o["table"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() < 5) continue;
        hx::PropertyPoint p;
        p.T = a[0].toDouble();
        p.p.rho = a[1].toDouble();
        p.p.cp = a[2].toDouble();
        p.p.lambda = a[3].toDouble();
        p.p.mu = a[4].toDouble();
        st.table.points.push_back(p);
    }
    st.table.sortPoints();
    st.massFlow = o["massFlow"].toDouble();
    st.tIn = o["tIn"].toDouble();
    st.tOut = o["tOut"].toDouble();
    st.dpAllow = o["dpAllow"].toDouble();
    st.foulingName = s(o["foulingName"].toString());
    st.fouling = o["fouling"].toDouble();
    return st;
}

}  // namespace

QString num(double v, int prec) { return QString::number(v, 'f', prec); }

QJsonObject requirementsToJson(const hx::DesignRequirements& r) {
    QJsonObject o;
    o["hot"] = streamToJson(r.hot);
    o["cold"] = streamToJson(r.cold);
    o["scheme"] = static_cast<int>(r.scheme);
    o["tubeSide"] = static_cast<int>(r.tubeSide);
    QJsonObject m;
    m["name"] = s(r.material.name);
    m["lambda"] = r.material.lambda;
    m["sigmaAllow"] = r.material.sigmaAllow;
    m["density"] = r.material.density;
    o["material"] = m;
    o["computeColdOutlet"] = r.computeColdOutlet;
    o["minAreaMargin"] = r.minAreaMargin;
    o["tolK"] = r.tolK;
    o["maxIter"] = r.maxIter;
    o["designPressure"] = r.designPressure;
    o["objective"] = static_cast<int>(r.objective);
    return o;
}

hx::DesignRequirements requirementsFromJson(const QJsonObject& o) {
    hx::DesignRequirements r;
    r.hot = streamFromJson(o["hot"].toObject());
    r.cold = streamFromJson(o["cold"].toObject());
    r.scheme = static_cast<hx::FlowScheme>(o["scheme"].toInt());
    r.tubeSide = static_cast<hx::TubeSide>(o["tubeSide"].toInt());
    const QJsonObject m = o["material"].toObject();
    r.material.name = s(m["name"].toString());
    r.material.lambda = m["lambda"].toDouble();
    r.material.sigmaAllow = m["sigmaAllow"].toDouble();
    r.material.density = m["density"].toDouble();
    r.computeColdOutlet = o["computeColdOutlet"].toBool();
    r.minAreaMargin = o["minAreaMargin"].toDouble();
    r.tolK = o["tolK"].toDouble();
    r.maxIter = o["maxIter"].toInt();
    r.designPressure = o["designPressure"].toDouble();
    r.objective = static_cast<hx::Objective>(o["objective"].toInt());
    return r;
}

QJsonObject resultToJson(const hx::DesignResult& r) {
    QJsonObject o;
    QJsonObject c;
    c["tube"] = s(r.c.tube.label);
    c["dOut"] = r.c.tube.dOut;
    c["wall"] = r.c.tube.wall;
    c["tubePasses"] = r.c.tubePasses;
    c["shellPasses"] = r.c.shellPasses;
    c["length"] = r.c.length;
    c["baffleRatio"] = r.c.baffleRatio;
    c["baffleCut"] = r.c.baffleCut;
    c["pitchRatio"] = r.c.pitchRatio;
    o["candidate"] = c;
    o["converged"] = r.converged;
    o["feasible"] = r.feasible;
    o["failReason"] = s(r.failReason);
    o["iterations"] = r.iterations;
    o["residual"] = r.residual;
    QJsonArray h;
    for (double v : r.residualHistory) h.append(v);
    o["residualHistory"] = h;
    o["nTubes"] = r.nTubes;
    o["shellD"] = r.shellD;
    o["bundleD"] = r.bundleD;
    o["baffleSpacing"] = r.baffleSpacing;
    o["nBaffles"] = r.nBaffles;
    o["pitch"] = r.pitch;
    o["wTube"] = r.wTube;
    o["wShell"] = r.wShell;
    o["ReTube"] = r.ReTube;
    o["ReShell"] = r.ReShell;
    o["PrTube"] = r.PrTube;
    o["PrShell"] = r.PrShell;
    o["NuTube"] = r.NuTube;
    o["NuShell"] = r.NuShell;
    o["alphaTube"] = r.alphaTube;
    o["alphaShell"] = r.alphaShell;
    o["K"] = r.K;
    o["F"] = r.F;
    o["dTm"] = r.dTm;
    o["areaRequired"] = r.areaRequired;
    o["areaActual"] = r.areaActual;
    o["areaMargin"] = r.areaMargin;
    o["dpTube"] = r.dpTube;
    o["dpShell"] = r.dpShell;
    o["dpTubeMargin"] = r.dpTubeMargin;
    o["dpShellMargin"] = r.dpShellMargin;
    o["pumpingPower"] = r.pumpingPower;
    o["tubeMass"] = r.tubeMass;
    o["wallRequired"] = r.wallRequired;
    return o;
}

hx::DesignResult resultFromJson(const QJsonObject& o) {
    hx::DesignResult r;
    const QJsonObject c = o["candidate"].toObject();
    r.c.tube.label = s(c["tube"].toString());
    r.c.tube.dOut = c["dOut"].toDouble();
    r.c.tube.wall = c["wall"].toDouble();
    r.c.tubePasses = c["tubePasses"].toInt();
    r.c.shellPasses = c["shellPasses"].toInt();
    r.c.length = c["length"].toDouble();
    r.c.baffleRatio = c["baffleRatio"].toDouble();
    r.c.baffleCut = c["baffleCut"].toDouble();
    r.c.pitchRatio = c["pitchRatio"].toDouble();
    r.converged = o["converged"].toBool();
    r.feasible = o["feasible"].toBool();
    r.failReason = s(o["failReason"].toString());
    r.iterations = o["iterations"].toInt();
    r.residual = o["residual"].toDouble();
    for (const auto& v : o["residualHistory"].toArray()) r.residualHistory.push_back(v.toDouble());
    r.nTubes = o["nTubes"].toInt();
    r.shellD = o["shellD"].toDouble();
    r.bundleD = o["bundleD"].toDouble();
    r.baffleSpacing = o["baffleSpacing"].toDouble();
    r.nBaffles = o["nBaffles"].toInt();
    r.pitch = o["pitch"].toDouble();
    r.wTube = o["wTube"].toDouble();
    r.wShell = o["wShell"].toDouble();
    r.ReTube = o["ReTube"].toDouble();
    r.ReShell = o["ReShell"].toDouble();
    r.PrTube = o["PrTube"].toDouble();
    r.PrShell = o["PrShell"].toDouble();
    r.NuTube = o["NuTube"].toDouble();
    r.NuShell = o["NuShell"].toDouble();
    r.alphaTube = o["alphaTube"].toDouble();
    r.alphaShell = o["alphaShell"].toDouble();
    r.K = o["K"].toDouble();
    r.F = o["F"].toDouble();
    r.dTm = o["dTm"].toDouble();
    r.areaRequired = o["areaRequired"].toDouble();
    r.areaActual = o["areaActual"].toDouble();
    r.areaMargin = o["areaMargin"].toDouble();
    r.dpTube = o["dpTube"].toDouble();
    r.dpShell = o["dpShell"].toDouble();
    r.dpTubeMargin = o["dpTubeMargin"].toDouble();
    r.dpShellMargin = o["dpShellMargin"].toDouble();
    r.pumpingPower = o["pumpingPower"].toDouble();
    r.tubeMass = o["tubeMass"].toDouble();
    r.wallRequired = o["wallRequired"].toDouble();
    return r;
}

QString dutyHtml(const hx::DesignRequirements& req, const hx::ThermalDuty& d) {
    QString h;
    h += "<h3>Тепловая нагрузка и проверка исходных данных</h3>";
    for (const auto& e : d.errors) h += "<p style='color:#b00020'><b>Ошибка:</b> " + s(e) + "</p>";
    for (const auto& w : d.warnings) h += "<p style='color:#9a6700'><b>Предупреждение:</b> " + s(w) + "</p>";
    if (d.Q <= 0.0) return h;
    h += "<table cellspacing='0' cellpadding='3'>";
    auto row = [&](const QString& a, const QString& b) { h += "<tr><td>" + a + "</td><td><b>" + b + "</b></td></tr>"; };
    row("Тепловая нагрузка Q (по горячему потоку)", num(d.Q / 1e3, 1) + " кВт");
    if (d.Qcold > 0) row("Q по холодному потоку", num(d.Qcold / 1e3, 1) + " кВт (дисбаланс " + num(100 * d.imbalance, 2) + "%)");
    row("Температура холодного на выходе t2''", num(d.tColdOut, 2) + " °C" + (req.computeColdOutlet ? " (из баланса)" : ""));
    if (d.lmtd > 0) {
        row("Большая / меньшая разность температур", num(d.dTbig, 2) + " / " + num(d.dTsmall, 2) + " К");
        row(req.scheme == hx::FlowScheme::Parallel ? "Δt<sub>ср.лог</sub> (прямоток)" : "Δt<sub>ср.лог</sub> (противоток)",
            num(d.lmtd, 2) + " К");
    }
    if (req.scheme == hx::FlowScheme::MultiPass && d.ok) {
        row("Параметры R / P", num(d.R, 3) + " / " + num(d.P, 3));
        row("Поправка F (1 ход в межтрубном)", std::isnan(hx::correctionF(d.R, d.P, 1)) ? QString("нереализуемо")
                                                                                          : num(hx::correctionF(d.R, d.P, 1), 3));
        row("Поправка F (2 хода в межтрубном)", std::isnan(hx::correctionF(d.R, d.P, 2)) ? QString("нереализуемо")
                                                                                          : num(hx::correctionF(d.R, d.P, 2), 3));
        row("Средняя движущая сила F·Δt (1 ход)", num(d.fBest * d.lmtd, 2) + " К");
    }
    row("Свойства горячего при t<sub>ср</sub> = " + num(req.hot.tMean(), 1) + " °C",
        "ρ=" + num(d.hotProps.rho, 1) + ", cp=" + num(d.hotProps.cp, 0) + ", λ=" + num(d.hotProps.lambda, 4) +
            ", μ=" + QString::number(d.hotProps.mu, 'g', 4) + ", Pr=" + num(d.hotProps.Pr(), 2));
    if (d.coldProps.valid())
        row("Свойства холодного при t<sub>ср</sub>",
            "ρ=" + num(d.coldProps.rho, 1) + ", cp=" + num(d.coldProps.cp, 0) + ", λ=" + num(d.coldProps.lambda, 4) +
                ", μ=" + QString::number(d.coldProps.mu, 'g', 4) + ", Pr=" + num(d.coldProps.Pr(), 2));
    h += "</table>";
    if (d.ok) h += "<p style='color:#1b7a3a'><b>Исходные данные физически состоятельны.</b></p>";
    return h;
}

QString specificationHtml(const hx::DesignRequirements& req, const hx::ThermalDuty& d, const hx::DesignResult& r) {
    QString h;
    const bool hotInTubes = req.tubeSide == hx::TubeSide::Hot;
    h += "<h2>Спецификация кожухотрубного теплообменника</h2>";
    h += QString("<p>Статус: <b style='color:%1'>%2</b></p>")
             .arg(r.feasible ? QString("#1b7a3a") : QString("#b00020"))
             .arg(r.feasible ? QString("все требования выполнены") : QString("не удовлетворяет: ") + s(r.failReason));

    auto table = [&](const QString& title, const QList<QPair<QString, QString>>& rows) {
        h += "<h3>" + title + "</h3><table border='1' cellspacing='0' cellpadding='4' style='border-collapse:collapse'>";
        for (const auto& p : rows) h += "<tr><td>" + p.first + "</td><td><b>" + p.second + "</b></td></tr>";
        h += "</table>";
    };

    table("Технологические требования",
          {{"Горячий поток", s(req.hot.fluidName) + ", " + num(req.hot.massFlow, 3) + " кг/с, " + num(req.hot.tIn, 1) +
                                 " → " + num(req.hot.tOut, 1) + " °C"},
           {"Холодный поток", s(req.cold.fluidName) + ", " + num(req.cold.massFlow, 3) + " кг/с, " + num(req.cold.tIn, 1) +
                                  " → " + num(d.tColdOut, 1) + " °C"},
           {"Тепловая нагрузка", num(d.Q / 1e3, 1) + " кВт"},
           {"Схема течения", hx::schemeName(req.scheme)},
           {"В трубах / в межтрубном", hotInTubes ? "горячий / холодный" : "холодный / горячий"}});

    table("Геометрия",
          {{"Трубы (dн × δ)", s(r.c.tube.label) + " мм"},
           {"Число труб", QString::number(r.nTubes)},
           {"Ходов по трубам / межтрубному", QString::number(r.c.tubePasses) + " / " + QString::number(r.c.shellPasses)},
           {"Длина труб", num(r.c.length, 2) + " м"},
           {"Внутренний диаметр кожуха (станд.)", num(r.shellD * 1000, 0) + " мм (по пучку " + num(r.bundleD * 1000, 0) + " мм)"},
           {"Шаг труб (треугольная разбивка)", num(r.pitch * 1000, 1) + " мм (t/d = " + num(r.c.pitchRatio, 2) + ")"},
           {"Шаг перегородок / число", num(r.baffleSpacing * 1000, 0) + " мм / " + QString::number(r.nBaffles)},
           {"Срез перегородки", num(r.c.baffleCut * 100, 0) + "% D"},
           {"Материал труб", s(req.material.name) + " (λ = " + num(req.material.lambda, 1) + " Вт/(м·К))"},
           {"Масса трубного пучка", num(r.tubeMass, 0) + " кг"}});

    table("Теплообмен",
          {{"Скорость в трубах / межтрубном", num(r.wTube, 3) + " / " + num(r.wShell, 3) + " м/с"},
           {"Re трубы / межтруб.", num(r.ReTube, 0) + " / " + num(r.ReShell, 0)},
           {"Pr трубы / межтруб.", num(r.PrTube, 2) + " / " + num(r.PrShell, 2)},
           {"Nu трубы / межтруб.", num(r.NuTube, 1) + " / " + num(r.NuShell, 1)},
           {"α в трубах / в межтрубном", num(r.alphaTube, 0) + " / " + num(r.alphaShell, 0) + " Вт/(м²·К)"},
           {"Загрязнения (трубы / межтруб.)",
            QString::number(hotInTubes ? req.hot.fouling : req.cold.fouling, 'g', 3) + " / " +
                QString::number(hotInTubes ? req.cold.fouling : req.hot.fouling, 'g', 3) + " м²·К/Вт"},
           {"Коэффициент теплопередачи K", num(r.K, 1) + " Вт/(м²·К)"},
           {"Поправка F, средняя движущая сила", num(r.F, 3) + ", " + num(r.dTm, 2) + " К"},
           {"Площадь требуемая / фактическая", num(r.areaRequired, 2) + " / " + num(r.areaActual, 2) + " м²"},
           {"Запас по площади", num(100 * r.areaMargin, 1) + "% (требуется ≥ " + num(100 * req.minAreaMargin, 0) + "%)"}});

    const double dpAllowT = hotInTubes ? req.hot.dpAllow : req.cold.dpAllow;
    const double dpAllowS = hotInTubes ? req.cold.dpAllow : req.hot.dpAllow;
    table("Гидравлика и прочность",
          {{"ΔP в трубах", num(r.dpTube / 1e3, 2) + " кПа из " + num(dpAllowT / 1e3, 1) + " (запас " + num(100 * r.dpTubeMargin, 1) + "%)"},
           {"ΔP в межтрубном", num(r.dpShell / 1e3, 2) + " кПа из " + num(dpAllowS / 1e3, 1) + " (запас " + num(100 * r.dpShellMargin, 1) + "%)"},
           {"Мощность на прокачку", num(r.pumpingPower, 1) + " Вт"},
           {"Требуемая толщина стенки (p = " + num(req.designPressure, 2) + " МПа)", num(r.wallRequired * 1000, 2) + " мм (принято " + num(r.c.tube.wall * 1000, 1) + " мм)"}});

    table("Сходимость",
          {{"Итераций", QString::number(r.iterations)},
           {"Невязка по K", QString::number(r.residual, 'e', 2) + " (допуск " + QString::number(req.tolK, 'e', 0) + ")"}});
    return h;
}

}  // namespace ser
