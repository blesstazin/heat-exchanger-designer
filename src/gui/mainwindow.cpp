#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QSqlError>
#include <QSqlQueryModel>
#include <QSqlRelationalDelegate>
#include <QSqlRelationalTableModel>
#include <QSqlTableModel>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <numeric>

#include "benchmarkdialog.h"
#include "comparisondialog.h"
#include "paretoplot.h"
#include "serialization.h"

namespace {

const char* kManual = "Вручную (постоянные свойства)";

QDoubleSpinBox* spin(double min, double max, int decimals, double value, const QString& suffix = QString()) {
    auto* s = new QDoubleSpinBox;
    s->setRange(min, max);
    s->setDecimals(decimals);
    s->setValue(value);
    if (!suffix.isEmpty()) s->setSuffix(" " + suffix);
    s->setKeyboardTracking(false);
    return s;
}

// Разбор списка чисел «1; 1.5; 2» (допускаются запятые как десятичный разделитель)
bool parseList(const QString& text, std::vector<double>* out, double scale = 1.0) {
    out->clear();
    QString t = text;
    t.replace('\t', ' ');
    const QStringList parts = t.split(QChar(';'), Qt::SkipEmptyParts);
    for (QString p : parts) {
        p = p.trimmed().replace(',', '.');
        if (p.isEmpty()) continue;
        bool ok = false;
        const double v = p.toDouble(&ok);
        if (!ok || v <= 0) return false;
        out->push_back(v * scale);
    }
    return !out->empty();
}

QTableWidgetItem* numItem(double v, int prec) {
    auto* it = new QTableWidgetItem;
    it->setData(Qt::DisplayRole, QString::number(v, 'f', prec).toDouble());
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}

}  // namespace

// =============================================================================
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("Проектный расчёт кожухотрубного теплообменника");
    resize(1320, 860);

    // --- База данных ---
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QString err;
    if (!db_.open(dir + "/hx_design.db", &err))
        QMessageBox::critical(this, "База данных", err + "\nПроверьте, что установлен драйвер QSQLITE.");

    // --- Интерфейс ---
    tabs_ = new QTabWidget;
    tabs_->addTab(buildInputTab(), "1. Исходные данные");
    tabs_->addTab(buildGridTab(), "2. Сетка и подбор");
    tabs_->addTab(buildResultsTab(), "3. Результаты");
    tabs_->addTab(buildParetoTab(), "4. Парето-фронт");
    tabs_->addTab(buildReferenceTab(), "Справочники (БД)");
    tabs_->addTab(buildHistoryTab(), "История расчётов (БД)");
    setCentralWidget(tabs_);
    buildMenus();

    statusLabel_ = new QLabel("Готово. БД: " + db_.path());
    statusBar()->addPermanentWidget(statusLabel_, 1);

    progressTimer_ = new QTimer(this);
    progressTimer_->setInterval(100);
    connect(progressTimer_, &QTimer::timeout, this, &MainWindow::onProgressTimer);

    reloadReferenceCombos();
    onExampleWater();
    refreshHistory();
}

MainWindow::~MainWindow() {
    if (thread_) {
        worker_->cancel();
        thread_->quit();
        thread_->wait();
    }
}

// =============================================================================
// Построение интерфейса
// =============================================================================
QGroupBox* MainWindow::buildStreamBox(const QString& title, StreamWidgets& w) {
    auto* box = new QGroupBox(title);
    auto* form = new QFormLayout(box);
    w.fluid = new QComboBox;
    w.flow = spin(0.001, 1e5, 3, 1.0, "кг/с");
    w.tIn = spin(-50, 600, 2, 20, "°C");
    w.tOut = spin(-50, 600, 2, 40, "°C");
    w.dp = spin(0.1, 5000, 1, 50, "кПа");
    w.fouling = new QComboBox;
    w.foulingValue = new QLabel;
    w.rho = spin(0.01, 20000, 2, 1000, "кг/м³");
    w.cp = spin(0.01, 50, 4, 4.18, "кДж/(кг·К)");
    w.lambda = spin(0.001, 500, 4, 0.6, "Вт/(м·К)");
    w.mu = spin(0.0001, 1e6, 4, 1.0, "мПа·с");

    form->addRow("Среда:", w.fluid);
    form->addRow("Массовый расход:", w.flow);
    form->addRow("Температура на входе:", w.tIn);
    form->addRow("Температура на выходе:", w.tOut);
    form->addRow("Допустимые потери ΔP:", w.dp);
    auto* foulRow = new QHBoxLayout;
    foulRow->addWidget(w.fouling, 1);
    foulRow->addWidget(w.foulingValue);
    form->addRow("Загрязнения:", foulRow);
    form->addRow(new QLabel("<i>Свойства при средней температуре (из БД или вручную):</i>"));
    form->addRow("Плотность ρ:", w.rho);
    form->addRow("Теплоёмкость cp:", w.cp);
    form->addRow("Теплопроводность λ:", w.lambda);
    form->addRow("Вязкость μ:", w.mu);

    // Лямбда-слоты: смена среды, температуры, загрязнения
    connect(w.fluid, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, &w](int) { onFluidChanged(w); });
    connect(w.tIn, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, &w](double) { refreshPropsDisplay(w); });
    connect(w.tOut, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, &w](double) { refreshPropsDisplay(w); });
    connect(w.fouling, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, &w](int) { onFoulingChanged(w); });
    return box;
}

