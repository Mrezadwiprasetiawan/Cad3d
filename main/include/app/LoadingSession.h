#pragma once

#include <ui/Session.h>

class QTimer;

namespace app {

class LoadingSession : public ui::Session {
    Q_OBJECT

public:
    explicit LoadingSession(int durationMs = 1000, QObject* parent = nullptr);

protected:
    void onEnter() override;
    void onLeave() override;

private:
    int durationMs_;
    QTimer* timer_;
};

}  // namespace app
