#include <app/Camera.h>
#include <app/Viewport.h>

#include <QApplication>
#include <QMouseEvent>
#include <QWheelEvent>

#include <cmath>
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

bool near(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps * std::max(1.0f, std::fabs(b));
}

void testDefaults() {
    app::Camera cam;
    CHECK(cam.eye().z() > 0.0f);
    CHECK(near((cam.eye() - cam.target()).length(), cam.distance()));

    const QVector3D t = cam.view().map(cam.target());
    CHECK(near(t.x(), 0.0f));
    CHECK(near(t.y(), 0.0f));
    CHECK(near(t.z(), -cam.distance()));

    const QVector3D above = cam.view().map(cam.target() + QVector3D(0, 0, 1));
    CHECK(above.y() > 0.0f);
}

void testOrbit() {
    app::Camera cam;
    const float yaw = cam.yaw();
    const float pitch = cam.pitch();
    cam.orbit(50.0f, 0.0f);
    CHECK(cam.yaw() < yaw);
    cam.orbit(0.0f, 10.0f);
    CHECK(cam.pitch() > pitch);

    cam.orbit(0.0f, 1e6f);
    CHECK(cam.pitch() < 1.5708f);
    cam.orbit(0.0f, -1e6f);
    CHECK(cam.pitch() > -1.5708f);
    CHECK(std::isfinite(cam.eye().x()));
}

void testZoom() {
    app::Camera cam;
    const float d = cam.distance();
    cam.zoom(1.0f);
    CHECK(cam.distance() < d);
    cam.zoom(-1.0f);
    CHECK(near(cam.distance(), d));
    cam.zoom(1e4f);
    CHECK(cam.distance() > 0.0f);
    cam.zoom(-1e4f);
    CHECK(cam.distance() <= 1e6f);
}

void testPan() {
    app::Camera cam;
    const QVector3D before = cam.target();
    const float d = cam.distance();
    cam.pan(100.0f, 0.0f, 600.0f);
    const QVector3D moved = cam.target() - before;
    const QVector3D right(-std::sin(cam.yaw()), std::cos(cam.yaw()), 0.0f);
    CHECK(QVector3D::dotProduct(moved, right) < 0.0f);
    const float expected = 100.0f * 2.0f * d * std::tan(cam.fovY() * 3.14159265f / 360.0f) / 600.0f;
    CHECK(near(moved.length(), expected));
    CHECK(near(cam.distance(), d));
}

void testFrame() {
    for (const float aspect : {0.6f, 1.0f, 1.6f}) {
        app::Camera cam;
        const QVector3D lo(-3, 2, 0);
        const QVector3D hi(17, 12, 8);
        cam.frame(lo, hi, aspect);
        const QMatrix4x4 mvp = cam.projection(aspect) * cam.view();
        for (int i = 0; i < 8; ++i) {
            const QVector3D corner((i & 1) ? hi.x() : lo.x(), (i & 2) ? hi.y() : lo.y(),
                                   (i & 4) ? hi.z() : lo.z());
            const QVector3D ndc = mvp.map(corner);
            CHECK(std::fabs(ndc.x()) <= 1.0f);
            CHECK(std::fabs(ndc.y()) <= 1.0f);
            CHECK(std::fabs(ndc.z()) <= 1.0f);
        }
    }
}

void testViewportInput() {
    app::Viewport viewport;
    viewport.resize(400, 300);
    const float yaw = viewport.camera().yaw();
    const float pitch = viewport.camera().pitch();
    const float distance = viewport.camera().distance();

    QMouseEvent press(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&viewport, &press);
    QMouseEvent move(QEvent::MouseMove, QPointF(60, 30), QPointF(60, 30), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QApplication::sendEvent(&viewport, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(60, 30), QPointF(60, 30), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&viewport, &release);
    CHECK(viewport.camera().yaw() < yaw);
    CHECK(viewport.camera().pitch() > pitch);

    const QVector3D target = viewport.camera().target();
    QMouseEvent pressRight(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10), Qt::RightButton,
                           Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(&viewport, &pressRight);
    QMouseEvent moveRight(QEvent::MouseMove, QPointF(40, 10), QPointF(40, 10), Qt::NoButton,
                          Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(&viewport, &moveRight);
    CHECK((viewport.camera().target() - target).length() > 0.0f);

    QWheelEvent wheel(QPointF(20, 20), QPointF(20, 20), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&viewport, &wheel);
    CHECK(viewport.camera().distance() < distance);
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    testDefaults();
    testOrbit();
    testZoom();
    testPan();
    testFrame();
    testViewportInput();
    if (failures == 0)
        std::puts("camera-test: ok");
    return failures == 0 ? 0 : 1;
}
