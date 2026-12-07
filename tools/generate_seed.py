#!/usr/bin/env python3
"""
Подготовка справочных таблиц для БД (SQLite).

Скрипт — единый источник справочных данных: он генерирует
  * db/seed.sql          — начальное заполнение БД (встраивается в приложение через Qt-ресурсы);
  * tests/test_data.h    — те же таблицы свойств для модульных тестов и бенчмарка (C++ без БД).

Источники (значения округлены, линейная интерполяция по температуре):
  * Вода на линии насыщения — Михеев М.А., Михеева И.М. «Основы теплопередачи», прил. табл.;
    Варгафтик Н.Б. «Справочник по теплофизическим свойствам газов и жидкостей».
  * Масло трансформаторное — Михеев, Михеева, прил. табл.
  * Масло моторное (неиспользованное), этиленгликоль, воздух (1 атм) — Incropera F.P. et al.
    «Fundamentals of Heat and Mass Transfer», Appendix A.
  * Материалы — ГОСТ 34233.1-2017 (допускаемые напряжения при 20 °C, ориентировочно),
    справочники по теплопроводности металлов.
  * Термические сопротивления загрязнений — Павлов К.Ф., Романков П.Г., Носков А.А.
    «Примеры и задачи по курсу ПАХТ», табл. XXXI.

Запуск:  python3 tools/generate_seed.py      (из корня репозитория)
Проверка: python3 tools/generate_seed.py --check  (создаёт временную БД и выполняет schema+seed)
"""
import os
import sqlite3
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (T °C, rho кг/м3, cp кДж/(кг·К), lambda Вт/(м·К), mu мПа·с)
FLUIDS = {
    "Вода": dict(
        fouling="Вода оборотная (среднего качества)",
        source="Михеев, Варгафтик",
        rows=[
            (0, 999.8, 4.217, 0.561, 1.792),
            (20, 998.2, 4.182, 0.598, 1.002),
            (40, 992.2, 4.179, 0.631, 0.653),
            (60, 983.2, 4.185, 0.654, 0.467),
            (80, 971.8, 4.197, 0.670, 0.355),
            (100, 958.4, 4.216, 0.679, 0.282),
            (120, 943.1, 4.245, 0.683, 0.232),
            (140, 926.1, 4.285, 0.684, 0.197),
            (160, 907.4, 4.339, 0.680, 0.170),
            (180, 886.9, 4.408, 0.673, 0.150),
            (200, 864.7, 4.497, 0.665, 0.134),
        ],
    ),
    "Масло трансформаторное": dict(
        fouling="Масла",
        source="Михеев",
        rows=[
            (0, 892.5, 1.549, 0.1123, 62.92),
            (20, 880.3, 1.620, 0.1105, 19.81),
            (40, 868.2, 1.666, 0.1084, 8.60),
            (60, 856.0, 1.729, 0.1067, 4.62),
            (80, 843.9, 1.788, 0.1050, 3.04),
            (100, 831.8, 1.846, 0.1032, 2.16),
            (120, 819.7, 1.905, 0.1015, 1.56),
        ],
    ),
    "Масло моторное": dict(
        fouling="Масла",
        source="Incropera, табл. A.5",
        rows=[
            (0, 899.1, 1.796, 0.147, 3850.0),
            (27, 884.1, 1.909, 0.145, 486.0),
            (47, 871.8, 1.993, 0.143, 141.0),
            (67, 859.9, 2.076, 0.139, 53.1),
            (87, 847.8, 2.161, 0.138, 25.2),
            (107, 836.0, 2.250, 0.136, 14.1),
            (127, 825.1, 2.337, 0.134, 8.74),
        ],
    ),
    "Этиленгликоль": dict(
        fouling="Органические жидкости",
        source="Incropera, табл. A.5",
        rows=[
            (0, 1130.8, 2.294, 0.242, 65.1),
            (7, 1125.8, 2.323, 0.244, 42.0),
            (27, 1114.4, 2.415, 0.252, 15.7),
            (47, 1103.1, 2.505, 0.258, 7.57),
            (67, 1091.5, 2.592, 0.261, 4.31),
            (87, 1079.6, 2.675, 0.261, 2.74),
        ],
    ),
    "Воздух (1 атм)": dict(
        fouling="Воздух",
        source="Incropera, табл. A.4",
        rows=[
            (27, 1.1614, 1.007, 0.0263, 0.01846),
            (77, 0.9950, 1.009, 0.0300, 0.02082),
            (127, 0.8711, 1.014, 0.0338, 0.02301),
            (177, 0.7740, 1.021, 0.0373, 0.02507),
            (227, 0.6964, 1.030, 0.0407, 0.02701),
        ],
    ),
}

# name: (lambda Вт/(м·К), [sigma] МПа при 20 °C, плотность кг/м3, примечание)
MATERIALS = {
    "Сталь 20": (50.0, 147.0, 7850.0, "углеродистая сталь, ГОСТ 1050"),
    "12Х18Н10Т": (16.0, 184.0, 7900.0, "аустенитная нержавеющая сталь"),
    "Латунь Л68": (105.0, 70.0, 8500.0, "трубки конденсаторов"),
    "Медь М2": (385.0, 60.0, 8940.0, "высокая теплопроводность"),
    "Титан ВТ1-0": (18.0, 105.0, 4500.0, "коррозионно-стойкий"),
    "Алюминий АД0": (220.0, 30.0, 2700.0, "низкое давление"),
}