QWidget* MainWindow::buildInputTab() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);

    auto* streams = new QHBoxLayout;
    streams->addWidget(buildStreamBox("Горячий поток (охлаждается)", hot_));
    streams->addWidget(buildStreamBox("Холодный поток (нагревается)", cold_));
    v->addLayout(streams);

    auto* app = new QGroupBox("Аппарат и параметры расчёта");
    auto* g = new QGridLayout(app);
    schemeCombo_ = new QComboBox;
    schemeCombo_->addItems({"Противоток (1 ход)", "Прямоток (1 ход)", "Многоходовой: подбор ходов (смешанный ток)"});
    schemeCombo_->setCurrentIndex(2);
    tubeSideCombo_ = new QComboBox;
    tubeSideCombo_->addItems({"Горячий поток в трубах", "Холодный поток в трубах"});
    tubeSideCombo_->setCurrentIndex(1);
    materialCombo_ = new QComboBox;
    materialInfo_ = new QLabel;
    autoColdOut_ = new QCheckBox("Рассчитать t2'' холодного потока из теплового баланса");
    marginSpin_ = spin(0, 100, 1, 10, "%");
    tolSpin_ = spin(1e-8, 0.1, 8, 1e-4);
    maxIterSpin_ = new QSpinBox;
    maxIterSpin_->setRange(5, 1000);
    maxIterSpin_->setValue(100);
    pressureSpin_ = spin(0.01, 40, 2, 1.0, "МПа");

    g->addWidget(new QLabel("Схема течения:"), 0, 0);
    g->addWidget(schemeCombo_, 0, 1);
    g->addWidget(new QLabel("Размещение потоков:"), 0, 2);
    g->addWidget(tubeSideCombo_, 0, 3);
    g->addWidget(new QLabel("Материал труб:"), 1, 0);
    g->addWidget(materialCombo_, 1, 1);
    g->addWidget(materialInfo_, 1, 2, 1, 2);
    g->addWidget(new QLabel("Мин. запас по площади:"), 2, 0);
    g->addWidget(marginSpin_, 2, 1);
    g->addWidget(new QLabel("Расчётное давление:"), 2, 2);
    g->addWidget(pressureSpin_, 2, 3);
    g->addWidget(new QLabel("Допуск по K (отн.):"), 3, 0);
    g->addWidget(tolSpin_, 3, 1);
    g->addWidget(new QLabel("Макс. итераций:"), 3, 2);
    g->addWidget(maxIterSpin_, 3, 3);
    g->addWidget(autoColdOut_, 4, 0, 1, 4);
    v->addWidget(app);

    connect(autoColdOut_, &QCheckBox::toggled, this, [this](bool on) { cold_.tOut->setEnabled(!on); });
    connect(materialCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        hx::Material m;
        if (db_.material(materialCombo_->currentText(), &m))
            materialInfo_->setText(QString("λ = %1 Вт/(м·К), [σ] = %2 МПа, ρ = %3 кг/м³")
                                       .arg(m.lambda).arg(m.sigmaAllow).arg(m.density));
    });
    connect(schemeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::updateGridSize);

    auto* buttons = new QHBoxLayout;
    auto* check = new QPushButton("Проверить данные и рассчитать тепловую нагрузку");
    auto* next = new QPushButton("Далее: сетка вариантов →");
    buttons->addWidget(check);
    buttons->addStretch();
    buttons->addWidget(next);
    v->addLayout(buttons);
    connect(check, &QPushButton::clicked, this, &MainWindow::onCheckInputs);
    connect(next, &QPushButton::clicked, this, [this] { tabs_->setCurrentIndex(1); });

    dutyView_ = new QTextBrowser;
    v->addWidget(dutyView_, 1);
    return page;
}

QWidget* MainWindow::buildGridTab() {
    auto* page = new QWidget;
    auto* h = new QHBoxLayout(page);

    auto* gridBox = new QGroupBox("Сетка проектных вариантов");
    auto* form = new QFormLayout(gridBox);
    tubeList_ = new QListWidget;
    tubeList_->setMaximumHeight(150);
    form->addRow("Трубы (dн×δ, мм):", tubeList_);

    auto* tp = new QHBoxLayout;
    const int tubeP[4] = {1, 2, 4, 6};
    for (int i = 0; i < 4; ++i) {
        tubePass_[i] = new QCheckBox(QString::number(tubeP[i]));
        tubePass_[i]->setChecked(true);
        tp->addWidget(tubePass_[i]);
        connect(tubePass_[i], &QCheckBox::toggled, this, &MainWindow::updateGridSize);
    }
    tp->addStretch();
    form->addRow("Ходов по трубам:", tp);
    auto* sp = new QHBoxLayout;
    for (int i = 0; i < 2; ++i) {
        shellPass_[i] = new QCheckBox(QString::number(i + 1));
        shellPass_[i]->setChecked(true);
        sp->addWidget(shellPass_[i]);
        connect(shellPass_[i], &QCheckBox::toggled, this, &MainWindow::updateGridSize);
    }
    sp->addStretch();
    form->addRow("Ходов в межтрубном:", sp);

    lengthsEdit_ = new QLineEdit("1; 1.5; 2; 3; 4; 6");
    bafflesEdit_ = new QLineEdit("0.2; 0.3; 0.4; 0.5; 0.6; 0.8; 1.0");
    cutsEdit_ = new QLineEdit("20; 25; 30; 35");
    pitchEdit_ = new QLineEdit("1.25; 1.33");
    form->addRow("Длина труб, м:", lengthsEdit_);
    form->addRow("Шаг перегородок / D кожуха:", bafflesEdit_);
    form->addRow("Срез перегородок, % D:", cutsEdit_);
    form->addRow("Шаг труб / dн:", pitchEdit_);
    for (QLineEdit* e : {lengthsEdit_, bafflesEdit_, cutsEdit_, pitchEdit_})
        connect(e, &QLineEdit::textChanged, this, &MainWindow::updateGridSize);
    connect(tubeList_, &QListWidget::itemChanged, this, &MainWindow::updateGridSize);
    gridSizeLabel_ = new QLabel;
    form->addRow("Всего вариантов:", gridSizeLabel_);
    h->addWidget(gridBox, 3);

    auto* runBox = new QGroupBox("Подбор");
    auto* rf = new QFormLayout(runBox);
    methodCombo_ = new QComboBox;
    methodCombo_->addItems({"Полный перебор (OpenMP)", "Генетический алгоритм (OpenMP)", "Оба метода — сравнение"});
    objectiveCombo_ = new QComboBox;
    objectiveCombo_->addItems({"Минимальная площадь", "Минимальная масса труб", "Минимальная мощность на прокачку"});
    threadsSpin_ = new QSpinBox;
    threadsSpin_->setRange(1, 256);
    threadsSpin_->setValue(hx::maxThreads());
    gaPopSpin_ = new QSpinBox;
    gaPopSpin_->setRange(8, 1000);
    gaPopSpin_->setValue(48);
    gaGenSpin_ = new QSpinBox;
    gaGenSpin_->setRange(2, 1000);
    gaGenSpin_->setValue(40);
    rf->addRow("Метод:", methodCombo_);
    rf->addRow("Критерий оптимальности:", objectiveCombo_);
    rf->addRow("Потоков OpenMP:", threadsSpin_);
    rf->addRow("ГА: размер популяции:", gaPopSpin_);
    rf->addRow("ГА: число поколений:", gaGenSpin_);
    runButton_ = new QPushButton("▶  Подобрать геометрию (F5)");
    cancelButton_ = new QPushButton("Отмена");
    cancelButton_->setEnabled(false);
    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setValue(0);
    rf->addRow(runButton_);
    rf->addRow(cancelButton_);
    rf->addRow(progress_);
    rf->addRow(new QLabel(QString("<small>Логических процессоров: %1</small>").arg(hx::maxThreads())));
    h->addWidget(runBox, 2);

    connect(runButton_, &QPushButton::clicked, this, &MainWindow::onRunDesign);
    connect(cancelButton_, &QPushButton::clicked, this, &MainWindow::onCancelDesign);
    return page;
}

