#include <ui/Session.h>
#include <ui/SessionHost.h>
#include <ui/View.h>

#include <QApplication>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QPointer>
#include <QThread>
#include <QTimer>

#include <cstdio>
#include <functional>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

class Probe : public ui::Session {
public:
    Probe(QString name, std::vector<QString>& log, int finishAfterMs)
        : name_(std::move(name)), log_(log), finishAfterMs_(finishAfterMs) {}

    void done() { finish(); }

protected:
    void onEnter() override {
        log_.push_back(name_ + QStringLiteral(":enter"));
        if (finishAfterMs_ == 0)
            finish();
        else if (finishAfterMs_ > 0)
            QTimer::singleShot(finishAfterMs_, this, [this] { finish(); });
    }

    void onLeave() override { log_.push_back(name_ + QStringLiteral(":leave")); }

private:
    QString name_;
    std::vector<QString>& log_;
    int finishAfterMs_;
};

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return predicate();
}

QStringList toList(const std::vector<QString>& log) {
    return QStringList(log.begin(), log.end());
}

void testSequence() {
    std::vector<QString> log;
    bool allFinished = false;

    ui::SessionHost host;
    auto* a = host.emplace<Probe>(QStringLiteral("A"), log, 20);
    host.emplace<Probe>(QStringLiteral("B"), log, 0);
    auto* c = host.emplace<Probe>(QStringLiteral("C"), log, -1);
    QObject::connect(&host, &ui::SessionHost::allFinished, &host, [&] { allFinished = true; });

    CHECK(host.current() == nullptr);
    CHECK(!a->isActive());

    QPointer<ui::Session> weakA(a);
    host.start();
    CHECK(host.current() == a);
    CHECK(a->isActive());

    CHECK(waitFor([&] { return host.current() == c; }));
    const QStringList expected{"A:enter", "A:leave", "B:enter", "B:leave", "C:enter"};
    CHECK(toList(log) == expected);
    CHECK(c->isActive());
    CHECK(!allFinished);
    CHECK(c->view()->parentWidget() == &host);

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(weakA.isNull());

    c->done();
    CHECK(waitFor([&] { return allFinished; }));
    CHECK(host.current() == nullptr);
    CHECK(log.back() == QStringLiteral("C:leave"));
}

void testStartTwice() {
    std::vector<QString> log;
    ui::SessionHost host;
    host.emplace<Probe>(QStringLiteral("A"), log, -1);
    host.start();
    host.start();
    CHECK(log.size() == 1);
}

}  // namespace

class Stubborn : public ui::Session {
public:
    bool allow = false;
    bool canClose() override { return allow; }
};

void testCloseVeto() {
    ui::SessionHost host;
    auto* session = host.emplace<Stubborn>();
    host.start();
    host.show();

    QCloseEvent denied;
    QCoreApplication::sendEvent(&host, &denied);
    CHECK(!denied.isAccepted());

    session->allow = true;
    QCloseEvent allowed;
    QCoreApplication::sendEvent(&host, &allowed);
    CHECK(allowed.isAccepted());
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    testSequence();
    testStartTwice();
    testCloseVeto();
    if (failures == 0)
        std::puts("session-test: ok");
    return failures == 0 ? 0 : 1;
}
