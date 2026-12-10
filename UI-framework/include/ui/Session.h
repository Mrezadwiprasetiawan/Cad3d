#pragma once

#include <QObject>
#include <QPointer>

namespace ui {

class View;

class Session : public QObject {
    Q_OBJECT

public:
    explicit Session(QObject* parent = nullptr);
    ~Session() override;

    View* view() const { return view_; }
    bool isActive() const { return active_; }

    virtual bool canClose() { return true; }

signals:
    void finished();
    void pushRequested(ui::Session* session);

protected:
    virtual void onEnter() {}
    virtual void onLeave() {}

    void finish();
    void push(Session* session);

private:
    friend class SessionHost;

    void enter();
    void leave();

    QPointer<View> view_;
    bool active_ = false;
};

}  // namespace ui
