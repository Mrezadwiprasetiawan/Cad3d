#pragma once

#include <ui/Session.h>

#include <app/Language.h>

#include <memory>

class QTimer;
class QThread;

namespace app {

class LoadingSession : public ui::Session {
    Q_OBJECT

public:
    explicit LoadingSession(int minimumMs = 400, QObject* parent = nullptr);
    ~LoadingSession() override;

    bool isLoaded() const { return loaded_; }

protected:
    void onEnter() override;
    void onLeave() override;

private:
    void tryFinish();

    int minimumMs_;
    QTimer* timer_;
    QThread* thread_ = nullptr;
    std::shared_ptr<Language::Prepared> result_;
    bool timerDone_ = false;
    bool loaded_ = false;
};

}  // namespace app
