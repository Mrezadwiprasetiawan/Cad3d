#include <app/LoadingSession.h>

#include <ui/View.h>

#include <QThread>
#include <QTimer>

namespace app {

LoadingSession::LoadingSession(int minimumMs, QObject* parent)
    : ui::Session(parent), minimumMs_(minimumMs), timer_(new QTimer(this)) {
    timer_->setSingleShot(true);
    connect(timer_, &QTimer::timeout, this, [this] {
        timerDone_ = true;
        tryFinish();
    });
}

LoadingSession::~LoadingSession() {
    if (thread_) {
        thread_->disconnect();
        thread_->wait();
        delete thread_;
    }
}

void LoadingSession::onEnter() {
    view()->setBusy(true);
    timerDone_ = minimumMs_ <= 0;
    if (!timerDone_)
        timer_->start(minimumMs_);

    result_ = std::make_shared<Language::Prepared>();
    const QString dir = Language::directory();
    const QString wanted = Language::savedId();
    auto result = result_;
    thread_ = QThread::create([result, dir, wanted] { *result = Language::prepare(dir, wanted); });
    connect(thread_, &QThread::finished, this, [this] {
        Language::instance().install(std::move(*result_));
        loaded_ = true;
        tryFinish();
    });
    thread_->start();
}

void LoadingSession::onLeave() {
    timer_->stop();
    view()->setBusy(false);
}

void LoadingSession::tryFinish() {
    if (loaded_ && timerDone_)
        finish();
}

}  // namespace app
