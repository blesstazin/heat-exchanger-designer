// JSON-сериализация входных требований и результатов (для хранения в БД)
// и формирование HTML-спецификации аппарата.
#pragma once

#include <QJsonObject>
#include <QString>

#include "optimizer.h"

namespace ser {

QJsonObject requirementsToJson(const hx::DesignRequirements& r);
hx::DesignRequirements requirementsFromJson(const QJsonObject& o);

QJsonObject resultToJson(const hx::DesignResult& r);
hx::DesignResult resultFromJson(const QJsonObject& o);

// Итоговая спецификация: геометрия, K, площадь, запасы, материал
QString specificationHtml(const hx::DesignRequirements& req, const hx::ThermalDuty& duty,
                          const hx::DesignResult& r);

// Отчёт о тепловой нагрузке и проверках исходных данных
QString dutyHtml(const hx::DesignRequirements& req, const hx::ThermalDuty& duty);

QString num(double v, int prec = 2);

}  // namespace ser
