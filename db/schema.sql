-- Схема БД проектного расчёта кожухотрубного теплообменника (SQLite).
-- Все величины в справочниках — в СИ.
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS meta (
    key   TEXT PRIMARY KEY,
    value TEXT
);

-- Справочник материалов стенки
CREATE TABLE IF NOT EXISTS materials (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    name        TEXT NOT NULL UNIQUE,
    lambda      REAL NOT NULL CHECK (lambda > 0),       -- теплопроводность, Вт/(м·К)
    sigma_allow REAL NOT NULL CHECK (sigma_allow > 0),  -- допускаемое напряжение, МПа
    density     REAL NOT NULL CHECK (density > 0),      -- плотность, кг/м3
    note        TEXT
);

-- Справочник загрязнений (термические сопротивления)
CREATE TABLE IF NOT EXISTS fouling (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    name       TEXT NOT NULL UNIQUE,
    resistance REAL NOT NULL CHECK (resistance >= 0),  -- м2·К/Вт
    note       TEXT
);

-- Стандартные трубы
CREATE TABLE IF NOT EXISTS tube_sizes (
    id       INTEGER PRIMARY KEY AUTOINCREMENT,
    label    TEXT NOT NULL UNIQUE,
    d_out_mm REAL NOT NULL CHECK (d_out_mm > 0),
    wall_mm  REAL NOT NULL CHECK (wall_mm > 0)
);

-- Среды и температурные зависимости их свойств
CREATE TABLE IF NOT EXISTS fluids (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    name            TEXT NOT NULL UNIQUE,
    default_fouling TEXT,
    source          TEXT
);

CREATE TABLE IF NOT EXISTS fluid_props (
    id       INTEGER PRIMARY KEY AUTOINCREMENT,
    fluid_id INTEGER NOT NULL REFERENCES fluids(id) ON DELETE CASCADE,
    t        REAL NOT NULL,                       -- °C
    rho      REAL NOT NULL CHECK (rho > 0),       -- кг/м3
    cp       REAL NOT NULL CHECK (cp > 0),        -- Дж/(кг·К)
    lambda   REAL NOT NULL CHECK (lambda > 0),    -- Вт/(м·К)
    mu       REAL NOT NULL CHECK (mu > 0),        -- Па·с
    UNIQUE (fluid_id, t)
);

-- Выполненные проектные расчёты
CREATE TABLE IF NOT EXISTS calculations (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    created_at      TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),
    title           TEXT,
    hot_fluid       TEXT,
    cold_fluid      TEXT,
    duty_kw         REAL,
    scheme          TEXT,
    method          TEXT,
    material        TEXT,
    tube_label      TEXT,
    n_tubes         INTEGER,
    tube_passes     INTEGER,
    shell_passes    INTEGER,
    length_m        REAL,
    shell_d_m       REAL,
    baffle_spacing_m REAL,
    baffle_cut      REAL,
    pitch_ratio     REAL,
    k_w_m2k         REAL,
    area_req_m2     REAL,
    area_act_m2     REAL,
    area_margin     REAL,
    dp_tube_pa      REAL,
    dp_shell_pa     REAL,
    dp_tube_margin  REAL,
    dp_shell_margin REAL,
    iterations      INTEGER,
    residual        REAL,
    threads         INTEGER,
    calc_time_s     REAL,
    candidates      INTEGER,
    feasible        INTEGER,
    input_json      TEXT NOT NULL,   -- все входные требования (для загрузки расчёта)
    result_json     TEXT NOT NULL    -- полная спецификация лучшего варианта
);

CREATE INDEX IF NOT EXISTS idx_fluid_props_fluid ON fluid_props(fluid_id, t);
CREATE INDEX IF NOT EXISTS idx_calculations_created ON calculations(created_at);
