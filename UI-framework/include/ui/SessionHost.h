#pragma once

#include <QWidget>

#include <deque>
#include <vector>
#include <type_traits>
#include <utility>

#include <ui/Session.h>

class QCloseEvent;
class QStackedLayout;

namespace ui {

class SessionHost : public QWidget {
    Q_OBJECT

public:
    explicit SessionHost(QWidget* parent = nullptr);

    template <class S, class... Args>
    S* emplace(Args&&... args) {
        static_assert(std::is_base_of_v<Session, S>, "S must derive from ui::Session");
        auto* session = new S(std::forward<Args>(args)...);
        enqueue(session);
        return session;
    }

    void enqueue(Session* session);
    void push(Session* session);
    void start();

    Session* current() const { return current_; }

signals:
    void sessionChanged(ui::Session* current);
    void allFinished();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void advance();
    void attach(Session* session);
    void enterSession(Session* session);

    QStackedLayout* stack_;
    std::deque<Session*> pending_;
    std::vector<Session*> suspended_;
    Session* current_ = nullptr;
    bool started_ = false;
};

}  // namespace ui
