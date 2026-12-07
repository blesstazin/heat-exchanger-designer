// Главное окно приложения (Qt Widgets)
#pragma once

#include <QMainWindow>
#include <QVector>
#include <memory>

#include "database.h"
#include "designworker.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QSqlQueryModel;
class QSqlTableModel;
class QTabWidget;
class QTableView;
class QTableWidget;
class QTextBrowser;
class QThread;
class QTimer;
class ParetoPlot;

// Виджеты ввода одного потока (горячего или холодного)
struct StreamWidgets {
    QComboBox* fluid = nullptr;
    QDoubleSpinBox* flow = nullptr;
    QDoubleSpinBox* tIn = nullptr;
    QDoubleSpinBox* tOut = nullptr;
    QDoubleSpinBox* dp = nullptr;
    QComboBox* fouling = nullptr;
    QLabel* foulingValue = nullptr;
    QDoubleSpinBox* rho = nullptr;
    QDoubleSpinBox* cp = nullptr;
    QDoubleSpinBox* lambda = nullptr;
    QDoubleSpinBox* mu = nullptr;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    // --- расчёт ---
    void onCheckInputs();
    void onRunDesign();
    void onCancelDesign();
    void onDesignFinished(std::shared_ptr<DesignOutput> out);
    void onProgressTimer();
    void updateGridSize();
    // --- результаты ---
    void onResultSelectionChanged();
    void onParetoPointClicked(int index);
    void onShowInfeasibleToggled(bool on);
    void onSaveCalculation();
    void onExportSpecification();
    // --- история (БД) ---
    void refreshHistory();
    void onLoadCalculation();
    void onCompareCalculations();
    void onDeleteCalculation();
    // --- справочники (БД) ---
    void onReferenceAdd();
    void onReferenceRemove();
    void onReferenceSubmit();
    void onReferenceRevert();
    void onRestoreDefaults();
    // --- прочее ---
    void onBenchmark();
    void onExampleWater();
    void onExampleOil();
    void onAbout();

private:
    QWidget* buildInputTab();
    QWidget* buildGridTab();
    QWidget* buildResultsTab();
    QWidget* buildParetoTab();
    QWidget* buildReferenceTab();
    QWidget* buildHistoryTab();
    QGroupBox* buildStreamBox(const QString& title, StreamWidgets& w);
    void buildMenus();

    void reloadReferenceCombos();
    void onFluidChanged(StreamWidgets& w);
    void refreshPropsDisplay(StreamWidgets& w);
    void onFoulingChanged(StreamWidgets& w);

    bool collectRequirements(hx::DesignRequirements* req, QString* error);
    bool collectStream(const StreamWidgets& w, hx::StreamSpec* s, QString* error);
    bool collectGrid(hx::GridSpec* grid, QString* error);
    void applyRequirements(const hx::DesignRequirements& req);
    void applyStream(StreamWidgets& w, const hx::StreamSpec& s);

    void fillResultsTable();
    void showDesign(const hx::DesignRequirements& req, const hx::ThermalDuty& duty, const hx::DesignResult& r);
    void selectResult(int index);
    void setBusy(bool busy);
    QList<int> selectedHistoryIds() const;

    Database db_;

    // Ввод
    StreamWidgets hot_, cold_;
    QComboBox* schemeCombo_ = nullptr;
    QComboBox* tubeSideCombo_ = nullptr;
    QComboBox* materialCombo_ = nullptr;
    QLabel* materialInfo_ = nullptr;
    QCheckBox* autoColdOut_ = nullptr;
    QDoubleSpinBox* marginSpin_ = nullptr;
    QDoubleSpinBox* tolSpin_ = nullptr;
    QSpinBox* maxIterSpin_ = nullptr;
    QDoubleSpinBox* pressureSpin_ = nullptr;
    QTextBrowser* dutyView_ = nullptr;

    // Сетка и подбор
    QListWidget* tubeList_ = nullptr;
    QCheckBox* tubePass_[4] = {};
    QCheckBox* shellPass_[2] = {};
    QLineEdit* lengthsEdit_ = nullptr;
    QLineEdit* bafflesEdit_ = nullptr;
    QLineEdit* cutsEdit_ = nullptr;
    QLineEdit* pitchEdit_ = nullptr;
    QComboBox* methodCombo_ = nullptr;
    QComboBox* objectiveCombo_ = nullptr;
    QSpinBox* threadsSpin_ = nullptr;
    QSpinBox* gaPopSpin_ = nullptr;
    QSpinBox* gaGenSpin_ = nullptr;
    QLabel* gridSizeLabel_ = nullptr;
    QPushButton* runButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QProgressBar* progress_ = nullptr;

    // Результаты
    QTabWidget* tabs_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QCheckBox* showInfeasible_ = nullptr;
    QTableWidget* resultsTable_ = nullptr;
    QTextBrowser* specView_ = nullptr;
    QTableWidget* iterTable_ = nullptr;
    QPushButton* saveButton_ = nullptr;
    ParetoPlot* pareto_ = nullptr;
    QLabel* statusLabel_ = nullptr;

    // Справочники и история
    QTabWidget* refTabs_ = nullptr;
    QVector<QSqlTableModel*> refModels_;
    QSqlQueryModel* historyModel_ = nullptr;
    QTableView* historyView_ = nullptr;

    // Состояние
    std::shared_ptr<DesignOutput> last_;
    hx::DesignRequirements lastReq_;
    QString lastMethod_;
    int selectedIndex_ = -1;
    QString lastSpecHtml_;
    QThread* thread_ = nullptr;
    DesignWorker* worker_ = nullptr;
    QTimer* progressTimer_ = nullptr;
};
