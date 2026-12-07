// Окно сравнения нескольких сохранённых вариантов (форма Qt Designer: comparisondialog.ui)
#pragma once

#include <QDialog>
#include <QList>

namespace Ui {
class ComparisonDialog;
}

class ComparisonDialog : public QDialog {
    Q_OBJECT
public:
    explicit ComparisonDialog(const QList<int>& calculationIds, QWidget* parent = nullptr);
    ~ComparisonDialog() override;

private slots:
    // Автоматическое соединение по имени (QMetaObject::connectSlotsByName в setupUi)
    void on_exportButton_clicked();

private:
    void load(const QList<int>& ids);
    Ui::ComparisonDialog* ui;
};