QWidget* MainWindow::buildResultsTab() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    summaryLabel_ = new QLabel("Подбор ещё не выполнялся.");
    summaryLabel_->setWordWrap(true);
    v->addWidget(summaryLabel_);

    auto* top = new QHBoxLayout;
    showInfeasible_ = new QCheckBox("Показывать недопустимые варианты (с причиной)");
    connect(showInfeasible_, &QCheckBox::toggled, this, &MainWindow::onShowInfeasibleToggled);
    saveButton_ = new QPushButton("Сохранить выбранный вариант в БД");
    saveButton_->setEnabled(false);
    auto* exportBtn = new QPushButton("Экспорт спецификации…");
    connect(saveButton_, &QPushButton::clicked, this, &MainWindow::onSaveCalculation);
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::onExportSpecification);
    top->addWidget(showInfeasible_);
    top->addStretch();
    top->addWidget(saveButton_);
    top->addWidget(exportBtn);
    v->addLayout(top);

    auto* split = new QSplitter(Qt::Vertical);
    resultsTable_ = new QTableWidget;
    resultsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    resultsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    resultsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resultsTable_->setAlternatingRowColors(true);
    resultsTable_->setSortingEnabled(true);
    connect(resultsTable_, &QTableWidget::itemSelectionChanged, this, &MainWindow::onResultSelectionChanged);
    split->addWidget(resultsTable_);

    auto* bottom = new QSplitter(Qt::Horizontal);
    specView_ = new QTextBrowser;
    iterTable_ = new QTableWidget(0, 2);
    iterTable_->setHorizontalHeaderLabels({"Итерация", "Невязка по K"});
    iterTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    iterTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    bottom->addWidget(specView_);
    bottom->addWidget(iterTable_);
    bottom->setStretchFactor(0, 3);
    bottom->setStretchFactor(1, 1);
    split->addWidget(bottom);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);
    v->addWidget(split, 1);
    return page;
}

QWidget* MainWindow::buildParetoTab() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->addWidget(new QLabel("Парето-фронт допустимых решений: площадь теплообмена ↔ мощность на прокачку обоих "
                            "потоков. Щелчок по точке выбирает вариант на вкладке «Результаты»."));
    pareto_ = new ParetoPlot;
    connect(pareto_, &ParetoPlot::pointClicked, this, &MainWindow::onParetoPointClicked);
    v->addWidget(pareto_, 1);
    return page;
}

QWidget* MainWindow::buildReferenceTab() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->addWidget(new QLabel("Справочники хранятся в SQLite и редактируются прямо здесь (QSqlTableModel). "
                            "Файл БД: <code>" + db_.path() + "</code>"));
    refTabs_ = new QTabWidget;

    auto addModel = [this](const QString& table, const QString& title, const QStringList& headers) {
        auto* m = new QSqlTableModel(this, db_.connection());
        m->setTable(table);
        m->setEditStrategy(QSqlTableModel::OnManualSubmit);
        m->select();
        for (int i = 0; i < headers.size(); ++i) m->setHeaderData(i, Qt::Horizontal, headers[i]);
        auto* view = new QTableView;
        view->setModel(m);
        view->setAlternatingRowColors(true);
        view->hideColumn(0);
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        refTabs_->addTab(view, title);
        refModels_.push_back(m);
    };
    addModel("materials", "Материалы стенки",
             {"id", "Марка", "λ, Вт/(м·К)", "[σ], МПа", "ρ, кг/м³", "Примечание"});
    addModel("fouling", "Загрязнения", {"id", "Тип среды", "R, м²·К/Вт", "Примечание"});
    addModel("fluids", "Среды", {"id", "Название", "Загрязнение по умолчанию", "Источник данных"});

    // Свойства сред: внешний ключ fluid_id показывается как имя среды
    auto* props = new QSqlRelationalTableModel(this, db_.connection());
    props->setTable("fluid_props");
    props->setRelation(1, QSqlRelation("fluids", "id", "name"));
    props->setEditStrategy(QSqlTableModel::OnManualSubmit);
    props->setSort(1, Qt::AscendingOrder);
    props->select();
    const QStringList ph = {"id", "Среда", "t, °C", "ρ, кг/м³", "cp, Дж/(кг·К)", "λ, Вт/(м·К)", "μ, Па·с"};
    for (int i = 0; i < ph.size(); ++i) props->setHeaderData(i, Qt::Horizontal, ph[i]);
    auto* pv = new QTableView;
    pv->setModel(props);
    pv->setItemDelegate(new QSqlRelationalDelegate(pv));
    pv->hideColumn(0);
    pv->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    refTabs_->addTab(pv, "Свойства сред (t-зависимости)");
    refModels_.push_back(props);

    addModel("tube_sizes", "Трубы", {"id", "Обозначение", "dн, мм", "δ, мм"});
    v->addWidget(refTabs_, 1);

    auto* b = new QHBoxLayout;
    auto* add = new QPushButton("Добавить строку");
    auto* rem = new QPushButton("Удалить строку");
    auto* sub = new QPushButton("Сохранить изменения");
    auto* rev = new QPushButton("Отменить изменения");
    auto* rst = new QPushButton("Дозаполнить стандартными данными");
    for (QPushButton* p : {add, rem, sub, rev}) b->addWidget(p);
    b->addStretch();
    b->addWidget(rst);
    v->addLayout(b);
    connect(add, &QPushButton::clicked, this, &MainWindow::onReferenceAdd);
    connect(rem, &QPushButton::clicked, this, &MainWindow::onReferenceRemove);
    connect(sub, &QPushButton::clicked, this, &MainWindow::onReferenceSubmit);
    connect(rev, &QPushButton::clicked, this, &MainWindow::onReferenceRevert);
    connect(rst, &QPushButton::clicked, this, &MainWindow::onRestoreDefaults);
    return page;
}

QWidget* MainWindow::buildHistoryTab() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->addWidget(new QLabel("Все выполненные и сохранённые проектные расчёты. Выделите несколько строк (Ctrl/Shift) "
                            "и нажмите «Сравнить»."));
    historyModel_ = new QSqlQueryModel(this);
    historyView_ = new QTableView;
    historyView_->setModel(historyModel_);
    historyView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    historyView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    historyView_->setAlternatingRowColors(true);
    v->addWidget(historyView_, 1);
    connect(historyView_, &QTableView::doubleClicked, this, &MainWindow::onLoadCalculation);

    auto* b = new QHBoxLayout;
    auto* load = new QPushButton("Загрузить расчёт");
    auto* cmp = new QPushButton("Сравнить выбранные");
    auto* del = new QPushButton("Удалить");
    auto* ref = new QPushButton("Обновить");
    for (QPushButton* p : {load, cmp, del, ref}) b->addWidget(p);
    b->addStretch();
    v->addLayout(b);
    connect(load, &QPushButton::clicked, this, &MainWindow::onLoadCalculation);
    connect(cmp, &QPushButton::clicked, this, &MainWindow::onCompareCalculations);
    connect(del, &QPushButton::clicked, this, &MainWindow::onDeleteCalculation);
    connect(ref, &QPushButton::clicked, this, &MainWindow::refreshHistory);
    return page;
}

