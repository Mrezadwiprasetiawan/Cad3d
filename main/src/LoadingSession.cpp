#include <app/LoadingSession.h>

#include <ui/View.h>

#include <QTimer>

namespace app {

LoadingSession::LoadingSession(int durationMs, QObject* parent)
    : ui::Session(parent), durationMs_(durationMs), timer_(new QTimer(this)) {
    timer_->setSingleShot(true);
    connect(timer_, &QTimer::timeout, this, [this] { finish(); });
}

void LoadingSession::onEnter() {
    view()->setBusy(true);
    timer_->start(durationMs_);
}

void LoadingSession::onLeave() {
    timer_->stop();
    view()->setBusy(false);
}

}  // namespace app
