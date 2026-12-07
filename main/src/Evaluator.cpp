#include <app/Evaluator.h>

#include <QMetaObject>
#include <QTimer>

#include <memory>
#include <utility>

namespace app {

Evaluator::Evaluator(Function function, QObject* parent)
    : QObject(parent), function_(std::move(function)), timer_(new QTimer(this)) {
    timer_->setSingleShot(true);
    timer_->setInterval(250);
    connect(timer_, &QTimer::timeout, this, &Evaluator::onTimeout);
}

Evaluator::~Evaluator() {
    cancel_ = true;
    if (worker_.joinable())
        worker_.join();
}

void Evaluator::setDebounceMs(int ms) {
    timer_->setInterval(ms);
}

void Evaluator::request(const cad::Document& document) {
    pending_ = document;
    hasPending_ = true;
    if (running_)
        cancel_ = true;
    timer_->start();
}

void Evaluator::requestNow(const cad::Document& document) {
    pending_ = document;
    hasPending_ = true;
    timer_->stop();
    if (running_)
        cancel_ = true;
    else
        start();
}

void Evaluator::onTimeout() {
    if (!running_)
        start();
}

void Evaluator::start() {
    if (worker_.joinable())
        worker_.join();

    cad::Document document = std::move(pending_);
    pending_ = {};
    hasPending_ = false;
    running_ = true;
    cancel_ = false;
    emit started();

    worker_ = std::thread([this, document = std::move(document)] {
        cad::EvalOptions options;
        options.cancel = &cancel_;

        auto result = std::make_shared<cad::EvalResult>();
        try {
            *result = function_(document, options);
        } catch (const std::exception& e) {
            result->diagnostics.push_back({cad::Severity::Error, -1, e.what()});
        } catch (...) {
            result->diagnostics.push_back({cad::Severity::Error, -1, "kesalahan tidak dikenal"});
        }

        QMetaObject::invokeMethod(
            this, [this, result] { onDone(std::move(*result)); }, Qt::QueuedConnection);
    });
}

void Evaluator::onDone(cad::EvalResult result) {
    running_ = false;
    if (worker_.joinable())
        worker_.join();

    if (hasPending_) {
        if (!timer_->isActive())
            start();
        return;
    }

    result_ = std::move(result);
    emit evaluated();
}

}  // namespace app
