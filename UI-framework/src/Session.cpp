#include <ui/Session.h>
#include <ui/View.h>

namespace ui {

Session::Session(QObject* parent) : QObject(parent), view_(new View) {}

Session::~Session() {
    delete view_.data();
}

void Session::finish() {
    if (active_)
        emit finished();
}

void Session::push(Session* session) {
    if (active_ && session)
        emit pushRequested(session);
    else
        delete session;
}

void Session::enter() {
    active_ = true;
    onEnter();
}

void Session::leave() {
    active_ = false;
    onLeave();
}

}  // namespace ui
