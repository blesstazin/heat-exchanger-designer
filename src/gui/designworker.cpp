#include "designworker.h"

DesignWorker::DesignWorker(DesignJob job, QObject* parent) : QObject(parent), job_(std::move(job)) {
    total_ = 0;
    if (job_.method != SearchMethod::Genetic) total_ += static_cast<int>(job_.grid.size(job_.req.scheme));
    if (job_.method != SearchMethod::BruteForce) total_ += job_.ga.population * job_.ga.generations;
}

void DesignWorker::process() {
    auto out = std::make_shared<DesignOutput>();
    out->duty = hx::computeDuty(job_.req);
    if (!out->duty.ok) {
        emit finished(out);
        return;
    }
    // Контекст держит указатель на job_.req — объект живёт до конца process()
    const hx::DesignContext ctx = hx::DesignContext::make(job_.req, out->duty);

    if (job_.method != SearchMethod::Genetic) {
        const std::vector<hx::Candidate> cands = job_.grid.build(job_.req.scheme);
        out->brute = hx::bruteForceSearch(ctx, cands, job_.threads, &progress_, &cancel_);
        out->hasBrute = true;
    }
    if (job_.method != SearchMethod::BruteForce && !cancel_.load()) {
        out->ga = hx::geneticSearch(ctx, job_.grid, job_.ga, job_.threads, &progress_, &cancel_);
        out->hasGa = true;
    }
    out->cancelled = cancel_.load();
    emit finished(out);
}
