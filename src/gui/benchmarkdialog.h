// Диалог замера ускорения OpenMP (форма Qt Designer: benchmarkdialog.ui)
#pragma once

#include <QDialog>

#include "optimizer.h"

namespace Ui {
class BenchmarkDialog;
}

class BenchmarkDialog : public QDialog {
    Q_OBJECT
public:
    BenchmarkDialog(const hx::DesignRequirements& req, const hx::GridSpec& grid, QWidget* parent = nullptr);
    ~BenchmarkDialog() override;

private slots:
    void on_runButton_clicked();
    void on_copyButton_clicked();

private:
    Ui::BenchmarkDialog* ui;
    hx::DesignRequirements req_;
    hx::GridSpec grid_;
};
