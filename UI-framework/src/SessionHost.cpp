#include <ui/SessionHost.h>
#include <ui/View.h>

#include <QCloseEvent>
#include <QStackedLayout>

namespace ui {

SessionHost::SessionHost(QWidget* parent)
    : QWidget(parent), stack_(new QStackedLayout(this)) {
    stack_->setContentsMargins(0, 0, 0, 0);
}

void SessionHost::attach(Session* session) {
    session->setParent(this);
    connect(session, &Session::finished, this,
            [this, session] {
                if (session == current_)
                    advance();
            },
            Qt::QueuedConnection);
    connect(session, &Session::pushRequested, this,
            [this, session](Session* pushed) {
                if (session == current_)
                    push(pushed);
                else
                    delete pushed;
            },
            Qt::QueuedConnection);
}

void SessionHost::enqueue(Session* session) {
    attach(session);
    pending_.push_back(session);
}

void SessionHost::push(Session* session) {
    if (!current_) {
        delete session;
        return;
    }
    attach(session);
    Session* old = current_;
    old->leave();
    suspended_.push_back(old);
    current_ = session;
    enterSession(session);
    emit sessionChanged(session);
}

void SessionHost::enterSession(Session* session) {
    if (stack_->indexOf(session->view()) < 0)
        stack_->addWidget(session->view());
    stack_->setCurrentWidget(session->view());
    session->enter();
}

void SessionHost::closeEvent(QCloseEvent* event) {
    bool allowed = !current_ || current_->canClose();
    for (auto it = suspended_.rbegin(); allowed && it != suspended_.rend(); ++it)
        allowed = (*it)->canClose();
    if (!allowed) {
        event->ignore();
        return;
    }
    QWidget::closeEvent(event);
}

void SessionHost::start() {
    if (started_)
        return;
    started_ = true;
    advance();
}

void SessionHost::advance() {
    if (current_) {
        Session* old = current_;
        current_ = nullptr;
        old->leave();
        old->view()->hide();
        stack_->removeWidget(old->view());
        old->deleteLater();
    }

    if (!suspended_.empty()) {
        Session* resumed = suspended_.back();
        suspended_.pop_back();
        current_ = resumed;
        enterSession(resumed);
        emit sessionChanged(resumed);
        return;
    }

    if (pending_.empty()) {
        emit sessionChanged(nullptr);
        emit allFinished();
        return;
    }

    Session* next = pending_.front();
    pending_.pop_front();
    current_ = next;
    enterSession(next);
    emit sessionChanged(next);
}

}  // namespace ui
