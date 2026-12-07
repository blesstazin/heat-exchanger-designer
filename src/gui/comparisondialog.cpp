#include "comparisondialog.h"

#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QMessageBox>
#include <QSqlQuery>
#include <QTextStream>
#include <QVariant>

#include "ui_comparisondialog.h"

namespace {
QTableWidgetItem* numItem(double v, int prec) {
    auto* it = new QTableWidgetItem;
    it->setData(Qt::DisplayRole, QString::number(v, 'f', prec).toDouble());  // числовая сортировка
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}
}  // namespace

ComparisonDialog::ComparisonDialog(const QList<int>& ids, QWidget* parent)
    : QDialog(parent), ui(new Ui::ComparisonDialog) {
    ui->setupUi(this);
    load(ids);
}

ComparisonDialog::~ComparisonDialog() { delete ui; }

void ComparisonDialog::load(const QList<int>& ids) {
    const QStringList headers = {"ID",           "Дата",          "Название",          "Геометрия",
                                 "K, Вт/(м²·К)", "A треб., м²",   "A факт., м²",       "Запас A, %",
                                 "Запас ΔP тр., %", "Запас ΔP межтр., %", "Итераций", "Время, с"};
    QTableWidget* t = ui->tableWidget;
    t->setSortingEnabled(false);
    t->setColumnCount(headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->setRowCount(0);

    int bestRow = -1;
    double bestArea = 1e300;
    for (int id : ids) {
        QSqlQuery q;
        q.prepare("SELECT id, created_at, title, tube_label, n_tubes, tube_passes, shell_passes, length_m, "
                  "shell_d_m, baffle_spacing_m, baffle_cut, k_w_m2k, area_req_m2, area_act_m2, area_margin, "
                  "dp_tube_margin, dp_shell_margin, iterations, calc_time_s FROM calculations WHERE id = ?");
        q.addBindValue(id);
        if (!q.exec() || !q.next()) continue;

        const int row = t->rowCount();
        t->insertRow(row);
        const QString geom = QString("%1 мм × %2 шт., ходы %3/%4, L=%5 м, D=%6 мм, B=%7 мм, срез %8%")
                                 .arg(q.value(3).toString())
                                 .arg(q.value(4).toInt())
                                 .arg(q.value(5).toInt())
                                 .arg(q.value(6).toInt())
                                 .arg(q.value(7).toDouble(), 0, 'f', 2)
                                 .arg(q.value(8).toDouble() * 1000, 0, 'f', 0)
                                 .arg(q.value(9).toDouble() * 1000, 0, 'f', 0)
                                 .arg(q.value(10).toDouble() * 100, 0, 'f', 0);
        auto* idItem = new QTableWidgetItem;
        idItem->setData(Qt::DisplayRole, q.value(0).toInt());
        t->setItem(row, 0, idItem);
        t->setItem(row, 1, new QTableWidgetItem(q.value(1).toString()));
        t->setItem(row, 2, new QTableWidgetItem(q.value(2).toString()));
        t->setItem(row, 3, new QTableWidgetItem(geom));
        t->setItem(row, 4, numItem(q.value(11).toDouble(), 1));
        t->setItem(row, 5, numItem(q.value(12).toDouble(), 2));
        t->setItem(row, 6, numItem(q.value(13).toDouble(), 2));
        t->setItem(row, 7, numItem(100 * q.value(14).toDouble(), 1));
        t->setItem(row, 8, numItem(100 * q.value(15).toDouble(), 1));
        t->setItem(row, 9, numItem(100 * q.value(16).toDouble(), 1));
        t->setItem(row, 10, numItem(q.value(17).toInt(), 0));
        t->setItem(row, 11, numItem(q.value(18).toDouble(), 3));
        if (q.value(13).toDouble() < bestArea) {
            bestArea = q.value(13).toDouble();
            bestRow = row;
        }
    }
    if (bestRow >= 0) {
        for (int c = 0; c < t->columnCount(); ++c) {
            QTableWidgetItem* it = t->item(bestRow, c);
            QFont f = it->font();
            f.setBold(true);
            it->setFont(f);
            it->setBackground(QColor(220, 245, 225));
        }
    }
    t->resizeColumnsToContents();
    t->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    t->setSortingEnabled(true);
    ui->infoLabel->setText(QString("Сравнивается вариантов: %1. Строка с минимальной фактической площадью выделена.")
                               .arg(t->rowCount()));
}

void ComparisonDialog::on_exportButton_clicked() {
    const QString fn = QFileDialog::getSaveFileName(this, "Экспорт сравнения", "comparison.csv", "CSV (*.csv)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Ошибка", "Не удалось записать файл.");
        return;
    }
    QTextStream out(&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    out << QString::fromUtf8("\xEF\xBB\xBF");  // BOM для корректного открытия в Excel
    QTableWidget* t = ui->tableWidget;
    QStringList row;
    for (int c = 0; c < t->columnCount(); ++c) row << t->horizontalHeaderItem(c)->text();
    out << row.join(';') << '\n';
    for (int r = 0; r < t->rowCount(); ++r) {
        row.clear();
        for (int c = 0; c < t->columnCount(); ++c) row << (t->item(r, c) ? t->item(r, c)->text() : QString());
        out << row.join(';') << '\n';
    }
}
