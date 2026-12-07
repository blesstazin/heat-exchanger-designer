#include "benchmarkdialog.h"

#include <QApplication>
#include <QClipboard>
#include <QHeaderView>
#include <QMessageBox>
#include <algorithm>

#include "ui_benchmarkdialog.h"

BenchmarkDialog::BenchmarkDialog(const hx::DesignRequirements& req, const hx::GridSpec& grid, QWidget* parent)
    : QDialog(parent), ui(new Ui::BenchmarkDialog), req_(req), grid_(grid) {
    ui->setupUi(this);
    ui->maxThreadsSpin->setValue(std::max(hx::maxThreads(), 2));
    ui->gridSizeLabel->setText(QString::number(grid_.size(req_.scheme)));
    ui->tableWidget->setColumnCount(4);
    ui->tableWidget->setHorizontalHeaderLabels({"Потоков", "Время, с", "Ускорение", "Эффективность, %"});
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->resultLabel->setText(QString("Логических процессоров: %1").arg(hx::maxThreads()));
}

BenchmarkDialog::~BenchmarkDialog() { delete ui; }

void BenchmarkDialog::on_runButton_clicked() {
    const hx::ThermalDuty duty = hx::computeDuty(req_);
    if (!duty.ok) {
        QMessageBox::warning(this, "Замер", "Исходные данные некорректны — сначала исправьте их.");
        return;
    }
    const hx::DesignContext ctx = hx::DesignContext::make(req_, duty);
    const std::vector<hx::Candidate> cands = grid_.build(req_.scheme);

    std::vector<int> threads;
    const int maxT = ui->maxThreadsSpin->value();
    for (int t = 1; t <= maxT; t *= 2) threads.push_back(t);
    if (threads.back() != maxT) threads.push_back(maxT);

    ui->runButton->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    ui->tableWidget->setRowCount(0);

    double t1 = 0.0;
    int reference = -2;
    bool consistent = true;
    for (int t : threads) {
        double best = 1e30;
        for (int rep = 0; rep < ui->repeatsSpin->value(); ++rep) {
            const hx::SearchResult s = hx::bruteForceSearch(ctx, cands, t);
            best = std::min(best, s.seconds);
            if (reference == -2) reference = s.best;
            consistent = consistent && s.best == reference;
        }
        if (t == 1) t1 = best;
        const int row = ui->tableWidget->rowCount();
        ui->tableWidget->insertRow(row);
        ui->tableWidget->setItem(row, 0, new QTableWidgetItem(QString::number(t)));
        ui->tableWidget->setItem(row, 1, new QTableWidgetItem(QString::number(best, 'f', 4)));
        ui->tableWidget->setItem(row, 2, new QTableWidgetItem(QString::number(t1 / best, 'f', 2)));
        ui->tableWidget->setItem(row, 3, new QTableWidgetItem(QString::number(100.0 * t1 / best / t, 'f', 0)));
        QApplication::processEvents();  // обновляем таблицу между замерами
    }
    QApplication::restoreOverrideCursor();
    ui->runButton->setEnabled(true);
    ui->resultLabel->setText(
        QString("Логических процессоров: %1. Результат подбора %2 от числа потоков.")
            .arg(hx::maxThreads())
            .arg(consistent ? "не зависит" : "ЗАВИСИТ (ошибка!)"));
}

void BenchmarkDialog::on_copyButton_clicked() {
    QString md = "| Потоков | Время, с | Ускорение | Эффективность, % |\n|---:|---:|---:|---:|\n";
    for (int r = 0; r < ui->tableWidget->rowCount(); ++r) {
        QStringList cells;
        for (int c = 0; c < 4; ++c) cells << ui->tableWidget->item(r, c)->text();
        md += "| " + cells.join(" | ") + " |\n";
    }
    QApplication::clipboard()->setText(md);
}
