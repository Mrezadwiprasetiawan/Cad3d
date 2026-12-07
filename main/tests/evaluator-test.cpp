#include <app/Evaluator.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <thread>

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return predicate();
}

void settle(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}

cad::Document doc(const std::string& name) {
    cad::Document d;
    cad::Block b;
    b.type = "cube";
    b.name = name;
    d.blocks.push_back(b);
    return d;
}

cad::EvalResult echo(const cad::Document& document, const cad::EvalOptions&) {
    cad::EvalResult r;
    cad::Part part;
    part.name = document.blocks.at(0).name;
    r.scene.parts.push_back(std::move(part));
    return r;
}

void testDebounce() {
    app::Evaluator evaluator(&echo);
    evaluator.setDebounceMs(60);
    int evaluated = 0;
    QObject::connect(&evaluator, &app::Evaluator::evaluated, [&] { ++evaluated; });

    evaluator.request(doc("a"));
    evaluator.request(doc("ab"));
    evaluator.request(doc("abc"));
    CHECK(waitFor([&] { return evaluated == 1; }));
    settle(200);
    CHECK(evaluated == 1);
    CHECK(evaluator.result().scene.parts.size() == 1);
    CHECK(evaluator.result().scene.parts[0].name == "abc");
    CHECK(!evaluator.isBusy());
}

void testRequestNow() {
    app::Evaluator evaluator(&echo);
    evaluator.setDebounceMs(5000);
    int evaluated = 0;
    QObject::connect(&evaluator, &app::Evaluator::evaluated, [&] { ++evaluated; });

    evaluator.requestNow(doc("langsung"));
    CHECK(waitFor([&] { return evaluated == 1; }, 1000));
    CHECK(evaluator.result().scene.parts[0].name == "langsung");
}

void testCancelStale() {
    std::atomic<int> entered{0};
    std::atomic<int> cancelled{0};
    auto slow = [&](const cad::Document& source, const cad::EvalOptions& options) {
        ++entered;
        if (source.blocks.at(0).name == "lambat") {
            while (!options.cancel->load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++cancelled;
        }
        return echo(source, options);
    };

    app::Evaluator evaluator(slow);
    evaluator.setDebounceMs(20);
    int evaluated = 0;
    QObject::connect(&evaluator, &app::Evaluator::evaluated, [&] { ++evaluated; });

    evaluator.request(doc("lambat"));
    CHECK(waitFor([&] { return entered == 1; }));
    CHECK(evaluator.isBusy());

    evaluator.request(doc("cepat"));
    CHECK(waitFor([&] { return evaluated == 1; }));
    settle(100);
    CHECK(evaluated == 1);
    CHECK(cancelled == 1);
    CHECK(entered == 2);
    CHECK(evaluator.result().scene.parts[0].name == "cepat");
}

void testException() {
    app::Evaluator evaluator([](const cad::Document&, const cad::EvalOptions&) -> cad::EvalResult {
        throw std::runtime_error("meledak");
    });
    evaluator.setDebounceMs(10);
    bool evaluated = false;
    QObject::connect(&evaluator, &app::Evaluator::evaluated, [&] { evaluated = true; });
    evaluator.request(doc("x"));
    CHECK(waitFor([&] { return evaluated; }));
    CHECK(!evaluator.result().ok());
    CHECK(evaluator.result().diagnostics[0].message == "meledak");
}

void testDestroyWhileRunning() {
    std::atomic<bool> entered{false};
    {
        app::Evaluator evaluator([&](const cad::Document&, const cad::EvalOptions& options) {
            entered = true;
            while (!options.cancel->load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return cad::EvalResult{};
        });
        evaluator.requestNow(doc("x"));
        CHECK(waitFor([&] { return entered.load(); }));
    }
    settle(50);
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    testDebounce();
    testRequestNow();
    testCancelStale();
    testException();
    testDestroyWhileRunning();
    if (failures == 0)
        std::puts("evaluator-test: ok");
    return failures == 0 ? 0 : 1;
}