void MainWindow::buildMenus() {
    QMenu* file = menuBar()->addMenu("&Файл");
    file->addAction("Пример: вода → оборотная вода", this, &MainWindow::onExampleWater);
    file->addAction("Пример: маслоохладитель", this, &MainWindow::onExampleOil);
    file->addSeparator();
    file->addAction("Экспорт спецификации…", this, &MainWindow::onExportSpecification);
    file->addSeparator();
    file->addAction("Выход", this, &QWidget::close);

    QMenu* calc = menuBar()->addMenu("&Расчёт");
    QAction* check = calc->addAction("Проверить исходные данные", this, &MainWindow::onCheckInputs);
    check->setShortcut(QKeySequence("Ctrl+K"));
    QAction* run = calc->addAction("Подобрать геометрию", this, &MainWindow::onRunDesign);
    run->setShortcut(QKeySequence("F5"));
    calc->addAction("Замер ускорения OpenMP…", this, &MainWindow::onBenchmark);

    QMenu* help = menuBar()->addMenu("&Справка");
    help->addAction("О программе", this, &MainWindow::onAbout);
}

// =============================================================================
// Справочники и форма ввода
// =============================================================================
void MainWindow::reloadReferenceCombos() {
    const QStringList fluids = db_.fluidNames();
    const QStringList foul = db_.foulingNames();
    for (StreamWidgets* w : {&hot_, &cold_}) {
        const QString cur = w->fluid->currentText();
        const QString curF = w->fouling->currentText();
        w->fluid->blockSignals(true);
        w->fluid->clear();
        w->fluid->addItems(fluids);
        w->fluid->addItem(kManual);
        const int i = w->fluid->findText(cur);
        w->fluid->setCurrentIndex(i >= 0 ? i : 0);
        w->fluid->blockSignals(false);

        w->fouling->blockSignals(true);
        w->fouling->clear();
        w->fouling->addItems(foul);
        const int j = w->fouling->findText(curF);
        w->fouling->setCurrentIndex(j >= 0 ? j : 0);
        w->fouling->blockSignals(false);
        onFoulingChanged(*w);
        // поля свойств редактируются только в режиме «Вручную»
        const bool manual = w->fluid->currentText() == kManual;
        for (QDoubleSpinBox* sb : {w->rho, w->cp, w->lambda, w->mu}) sb->setEnabled(manual);
        refreshPropsDisplay(*w);
    }
    const QString curM = materialCombo_->currentText();
    materialCombo_->clear();
    materialCombo_->addItems(db_.materialNames());
    const int k = materialCombo_->findText(curM);
    if (k >= 0) materialCombo_->setCurrentIndex(k);

    // список труб на вкладке сетки
    tubeList_->blockSignals(true);
    tubeList_->clear();
    for (const hx::TubeSize& t : db_.tubeSizes()) {
        auto* it = new QListWidgetItem(QString::fromStdString(t.label));
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Checked);
        tubeList_->addItem(it);
    }
    tubeList_->blockSignals(false);
    updateGridSize();
}

void MainWindow::onFluidChanged(StreamWidgets& w) {
    const bool manual = w.fluid->currentText() == kManual;
    for (QDoubleSpinBox* s : {w.rho, w.cp, w.lambda, w.mu}) s->setEnabled(manual);
    if (!manual) {
        const int j = w.fouling->findText(db_.defaultFouling(w.fluid->currentText()));
        if (j >= 0) w.fouling->setCurrentIndex(j);
    }
    refreshPropsDisplay(w);
}

void MainWindow::refreshPropsDisplay(StreamWidgets& w) {
    if (w.fluid->currentText() == kManual || w.fluid->count() == 0) return;
    const hx::PropertyTable t = db_.propertyTable(w.fluid->currentText());
    if (t.empty()) return;
    const hx::FluidProps p = t.at(0.5 * (w.tIn->value() + w.tOut->value()));
    w.rho->setValue(p.rho);
    w.cp->setValue(p.cp / 1000.0);
    w.lambda->setValue(p.lambda);
    w.mu->setValue(p.mu * 1000.0);
}

void MainWindow::onFoulingChanged(StreamWidgets& w) {
    w.foulingValue->setText(QString("%1 м²·К/Вт").arg(db_.foulingResistance(w.fouling->currentText()), 0, 'g', 3));
}

bool MainWindow::collectStream(const StreamWidgets& w, hx::StreamSpec* s, QString* error) {
    s->manual = w.fluid->currentText() == kManual;
    s->fluidName = w.fluid->currentText().toStdString();
    if (s->manual) {
        s->manualProps.rho = w.rho->value();
        s->manualProps.cp = w.cp->value() * 1000.0;
        s->manualProps.lambda = w.lambda->value();
        s->manualProps.mu = w.mu->value() / 1000.0;
        s->table = hx::PropertyTable();
    } else {
        s->table = db_.propertyTable(w.fluid->currentText());
        if (s->table.empty()) {
            *error = "В БД нет свойств среды «" + w.fluid->currentText() + "».";
            return false;
        }
    }
    s->massFlow = w.flow->value();
    s->tIn = w.tIn->value();
    s->tOut = w.tOut->value();
    s->dpAllow = w.dp->value() * 1000.0;
    s->foulingName = w.fouling->currentText().toStdString();
    s->fouling = db_.foulingResistance(w.fouling->currentText());
    return true;
}

bool MainWindow::collectRequirements(hx::DesignRequirements* req, QString* error) {
    if (!collectStream(hot_, &req->hot, error) || !collectStream(cold_, &req->cold, error)) return false;
    req->scheme = static_cast<hx::FlowScheme>(schemeCombo_->currentIndex());
    req->tubeSide = static_cast<hx::TubeSide>(tubeSideCombo_->currentIndex());
    if (!db_.material(materialCombo_->currentText(), &req->material)) {
        *error = "Выберите материал труб.";
        return false;
    }
    req->computeColdOutlet = autoColdOut_->isChecked();
    req->minAreaMargin = marginSpin_->value() / 100.0;
    req->tolK = tolSpin_->value();
    req->maxIter = maxIterSpin_->value();
    req->designPressure = pressureSpin_->value();
    req->objective = static_cast<hx::Objective>(objectiveCombo_->currentIndex());
    return true;
}

