#include <app/DebugBar.h>

#include <QApplication>
#include <QCheckBox>

#include <cstdio>

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);

    app::DebugBar bar;
    CHECK(bar.options().axisIndicator);
    CHECK(!bar.options().cameraScale);
    CHECK(!bar.options().xray);

    int emitted = 0;
    app::ViewportOptions last;
    QObject::connect(&bar, &app::DebugBar::optionsChanged, [&](const app::ViewportOptions& o) {
        ++emitted;
        last = o;
    });

    bar.findChild<QCheckBox*>(QStringLiteral("xray"))->setChecked(true);
    CHECK(emitted == 1);
    CHECK(last.xray && last.axisIndicator && !last.cameraScale);

    bar.findChild<QCheckBox*>(QStringLiteral("axis"))->setChecked(false);
    bar.findChild<QCheckBox*>(QStringLiteral("scale"))->setChecked(true);
    CHECK(emitted == 3);
    CHECK(!last.axisIndicator && last.cameraScale && last.xray);

    CHECK(!bar.options().vertices && !bar.options().edges);
    bar.findChild<QCheckBox*>(QStringLiteral("vertices"))->setChecked(true);
    bar.findChild<QCheckBox*>(QStringLiteral("edges"))->setChecked(true);
    CHECK(emitted == 5);
    CHECK(last.vertices && last.edges && last.xray);

    if (failures == 0)
        std::puts("debug-bar-test: ok");
    return failures == 0 ? 0 : 1;
}
