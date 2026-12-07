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

protected:
    virtual void onEnter() {}
    virtual void onLeave() {}

    void finish();

private:
    friend class SessionHost;

    void enter();
    void leave();

    QPointer<View> view_;
    bool active_ = false;
};

}  // namespace ui