# name: (R м2·К/Вт, примечание)
FOULING = {
    "Без загрязнений": (0.0, "чистая поверхность (для проверки формул)"),
    "Вода дистиллированная": (0.000086, "1/11600"),
    "Вода оборотная (хорошего качества)": (0.00017, "1/5800"),
    "Вода оборотная (среднего качества)": (0.00034, "1/2900"),
    "Вода речная (загрязнённая)": (0.00058, "1/1720"),
    "Масла": (0.00017, "1/5800"),
    "Органические жидкости": (0.00017, "1/5800"),
    "Нефтепродукты": (0.00034, "1/2900"),
    "Воздух": (0.00036, "1/2800"),
}

# (метка, d наружный мм, толщина стенки мм)
TUBES = [
    ("16x1.5", 16.0, 1.5),
    ("19x2", 19.0, 2.0),
    ("20x2", 20.0, 2.0),
    ("25x2", 25.0, 2.0),
    ("25x2.5", 25.0, 2.5),
    ("38x2", 38.0, 2.0),
]


def q(s):
    return "'" + s.replace("'", "''") + "'"


def make_seed():
    out = ["-- Сгенерировано tools/generate_seed.py. Не редактируйте вручную.", "BEGIN TRANSACTION;"]
    for name, (lam, sig, rho, note) in MATERIALS.items():
        out.append(
            f"INSERT OR IGNORE INTO materials(name, lambda, sigma_allow, density, note) "
            f"VALUES({q(name)}, {lam}, {sig}, {rho}, {q(note)});"
        )
    for name, (r, note) in FOULING.items():
        out.append(f"INSERT OR IGNORE INTO fouling(name, resistance, note) VALUES({q(name)}, {r}, {q(note)});")
    for label, d, s in TUBES:
        out.append(f"INSERT OR IGNORE INTO tube_sizes(label, d_out_mm, wall_mm) VALUES({q(label)}, {d}, {s});")
    for name, f in FLUIDS.items():
        out.append(
            f"INSERT OR IGNORE INTO fluids(name, default_fouling, source) "
            f"VALUES({q(name)}, {q(f['fouling'])}, {q(f['source'])});"
        )
        for t, rho, cp, lam, mu in f["rows"]:
            # в БД — строго СИ: cp в Дж/(кг·К), mu в Па·с
            out.append(
                "INSERT OR IGNORE INTO fluid_props(fluid_id, t, rho, cp, lambda, mu) VALUES("
                f"(SELECT id FROM fluids WHERE name={q(name)}), {t}, {rho}, {cp * 1000:.6g}, {lam}, {mu / 1000:.6g});"
            )
    out.append("COMMIT;")
    return "\n".join(out) + "\n"


def cpp_ident(name):
    table = {"Вода": "kWater", "Масло трансформаторное": "kTransformerOil", "Масло моторное": "kEngineOil",
             "Этиленгликоль": "kEthyleneGlycol", "Воздух (1 атм)": "kAir"}
    return table[name]


def make_test_header():
    lines = [
        "// Сгенерировано tools/generate_seed.py — те же данные, что и в db/seed.sql.",
        "#pragma once",
        '#include "properties.h"',
        "",
        "namespace hxdata {",
        "",
        "inline hx::PropertyTable makeTable(const char* name, std::initializer_list<hx::PropertyPoint> pts) {",
        "    hx::PropertyTable t;",
        "    t.name = name;",
        "    t.points.assign(pts.begin(), pts.end());",
        "    t.sortPoints();",
        "    return t;",
        "}",
        "",
    ]
    for name, f in FLUIDS.items():
        lines.append(f"inline hx::PropertyTable {cpp_ident(name)}() {{")
        lines.append(f'    return makeTable("{name}", {{')
        for t, rho, cp, lam, mu in f["rows"]:
            lines.append(f"        {{{t}, {{{rho}, {cp * 1000:.6g}, {lam}, {mu / 1000:.6g}}}}},")
        lines.append("    });")
        lines.append("}")
        lines.append("")
    lines.append("}  // namespace hxdata")
    return "\n".join(lines) + "\n"


def check(seed_sql):
    schema = open(os.path.join(ROOT, "db", "schema.sql"), encoding="utf-8").read()
    with tempfile.TemporaryDirectory() as d:
        con = sqlite3.connect(os.path.join(d, "check.db"))
        con.executescript(schema)
        con.executescript(seed_sql)
        con.executescript(seed_sql)  # повторное выполнение не должно дублировать строки
        for tbl in ("materials", "fouling", "tube_sizes", "fluids", "fluid_props"):
            n = con.execute(f"SELECT COUNT(*) FROM {tbl}").fetchone()[0]
            print(f"{tbl:12s}: {n} строк")
        con.close()


if __name__ == "__main__":
    seed = make_seed()
    with open(os.path.join(ROOT, "db", "seed.sql"), "w", encoding="utf-8") as fh:
        fh.write(seed)
    with open(os.path.join(ROOT, "tests", "test_data.h"), "w", encoding="utf-8") as fh:
        fh.write(make_test_header())
    print("db/seed.sql и tests/test_data.h обновлены")
    if "--check" in sys.argv:
        check(seed)