bool MainWindow::collectGrid(hx::GridSpec* g, QString* error) {
    const std::vector<hx::TubeSize> all = db_.tubeSizes();
    g->tubes.clear();
    for (int i = 0; i < tubeList_->count() && i < static_cast<int>(all.size()); ++i)
        if (tubeList_->item(i)->checkState() == Qt::Checked) g->tubes.push_back(all[i]);
    g->tubePasses.clear();
    const int tubeP[4] = {1, 2, 4, 6};
    for (int i = 0; i < 4; ++i)
        if (tubePass_[i]->isChecked()) g->tubePasses.push_back(tubeP[i]);
    g->shellPasses.clear();
    for (int i = 0; i < 2; ++i)
        if (shellPass_[i]->isChecked()) g->shellPasses.push_back(i + 1);
    if (g->tubes.empty()) return *error = "Выберите хотя бы один типоразмер труб.", false;
    if (!parseList(lengthsEdit_->text(), &g->lengths)) return *error = "Неверный список длин.", false;
    if (!parseList(bafflesEdit_->text(), &g->baffleRatios)) return *error = "Неверный список шагов перегородок.", false;
    if (!parseList(cutsEdit_->text(), &g->baffleCuts, 0.01)) return *error = "Неверный список срезов.", false;
    if (!parseList(pitchEdit_->text(), &g->pitchRatios)) return *error = "Неверный список шагов труб.", false;
    for (double p : g->pitchRatios)
        if (p < 1.2) return *error = "Шаг труб должен быть не меньше 1.2·dн.", false;
    return true;
}

void MainWindow::updateGridSize() {
    if (!gridSizeLabel_ || !schemeCombo_) return;
    hx::GridSpec g;
    QString err;
    if (!collectGrid(&g, &err)) {
        gridSizeLabel_->setText("<span style='color:#b00020'>" + err + "</span>");
        return;
    }
    const auto scheme = static_cast<hx::FlowScheme>(schemeCombo_->currentIndex());
    QString txt = QString("<b>%1</b>").arg(g.size(scheme));
    if (scheme != hx::FlowScheme::MultiPass) txt += " (для 1-ходовой схемы ходы фиксированы: 1/1)";
    else if (g.passCombos(scheme).empty()) txt += " — нет допустимых сочетаний ходов (нужно трубных ≥ 2·межтрубных)";
    gridSizeLabel_->setText(txt);
}

void MainWindow::applyStream(StreamWidgets& w, const hx::StreamSpec& s) {
    int i = s.manual ? -1 : w.fluid->findText(QString::fromStdString(s.fluidName));
    if (i < 0) i = w.fluid->count() - 1;  // «Вручную»
    w.fluid->setCurrentIndex(i);
    w.flow->setValue(s.massFlow);
    w.tIn->setValue(s.tIn);
    w.tOut->setValue(s.tOut);
    w.dp->setValue(s.dpAllow / 1000.0);
    const int j = w.fouling->findText(QString::fromStdString(s.foulingName));
    if (j >= 0) w.fouling->setCurrentIndex(j);
    if (w.fluid->currentText() == kManual) {
        const hx::FluidProps p = s.manual ? s.manualProps : s.table.at(s.tMean());
        w.rho->setValue(p.rho);
        w.cp->setValue(p.cp / 1000.0);
        w.lambda->setValue(p.lambda);
        w.mu->setValue(p.mu * 1000.0);
    }
    refreshPropsDisplay(w);
}

void MainWindow::applyRequirements(const hx::DesignRequirements& r) {
    applyStream(hot_, r.hot);
    applyStream(cold_, r.cold);
    schemeCombo_->setCurrentIndex(static_cast<int>(r.scheme));
    tubeSideCombo_->setCurrentIndex(static_cast<int>(r.tubeSide));
    const int m = materialCombo_->findText(QString::fromStdString(r.material.name));
    if (m >= 0) materialCombo_->setCurrentIndex(m);
    autoColdOut_->setChecked(r.computeColdOutlet);
    cold_.tOut->setEnabled(!r.computeColdOutlet);
    marginSpin_->setValue(100.0 * r.minAreaMargin);
    tolSpin_->setValue(r.tolK);
    maxIterSpin_->setValue(r.maxIter);
    pressureSpin_->setValue(r.designPressure);
    objectiveCombo_->setCurrentIndex(static_cast<int>(r.objective));
}

// =============================================================================
// Расчёт
// =============================================================================
void MainWindow::onCheckInputs() {
    hx::DesignRequirements req;
    QString err;
    if (!collectRequirements(&req, &err)) {
        QMessageBox::warning(this, "Исходные данные", err);
        return;
    }
    const hx::ThermalDuty d = hx::computeDuty(req);
    dutyView_->setHtml(ser::dutyHtml(req, d));
    if (req.computeColdOutlet && d.tColdOut > 0) {
        cold_.tOut->blockSignals(true);
        cold_.tOut->setValue(d.tColdOut);
        cold_.tOut->blockSignals(false);
    }
    statusLabel_->setText(d.ok ? QString("Q = %1 кВт, Δtлог = %2 К").arg(d.Q / 1e3, 0, 'f', 1).arg(d.lmtd, 0, 'f', 2)
                               : QString("Исходные данные некорректны"));
}

void MainWindow::onRunDesign() {
    if (thread_) return;  // расчёт уже идёт
    DesignJob job;
    QString err;
    if (!collectRequirements(&job.req, &err) || !collectGrid(&job.grid, &err)) {
        QMessageBox::warning(this, "Подбор", err);
        return;
    }
    const hx::ThermalDuty d = hx::computeDuty(job.req);
    dutyView_->setHtml(ser::dutyHtml(job.req, d));
    if (!d.ok) {
        tabs_->setCurrentIndex(0);
        QMessageBox::warning(this, "Подбор", "Исходные данные физически несостоятельны — см. вкладку «Исходные данные».");
        return;
    }
    if (job.grid.size(job.req.scheme) == 0) {
        QMessageBox::warning(this, "Подбор", "Сетка вариантов пуста.");
        return;
    }
    job.method = static_cast<SearchMethod>(methodCombo_->currentIndex());
    job.threads = threadsSpin_->value();
    job.ga.population = gaPopSpin_->value();
    job.ga.generations = gaGenSpin_->value();
    lastReq_ = job.req;
    lastMethod_ = methodCombo_->currentText();

    // Рабочий объект переносится в отдельный поток; связь — через сигналы/слоты (queued connection)
    thread_ = new QThread(this);
    worker_ = new DesignWorker(job);
    worker_->moveToThread(thread_);
    connect(thread_, &QThread::started, worker_, &DesignWorker::process);
    connect(worker_, &DesignWorker::finished, this, &MainWindow::onDesignFinished);
    connect(worker_, &DesignWorker::finished, thread_, &QThread::quit);
    connect(thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);

    progress_->setRange(0, std::max(1, worker_->totalWork()));
    progress_->setValue(0);
    setBusy(true);
    statusLabel_->setText(QString("Расчёт: %1 вариантов, потоков OpenMP: %2…")
                              .arg(job.grid.size(job.req.scheme)).arg(job.threads));
    thread_->start();
    progressTimer_->start();
}

