// Работа с SQLite через модуль Qt SQL: справочники и сохранённые расчёты.
#pragma once

#include <QJsonObject>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <vector>

#include "optimizer.h"

class Database {
public:
    // Открывает (создаёт) файл БД, создаёт схему и при первом запуске заполняет справочники
    bool open(const QString& path, QString* error);
    QString path() const { return path_; }
    QSqlDatabase connection() const { return QSqlDatabase::database(); }

    // Дозаполнение справочников стандартным набором (INSERT OR IGNORE — существующие строки не трогаются)
    bool restoreDefaults(QString* error);

    // --- Справочники ---
    QStringList fluidNames() const;
    QStringList materialNames() const;
    QStringList foulingNames() const;
    hx::PropertyTable propertyTable(const QString& fluid) const;
    QString defaultFouling(const QString& fluid) const;
    bool material(const QString& name, hx::Material* out) const;
    double foulingResistance(const QString& name) const;
    std::vector<hx::TubeSize> tubeSizes() const;

    // --- Проектные расчёты ---
    int saveCalculation(const QString& title, const QString& method, const hx::DesignRequirements& req,
                        const hx::ThermalDuty& duty, const hx::DesignResult& r, const hx::SearchResult& sr,
                        QString* error);
    bool loadCalculation(int id, QJsonObject* input, QJsonObject* result, QString* title) const;
    bool deleteCalculation(int id);

private:
    bool execScript(const QString& resource, QString* error);
    QString path_;
};
