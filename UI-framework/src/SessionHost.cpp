#include <ui/SessionHost.h>
#include <ui/View.h>

#include <QCloseEvent>
#include <QStackedLayout>

namespace ui {

SessionHost::SessionHost(QWidget* parent)
    : QWidget(parent), stack_(new QStackedLayout(this)) {
    stack_->setContentsMargins(0, 0, 0, 0);
}

void SessionHost::enqueue(Session* session) {
    session->setParent(this);
    pending_.push_back(session);
    connect(session, &Session::finished, this,
            [this, session] {
                if (session == current_)
                    advance();
            },
            Qt::QueuedConnection);
}

void SessionHost::closeEvent(QCloseEvent* event) {
    if (current_ && !current_->canClose()) {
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

    if (pending_.empty()) {
        emit sessionChanged(nullptr);
        emit allFinished();
        return;
    }

    Session* next = pending_.front();
    pending_.pop_front();
    current_ = next;
    stack_->addWidget(next->view());
    stack_->setCurrentWidget(next->view());
    next->enter();
    emit sessionChanged(next);
}

}  // namespace ui
