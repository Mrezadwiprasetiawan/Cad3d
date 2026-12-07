#pragma once

#include <QObject>

#include <atomic>
#include <functional>
#include <thread>

#include <cad/geometry_api.h>

class QTimer;

namespace app {

class Evaluator : public QObject {
    Q_OBJECT

public:
    using Function = std::function<cad::EvalResult(const cad::Document&, const cad::EvalOptions&)>;

    explicit Evaluator(Function function = &cad::build, QObject* parent = nullptr);
    ~Evaluator() override;

    void setDebounceMs(int ms);

    void request(const cad::Document& document);
    void requestNow(const cad::Document& document);

    bool isBusy() const { return running_; }
    const cad::EvalResult& result() const { return result_; }

signals:
    void started();
    void evaluated();

private:
    void onTimeout();
    void start();
    void onDone(cad::EvalResult result);

    Function function_;
    QTimer* timer_;
    cad::Document pending_;
    bool hasPending_ = false;
    bool running_ = false;
    std::atomic<bool> cancel_{false};
    std::thread worker_;
    cad::EvalResult result_;
};

}  // namespace app
