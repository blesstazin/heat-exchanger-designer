// Фоновый расчёт: объект-исполнитель живёт в отдельном QThread,
// внутри которого ядро распараллеливает перебор через OpenMP.
#pragma once

#include <QObject>
#include <atomic>
#include <memory>

#include "optimizer.h"

enum class SearchMethod { BruteForce = 0, Genetic = 1, Both = 2 };

struct DesignJob {
    hx::DesignRequirements req;
    hx::GridSpec grid;
    SearchMethod method = SearchMethod::BruteForce;
    hx::GAOptions ga;
    int threads = 1;
};

struct DesignOutput {
    hx::ThermalDuty duty;
    bool hasBrute = false, hasGa = false;
    hx::SearchResult brute, ga;
    bool cancelled = false;
    // основной результат для отображения
    const hx::SearchResult& primary() const { return hasBrute ? brute : ga; }
};

Q_DECLARE_METATYPE(std::shared_ptr<DesignOutput>)

class DesignWorker : public QObject {
    Q_OBJECT
public:
    explicit DesignWorker(DesignJob job, QObject* parent = nullptr);

    int totalWork() const { return total_; }
    int progress() const { return progress_.load(); }  // потокобезопасно (std::atomic)
    void cancel() { cancel_.store(true); }

public slots:
    void process();  // запускается сигналом QThread::started

signals:
    void finished(std::shared_ptr<DesignOutput> output);

private:
    DesignJob job_;
    int total_ = 0;
    std::atomic<int> progress_{0};
    std::atomic<bool> cancel_{false};
};