void MainWindow::onCancelDesign() {
    if (worker_) worker_->cancel();
}

void MainWindow::onProgressTimer() {
    if (worker_) progress_->setValue(std::min(worker_->progress(), progress_->maximum()));
}

void MainWindow::setBusy(bool busy) {
    runButton_->setEnabled(!busy);
    cancelButton_->setEnabled(busy);
    if (busy) QApplication::setOverrideCursor(Qt::BusyCursor);
    else QApplication::restoreOverrideCursor();
}

void MainWindow::onDesignFinished(std::shared_ptr<DesignOutput> out) {
    progressTimer_->stop();
    progress_->setValue(progress_->maximum());
    worker_ = nullptr;  // удалятся через deleteLater после завершения потока
    thread_ = nullptr;
    setBusy(false);

    last_ = out;
    if (!out->duty.ok) {
        QMessageBox::warning(this, "Подбор", "Исходные данные некорректны.");
        return;
    }
    const hx::SearchResult& sr = out->primary();
    selectedIndex_ = sr.best;

    QString summary = out->cancelled ? "<b style='color:#9a6700'>Расчёт прерван пользователем.</b> " : QString();
    if (out->hasBrute)
        summary += QString("<b>Полный перебор:</b> %1 вариантов за %2 с (%3 потоков OpenMP), допустимых %4. ")
                       .arg(out->brute.evaluations).arg(out->brute.seconds, 0, 'f', 3)
                       .arg(out->brute.threads).arg(out->brute.feasibleCount);
    if (out->hasGa) {
        summary += QString("<b>Генетический алгоритм:</b> %1 расчётов за %2 с")
                       .arg(out->ga.evaluations).arg(out->ga.seconds, 0, 'f', 3);
        if (out->ga.best >= 0) summary += QString(", лучшая площадь %1 м²").arg(out->ga.all[out->ga.best].areaActual, 0, 'f', 2);
        if (out->hasBrute && out->brute.best >= 0 && out->ga.best >= 0) {
            const double gap = out->ga.all[out->ga.best].objectiveValue(lastReq_.objective) /
                                   out->brute.all[out->brute.best].objectiveValue(lastReq_.objective) - 1.0;
            summary += QString(" (отклонение от глобального оптимума %1%, расчётов в %2 раз меньше)")
                           .arg(100 * gap, 0, 'f', 1)
                           .arg(double(out->brute.evaluations) / std::max(1, out->ga.evaluations), 0, 'f', 0);
        }
        summary += ". ";
    }
    if (sr.best < 0) summary += "<br><b style='color:#b00020'>Допустимых вариантов не найдено.</b> "
                                "Расширьте сетку, увеличьте допустимые ΔP или включите показ недопустимых вариантов.";
    else summary += "<br>Лучший вариант выделен; выберите любую строку, чтобы увидеть его спецификацию.";
    summaryLabel_->setText(summary);

    fillResultsTable();

    // Парето-фронт
    QVector<ParetoPlot::Point> pts;
    std::vector<char> onFront(sr.all.size(), 0);
    for (int i : sr.pareto) onFront[i] = 1;
    for (int i = 0; i < static_cast<int>(sr.all.size()); ++i)
        if (sr.all[i].feasible) pts.push_back({sr.all[i].areaActual, sr.all[i].pumpingPower, i, onFront[i] != 0});
    pareto_->setData(pts, sr.best, sr.best);

    if (sr.best >= 0) {
        selectResult(sr.best);
        const hx::DesignResult& b = sr.all[sr.best];
        statusLabel_->setText(QString("Итераций: %1 | невязка: %2 | вариантов: %3 (допустимых %4) | потоков: %5 | время: %6 с")
                                  .arg(b.iterations).arg(b.residual, 0, 'e', 2).arg(sr.evaluations)
                                  .arg(sr.feasibleCount).arg(sr.threads).arg(sr.seconds, 0, 'f', 3));
    } else {
        statusLabel_->setText("Допустимых вариантов не найдено");
    }
    saveButton_->setEnabled(sr.best >= 0);
    tabs_->setCurrentIndex(2);
}

// =============================================================================
// Результаты
// =============================================================================
void MainWindow::fillResultsTable() {
    const QStringList headers = {"№",  "Статус", "Трубы", "n", "Ходы т/м", "L, м", "D, мм", "B, мм", "Срез, %", "t/d",
                                 "K, Вт/(м²·К)", "A факт., м²", "Запас A, %", "ΔPт, кПа", "ΔPм, кПа", "N прок., Вт",
                                 "Масса, кг", "Итер.", "Причина отклонения"};
    resultsTable_->setSortingEnabled(false);
    resultsTable_->clear();
    resultsTable_->setColumnCount(headers.size());
    resultsTable_->setHorizontalHeaderLabels(headers);
    resultsTable_->setRowCount(0);
    if (!last_) return;
    const hx::SearchResult& sr = last_->primary();
    const hx::Objective obj = lastReq_.objective;

    // Сортировка: допустимые по критерию, затем недопустимые
    std::vector<int> order;
    for (int i = 0; i < static_cast<int>(sr.all.size()); ++i)
        if (sr.all[i].feasible || (showInfeasible_->isChecked() && sr.all[i].converged)) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const auto& ra = sr.all[a];
        const auto& rb = sr.all[b];
        if (ra.feasible != rb.feasible) return ra.feasible;
        return ra.objectiveValue(obj) < rb.objectiveValue(obj);
    });
    const int maxRows = 500;
    if (static_cast<int>(order.size()) > maxRows) order.resize(maxRows);

    resultsTable_->setRowCount(static_cast<int>(order.size()));
    for (int row = 0; row < static_cast<int>(order.size()); ++row) {
        const hx::DesignResult& r = sr.all[order[row]];
        auto* rank = new QTableWidgetItem;
        rank->setData(Qt::DisplayRole, row + 1);
        rank->setData(Qt::UserRole, order[row]);  // индекс в SearchResult::all
        resultsTable_->setItem(row, 0, rank);
        resultsTable_->setItem(row, 1, new QTableWidgetItem(r.feasible ? "✔ допустим" : "✘"));
        resultsTable_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(r.c.tube.label)));
        resultsTable_->setItem(row, 3, numItem(r.nTubes, 0));
        resultsTable_->setItem(row, 4, new QTableWidgetItem(QString("%1/%2").arg(r.c.tubePasses).arg(r.c.shellPasses)));
        resultsTable_->setItem(row, 5, numItem(r.c.length, 2));
        resultsTable_->setItem(row, 6, numItem(r.shellD * 1000, 0));
        resultsTable_->setItem(row, 7, numItem(r.baffleSpacing * 1000, 0));
        resultsTable_->setItem(row, 8, numItem(r.c.baffleCut * 100, 0));
        resultsTable_->setItem(row, 9, numItem(r.c.pitchRatio, 2));
        resultsTable_->setItem(row, 10, numItem(r.K, 1));
        resultsTable_->setItem(row, 11, numItem(r.areaActual, 2));
        resultsTable_->setItem(row, 12, numItem(100 * r.areaMargin, 1));
        resultsTable_->setItem(row, 13, numItem(r.dpTube / 1e3, 2));
        resultsTable_->setItem(row, 14, numItem(r.dpShell / 1e3, 2));
        resultsTable_->setItem(row, 15, numItem(r.pumpingPower, 1));
        resultsTable_->setItem(row, 16, numItem(r.tubeMass, 0));
        resultsTable_->setItem(row, 17, numItem(r.iterations, 0));
        resultsTable_->setItem(row, 18, new QTableWidgetItem(QString::fromStdString(r.failReason)));
        if (order[row] == sr.best)
            for (int c = 0; c < headers.size(); ++c) resultsTable_->item(row, c)->setBackground(QColor(220, 245, 225));
        else if (!r.feasible)
            for (int c = 0; c < headers.size(); ++c) resultsTable_->item(row, c)->setForeground(QColor(150, 60, 60));
    }
    // ширина колонок — по содержимому (пересчитывается и когда вкладка станет видимой)
    resultsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    resultsTable_->horizontalHeader()->setStretchLastSection(true);
    resultsTable_->setSortingEnabled(true);
}

