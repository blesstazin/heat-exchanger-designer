#include "database.h"

#include <QFile>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include "serialization.h"

bool Database::open(const QString& path, QString* error) {
    path_ = path;
    QSqlDatabase db = QSqlDatabase::contains()
                          ? QSqlDatabase::database()
                          : QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(path);
    if (!db.open()) {
        if (error) *error = "Не удалось открыть БД: " + db.lastError().text();
        return false;
    }
    QSqlQuery q;
    q.exec("PRAGMA foreign_keys = ON");

    if (!execScript(":/db/schema.sql", error)) return false;

    // Первый запуск — справочники пусты
    q.exec("SELECT COUNT(*) FROM materials");
    if (q.next() && q.value(0).toInt() == 0) return execScript(":/db/seed.sql", error);
    return true;
}

bool Database::restoreDefaults(QString* error) { return execScript(":/db/seed.sql", error); }

bool Database::execScript(const QString& resource, QString* error) {
    QFile f(resource);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = "Не найден ресурс " + resource;
        return false;
    }
    // Убираем комментарии и делим скрипт на отдельные операторы
    QString script;
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
    for (const QString& line : lines)
        if (!line.trimmed().startsWith("--")) script += line + '\n';

    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();
    QSqlQuery q;
    const QStringList statements = script.split(';', Qt::SkipEmptyParts);
    for (const QString& raw : statements) {
        const QString st = raw.trimmed();
        if (st.isEmpty()) continue;
        const QString up = st.toUpper();
        if (up.startsWith("BEGIN") || up.startsWith("COMMIT") || up.startsWith("PRAGMA")) continue;
        if (!q.exec(st)) {
            if (error) *error = "Ошибка SQL: " + q.lastError().text() + "\n" + st.left(200);
            db.rollback();
            return false;
        }
    }
    db.commit();
    return true;
}

QStringList Database::fluidNames() const {
    QStringList out;
    QSqlQuery q("SELECT name FROM fluids ORDER BY id");
    while (q.next()) out << q.value(0).toString();
    return out;
}

QStringList Database::materialNames() const {
    QStringList out;
    QSqlQuery q("SELECT name FROM materials ORDER BY id");
    while (q.next()) out << q.value(0).toString();
    return out;
}

QStringList Database::foulingNames() const {
    QStringList out;
    QSqlQuery q("SELECT name FROM fouling ORDER BY id");
    while (q.next()) out << q.value(0).toString();
    return out;
}

hx::PropertyTable Database::propertyTable(const QString& fluid) const {
    hx::PropertyTable t;
    t.name = fluid.toStdString();
    QSqlQuery q;
    q.prepare("SELECT p.t, p.rho, p.cp, p.lambda, p.mu FROM fluid_props p "
              "JOIN fluids f ON f.id = p.fluid_id WHERE f.name = ? ORDER BY p.t");
    q.addBindValue(fluid);
    q.exec();
    while (q.next()) {
        hx::PropertyPoint p;
        p.T = q.value(0).toDouble();
        p.p.rho = q.value(1).toDouble();
        p.p.cp = q.value(2).toDouble();
        p.p.lambda = q.value(3).toDouble();
        p.p.mu = q.value(4).toDouble();
        t.points.push_back(p);
    }
    t.sortPoints();
    return t;
}

QString Database::defaultFouling(const QString& fluid) const {
    QSqlQuery q;
    q.prepare("SELECT default_fouling FROM fluids WHERE name = ?");
    q.addBindValue(fluid);
    q.exec();
    return q.next() ? q.value(0).toString() : QString();
}

bool Database::material(const QString& name, hx::Material* out) const {
    QSqlQuery q;
    q.prepare("SELECT lambda, sigma_allow, density FROM materials WHERE name = ?");
    q.addBindValue(name);
    q.exec();
    if (!q.next()) return false;
    out->name = name.toStdString();
    out->lambda = q.value(0).toDouble();
    out->sigmaAllow = q.value(1).toDouble();
    out->density = q.value(2).toDouble();
    return true;
}

double Database::foulingResistance(const QString& name) const {
    QSqlQuery q;
    q.prepare("SELECT resistance FROM fouling WHERE name = ?");
    q.addBindValue(name);
    q.exec();
    return q.next() ? q.value(0).toDouble() : 0.0;
}

