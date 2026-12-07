// Критериальные уравнения ПАХТ для теплоотдачи и гидравлического сопротивления.
#pragma once

namespace hx {

// --- Трубное пространство ---
// Re < 2300: Зидер–Тейт (термический начальный участок), не ниже 3.66;
// 3000 ≤ Re < 8000: Гнилинский;
// Re ≥ 12000: Диттус–Болтер Nu = 0.023·Re^0.8·Pr^n (n = 0.4 при нагреве, 0.3 при охлаждении);
// в интервалах 2300–3000 и 8000–12000 — линейное смешение (непрерывность Nu(Re)).
double nusseltTube(double Re, double Pr, double dIn, double length, bool fluidHeated);

// Коэффициент Дарси: ламинарный 64/Re, турбулентный — Филоненко λ = (1.82·lgRe − 1.64)^-2
double darcyFriction(double Re);

// Потери давления в трубном пространстве (трение + 4 скоростных напора на ход для поворотов), Па
double tubeSidePressureDrop(double Re, double rho, double w, double length, double dIn, int passes);

// --- Межтрубное пространство (метод Керна) ---
// Эквивалентный диаметр при треугольной (30°) разбивке
double kernEquivalentDiameter(double dOut, double pitch);
// Nu = 0.36·Re^0.55·Pr^(1/3) (2·10^3 < Re < 10^6)
double nusseltShellKern(double Re, double Pr);
// Поправка на срез перегородки (по Bell–Delaware, Jc = 0.55 + 0.72·Fc); при срезе 25% ≈ 1
double baffleCutFactor(double cut);
// f = exp(0.576 − 0.19·ln Re); ΔP = f·G²·(Nb+1)·Ds / (2·ρ·De)
double shellFrictionKern(double Re);
double shellSidePressureDrop(double Re, double G, double rho, double Ds, double De, int nBaffles, int shellPasses);

// Коэффициент теплопередачи через цилиндрическую стенку, отнесённый к наружной поверхности:
// 1/K = 1/αн + Rз.н + dн·ln(dн/dв)/(2λст) + Rз.в·dн/dв + dн/(dв·αв)
double overallK(double alphaIn, double alphaOut, double dIn, double dOut, double lambdaWall,
                double foulIn, double foulOut);

// --- Геометрия пучка ---
// Диаметр кожуха по числу труб: Nt = 0.785·(CTP/CL)·Ds² / (PR²·do²), треугольная разбивка CL = 0.87
double shellDiameterForTubes(double nTubes, double dOut, double pitchRatio, int tubePasses);
// Ближайший стандартный диаметр кожуха (не меньше требуемого); 0, если больше максимального
double standardShellDiameter(double dRequired);

}  // namespace hx