void MainWindow::selectResult(int index) {
    if (!last_) return;
    const hx::SearchResult& sr = last_->primary();
    if (index < 0 || index >= static_cast<int>(sr.all.size())) return;
    selectedIndex_ = index;
    showDesign(lastReq_, last_->duty, sr.all[index]);
    pareto_->setSelected(index);
    // выделяем строку таблицы, если она там есть
    for (int row = 0; row < resultsTable_->rowCount(); ++row) {
        if (resultsTable_->item(row, 0)->data(Qt::UserRole).toInt() == index) {
            resultsTable_->blockSignals(true);
            resultsTable_->selectRow(row);
            resultsTable_->blockSignals(false);
            resultsTable_->scrollToItem(resultsTable_->item(row, 0));
            break;
        }
    }
}

void MainWindow::onResultSelectionChanged() {
    const QList<QTableWidgetItem*> sel = resultsTable_->selectedItems();
    if (sel.isEmpty()) return;
    const int row = sel.first()->row();
    selectResult(resultsTable_->item(row, 0)->data(Qt::UserRole).toInt());
}

void MainWindow::onParetoPointClicked(int index) {
    selectResult(index);
    tabs_->setCurrentIndex(2);
}

void MainWindow::onShowInfeasibleToggled(bool) {
    fillResultsTable();
    if (selectedIndex_ >= 0) selectResult(selectedIndex_);
}

void MainWindow::showDesign(const hx::DesignRequirements& req, const hx::ThermalDuty& duty, const hx::DesignResult& r) {
    lastSpecHtml_ = ser::specificationHtml(req, duty, r);
    specView_->setHtml(lastSpecHtml_);
    iterTable_->setRowCount(static_cast<int>(r.residualHistory.size()));
    for (int i = 0; i < static_cast<int>(r.residualHistory.size()); ++i) {
        iterTable_->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
        iterTable_->setItem(i, 1, new QTableWidgetItem(QString::number(r.residualHistory[i], 'e', 3)));
    }
}

void MainWindow::onSaveCalculation() {
    if (!last_ || selectedIndex_ < 0) return;
    const hx::SearchResult& sr = last_->primary();
    const hx::DesignResult& r = sr.all[selectedIndex_];
    bool ok = false;
    const QString title = QInputDialog::getText(
        this, "Сохранение расчёта", "Название варианта:", QLineEdit::Normal,
        QString("%1 → %2, %3")
            .arg(QString::fromStdString(lastReq_.hot.fluidName), QString::fromStdString(lastReq_.cold.fluidName),
                 QDateTime::currentDateTime().toString("dd.MM HH:mm")),
        &ok);
    if (!ok) return;
    QString err;
    const int id = db_.saveCalculation(title, lastMethod_, lastReq_, last_->duty, r, sr, &err);
    if (id < 0) {
        QMessageBox::warning(this, "Сохранение", "Ошибка БД: " + err);
        return;
    }
    statusBar()->showMessage(QString("Расчёт сохранён в БД (id = %1)").arg(id), 5000);
    refreshHistory();
}

void MainWindow::onExportSpecification() {
    if (lastSpecHtml_.isEmpty()) {
        QMessageBox::information(this, "Экспорт", "Сначала выполните подбор или загрузите расчёт.");
        return;
    }
    const QString fn = QFileDialog::getSaveFileName(this, "Экспорт спецификации", "specification.html",
                                                    "HTML (*.html);;Текст (*.txt)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Экспорт", "Не удалось записать файл.");
        return;
    }
    const QString content = fn.endsWith(".txt", Qt::CaseInsensitive)
                                ? specView_->toPlainText()
                                : "<html><head><meta charset='utf-8'></head><body>" + lastSpecHtml_ + "</body></html>";
    f.write(content.toUtf8());
}

// =============================================================================
// История расчётов
// =============================================================================
void MainWindow::refreshHistory() {
    historyModel_->setQuery(
        "SELECT id, created_at, title, hot_fluid, cold_fluid, round(duty_kw, 1), method, tube_label, n_tubes, "
        "tube_passes || '/' || shell_passes, round(length_m, 2), round(shell_d_m * 1000), round(area_act_m2, 2), "
        "round(area_margin * 100, 1), round(dp_tube_margin * 100, 1), round(dp_shell_margin * 100, 1), iterations, "
        "threads, round(calc_time_s, 3) FROM calculations ORDER BY id DESC",
        db_.connection());
    const QStringList h = {"ID", "Дата", "Название", "Горячий", "Холодный", "Q, кВт", "Метод", "Трубы", "n",
                           "Ходы", "L, м", "D, мм", "A, м²", "Запас A, %", "Запас ΔPт, %", "Запас ΔPм, %",
                           "Итер.", "Потоков", "Время, с"};
    for (int i = 0; i < h.size(); ++i) historyModel_->setHeaderData(i, Qt::Horizontal, h[i]);
    historyView_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    historyView_->horizontalHeader()->setStretchLastSection(true);
}

QList<int> MainWindow::selectedHistoryIds() const {
    QList<int> ids;
    for (const QModelIndex& idx : historyView_->selectionModel()->selectedRows(0))
        ids << historyModel_->data(idx).toInt();
    return ids;
}