std::vector<hx::TubeSize> Database::tubeSizes() const {
    std::vector<hx::TubeSize> out;
    QSqlQuery q("SELECT label, d_out_mm, wall_mm FROM tube_sizes ORDER BY d_out_mm, wall_mm");
    while (q.next()) {
        hx::TubeSize t;
        t.label = q.value(0).toString().toStdString();
        t.dOut = q.value(1).toDouble() / 1000.0;
        t.wall = q.value(2).toDouble() / 1000.0;
        out.push_back(t);
    }
    return out;
}

int Database::saveCalculation(const QString& title, const QString& method, const hx::DesignRequirements& req,
                              const hx::ThermalDuty& duty, const hx::DesignResult& r, const hx::SearchResult& sr,
                              QString* error) {
    QSqlQuery q;
    q.prepare(
        "INSERT INTO calculations(title, hot_fluid, cold_fluid, duty_kw, scheme, method, material, tube_label, "
        "n_tubes, tube_passes, shell_passes, length_m, shell_d_m, baffle_spacing_m, baffle_cut, pitch_ratio, "
        "k_w_m2k, area_req_m2, area_act_m2, area_margin, dp_tube_pa, dp_shell_pa, dp_tube_margin, "
        "dp_shell_margin, iterations, residual, threads, calc_time_s, candidates, feasible, input_json, result_json) "
        "VALUES(:title, :hot, :cold, :q, :scheme, :method, :material, :tube, :n, :tp, :sp, :L, :D, :B, :cut, "
        ":pitch, :K, :areq, :aact, :am, :dpt, :dps, :dptm, :dpsm, :it, :res, :thr, :time, :cand, :feas, :inp, :out)");
    q.bindValue(":title", title);
    q.bindValue(":hot", QString::fromStdString(req.hot.fluidName));
    q.bindValue(":cold", QString::fromStdString(req.cold.fluidName));
    q.bindValue(":q", duty.Q / 1e3);
    q.bindValue(":scheme", QString::fromUtf8(hx::schemeName(req.scheme)));
    q.bindValue(":method", method);
    q.bindValue(":material", QString::fromStdString(req.material.name));
    q.bindValue(":tube", QString::fromStdString(r.c.tube.label));
    q.bindValue(":n", r.nTubes);
    q.bindValue(":tp", r.c.tubePasses);
    q.bindValue(":sp", r.c.shellPasses);
    q.bindValue(":L", r.c.length);
    q.bindValue(":D", r.shellD);
    q.bindValue(":B", r.baffleSpacing);
    q.bindValue(":cut", r.c.baffleCut);
    q.bindValue(":pitch", r.c.pitchRatio);
    q.bindValue(":K", r.K);
    q.bindValue(":areq", r.areaRequired);
    q.bindValue(":aact", r.areaActual);
    q.bindValue(":am", r.areaMargin);
    q.bindValue(":dpt", r.dpTube);
    q.bindValue(":dps", r.dpShell);
    q.bindValue(":dptm", r.dpTubeMargin);
    q.bindValue(":dpsm", r.dpShellMargin);
    q.bindValue(":it", r.iterations);
    q.bindValue(":res", r.residual);
    q.bindValue(":thr", sr.threads);
    q.bindValue(":time", sr.seconds);
    q.bindValue(":cand", sr.evaluations);
    q.bindValue(":feas", sr.feasibleCount);
    q.bindValue(":inp", QString::fromUtf8(QJsonDocument(ser::requirementsToJson(req)).toJson(QJsonDocument::Compact)));
    q.bindValue(":out", QString::fromUtf8(QJsonDocument(ser::resultToJson(r)).toJson(QJsonDocument::Compact)));
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool Database::loadCalculation(int id, QJsonObject* input, QJsonObject* result, QString* title) const {
    QSqlQuery q;
    q.prepare("SELECT input_json, result_json, title FROM calculations WHERE id = ?");
    q.addBindValue(id);
    if (!q.exec() || !q.next()) return false;
    if (input) *input = QJsonDocument::fromJson(q.value(0).toString().toUtf8()).object();
    if (result) *result = QJsonDocument::fromJson(q.value(1).toString().toUtf8()).object();
    if (title) *title = q.value(2).toString();
    return true;
}

bool Database::deleteCalculation(int id) {
    QSqlQuery q;
    q.prepare("DELETE FROM calculations WHERE id = ?");
    q.addBindValue(id);
    return q.exec();
}