void MainWindow::onLoadCalculation() {
    const QList<int> ids = selectedHistoryIds();
    if (ids.isEmpty()) return;
    QJsonObject in, out;
    QString title;
    if (!db_.loadCalculation(ids.first(), &in, &out, &title)) {
        QMessageBox::warning(this, "Загрузка", "Расчёт не найден.");
        return;
    }
    const hx::DesignRequirements req = ser::requirementsFromJson(in);
    const hx::DesignResult r = ser::resultFromJson(out);
    applyRequirements(req);
    const hx::ThermalDuty duty = hx::computeDuty(req);
    dutyView_->setHtml(ser::dutyHtml(req, duty));

    last_.reset();
    selectedIndex_ = -1;
    fillResultsTable();
    pareto_->clear();
    showDesign(req, duty, r);
    saveButton_->setEnabled(false);
    summaryLabel_->setText(QString("Загружен сохранённый расчёт <b>#%1 «%2»</b>. Чтобы пересчитать — нажмите F5.")
                               .arg(ids.first()).arg(title));
    statusLabel_->setText(QString("Загружен расчёт #%1 | итераций: %2 | невязка: %3")
                              .arg(ids.first()).arg(r.iterations).arg(r.residual, 0, 'e', 2));
    tabs_->setCurrentIndex(2);
}

void MainWindow::onCompareCalculations() {
    const QList<int> ids = selectedHistoryIds();
    if (ids.isEmpty()) {
        QMessageBox::information(this, "Сравнение", "Выделите в таблице один или несколько расчётов.");
        return;
    }
    ComparisonDialog dlg(ids, this);
    dlg.exec();
}

void MainWindow::onDeleteCalculation() {
    const QList<int> ids = selectedHistoryIds();
    if (ids.isEmpty()) return;
    if (QMessageBox::question(this, "Удаление", QString("Удалить выбранные расчёты (%1)?").arg(ids.size())) !=
        QMessageBox::Yes)
        return;
    for (int id : ids) db_.deleteCalculation(id);
    refreshHistory();
}

// =============================================================================
// Справочники
// =============================================================================
void MainWindow::onReferenceAdd() {
    QSqlTableModel* m = refModels_.value(refTabs_->currentIndex());
    if (m) m->insertRow(m->rowCount());
}

void MainWindow::onReferenceRemove() {
    QSqlTableModel* m = refModels_.value(refTabs_->currentIndex());
    auto* view = qobject_cast<QTableView*>(refTabs_->currentWidget());
    if (!m || !view) return;
    const QModelIndexList rows = view->selectionModel()->selectedRows();
    const QModelIndex cur = view->currentIndex();
    if (!rows.isEmpty()) {
        for (const QModelIndex& r : rows) m->removeRow(r.row());
    } else if (cur.isValid()) {
        m->removeRow(cur.row());
    }
}

void MainWindow::onReferenceSubmit() {
    QSqlTableModel* m = refModels_.value(refTabs_->currentIndex());
    if (!m) return;
    if (!m->submitAll()) {
        QMessageBox::warning(this, "Справочники", "Ошибка сохранения: " + m->lastError().text());
        return;
    }
    reloadReferenceCombos();
    statusBar()->showMessage("Справочник сохранён", 3000);
}

void MainWindow::onReferenceRevert() {
    QSqlTableModel* m = refModels_.value(refTabs_->currentIndex());
    if (m) m->revertAll();
}

void MainWindow::onRestoreDefaults() {
    QString err;
    if (!db_.restoreDefaults(&err)) {
        QMessageBox::warning(this, "Справочники", err);
        return;
    }
    for (QSqlTableModel* m : refModels_) m->select();
    reloadReferenceCombos();
}

// =============================================================================
// Прочее
// =============================================================================
void MainWindow::onBenchmark() {
    hx::DesignRequirements req;
    hx::GridSpec grid;
    QString err;
    if (!collectRequirements(&req, &err) || !collectGrid(&grid, &err)) {
        QMessageBox::warning(this, "Замер", err);
        return;
    }
    BenchmarkDialog dlg(req, grid, this);
    dlg.exec();
}

void MainWindow::onExampleWater() {
    // Охлаждение воды 90 → 50 °C оборотной водой 15 °C (t2'' — из баланса)
    auto set = [](StreamWidgets& w, const QString& fluid, double m, double t1, double t2, double dp, const QString& foul) {
        const int i = w.fluid->findText(fluid);
        if (i >= 0) w.fluid->setCurrentIndex(i);
        w.flow->setValue(m);
        w.tIn->setValue(t1);
        w.tOut->setValue(t2);
        w.dp->setValue(dp);
        const int j = w.fouling->findText(foul);
        if (j >= 0) w.fouling->setCurrentIndex(j);
    };
    set(hot_, "Вода", 10.0, 90.0, 50.0, 60.0, "Вода оборотная (хорошего качества)");
    set(cold_, "Вода", 15.0, 15.0, 41.7, 60.0, "Вода оборотная (среднего качества)");
    autoColdOut_->setChecked(true);
    schemeCombo_->setCurrentIndex(2);
    tubeSideCombo_->setCurrentIndex(1);
    onCheckInputs();
}

void MainWindow::onExampleOil() {
    auto set = [](StreamWidgets& w, const QString& fluid, double m, double t1, double t2, double dp, const QString& foul) {
        const int i = w.fluid->findText(fluid);
        if (i >= 0) w.fluid->setCurrentIndex(i);
        w.flow->setValue(m);
        w.tIn->setValue(t1);
        w.tOut->setValue(t2);
        w.dp->setValue(dp);
        const int j = w.fouling->findText(foul);
        if (j >= 0) w.fouling->setCurrentIndex(j);
    };
    set(hot_, "Масло трансформаторное", 6.0, 80.0, 45.0, 80.0, "Масла");
    set(cold_, "Вода", 8.6, 20.0, 30.0, 50.0, "Вода оборотная (среднего качества)");
    autoColdOut_->setChecked(false);
    schemeCombo_->setCurrentIndex(2);
    tubeSideCombo_->setCurrentIndex(1);
    onCheckInputs();
}

void MainWindow::onAbout() {
    QMessageBox::about(this, "О программе",
                       "<h3>Проектный расчёт кожухотрубного теплообменника</h3>"
                       "<p>C++17, Qt Widgets, OpenMP, SQLite (Qt SQL).</p>"
                       "<p>Тепловой баланс, Δt<sub>лог</sub> с поправкой F, критериальные уравнения ПАХТ "
                       "(Диттус–Болтер, Гнилинский, Зидер–Тейт; Керн для межтрубного), итерационный подбор "
                       "геометрии, параллельный перебор и генетический алгоритм, Парето-фронт.</p>"
                       "<p>БД: " + db_.path() + "</p>");
}
