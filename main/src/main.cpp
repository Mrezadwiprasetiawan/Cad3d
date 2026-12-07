#include <app/DebugBar.h>
#include <app/GeometryView.h>
#include <app/ProjectController.h>
#include <app/LoadingSession.h>
#include <app/MainSession.h>
#include <app/Viewport.h>

#include <ui/SessionHost.h>
#include <ui/TabMenuBar.h>
#include <ui/Theme.h>

#include <cad/blocks.h>

#include <QApplication>
#include <QDir>
#include <QSurfaceFormat>
#include <QTimer>

namespace {

void captureScreens(ui::SessionHost& host, app::MainSession* session, const QString& dir) {
    QDir().mkpath(dir);
    auto save = [&host, dir](const QString& name) {
        if (!host.grab().save(dir + QLatin1Char('/') + name))
            qWarning("gagal menyimpan %s", qPrintable(name));
    };
    QTimer::singleShot(500, &host, [save] { save(QStringLiteral("loading.png")); });
    QTimer::singleShot(2200, &host, [save] { save(QStringLiteral("main.png")); });
    QTimer::singleShot(2300, &host, [session] {
        session->viewport()->camera().orbit(140.0f, -30.0f);
        session->viewport()->update();
    });
    QTimer::singleShot(2900, &host, [save] { save(QStringLiteral("main-orbit.png")); });
    QTimer::singleShot(3000, &host, [session] { session->tabs()->openMenu(session->geometryTab()); });
    QTimer::singleShot(3500, &host, [save] { save(QStringLiteral("main-menu.png")); });
    QTimer::singleShot(3550, &host, [session] { session->tabs()->openMenu(session->fileTab()); });
    QTimer::singleShot(3580, &host, [save] { save(QStringLiteral("main-file.png")); });
    QTimer::singleShot(3620, &host, [session] {
        session->tabs()->closeMenu();
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cad::Block sphere = cad::makeBlock("sphere");
        cad::setParam(sphere, "pos.x", 14);
        cad::setParam(sphere, "pos.z", 0);
        cad::Block cone = cad::makeBlock("cone");
        cad::setParam(cone, "pos.y", 12);
        cad::setParam(cone, "pos.z", 0);
        sphere.children.push_back(cone);
        cube.children.push_back(sphere);
        doc.blocks.push_back(cube);
        cad::Block torus = cad::makeBlock("torus");
        cad::setParam(torus, "pos.x", -25);
        cad::setParam(torus, "color.r", 220);
        cad::Block tri = cad::makeBlock("triangle");
        cad::setParam(tri, "pos.z", 8);
        torus.children.push_back(tri);
        torus.collapsed = true;
        doc.blocks.push_back(torus);
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(4600, &host, [save] { save(QStringLiteral("main-blocks.png")); });
    QTimer::singleShot(4700, &host, [session] {
        session->viewport()->camera().orbit(-90.0f, -10.0f);
        app::ViewportOptions options = session->viewport()->options();
        options.cameraScale = true;
        options.xray = true;
        session->viewport()->setOptions(options);
    });
    QTimer::singleShot(5300, &host, [save] { save(QStringLiteral("main-xray.png")); });
    QTimer::singleShot(5400, &host, [session] {
        app::ViewportOptions options = session->viewport()->options();
        options.xray = false;
        session->viewport()->setOptions(options);
        session->viewport()->camera().orbit(90.0f, 10.0f);
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cad::setParam(cube, "pos.x", -8);
        cad::setParam(cube, "rot.z", 20);
        cad::Modifier mirror = cad::makeModifier("mirror");
        mirror.values = {1, 0, 0, 10, 0, 0};
        cube.modifiers.push_back(mirror);
        doc.blocks.push_back(cube);
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(6100, &host, [save] { save(QStringLiteral("main-mirror.png")); });
    QTimer::singleShot(6200, &host, [session, dir] {
        QString error;
        const QString path = dir + QStringLiteral("/contoh.obj");
        if (session->project()->exportObj(path, &error)) {
            session->project()->importObj(path, &error);
            session->viewport()->camera().orbit(-60.0f, 0.0f);
        } else {
            qWarning("ekspor gagal: %s", qPrintable(error));
        }
    });
    QTimer::singleShot(6900, &host, [save] { save(QStringLiteral("main-import.png")); });
    QTimer::singleShot(7000, &host, [] { QCoreApplication::exit(0); });
}

}  // namespace

int main(int argc, char** argv) {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Cad3D"));
    ui::Theme::apply(app);

    ui::SessionHost host;
    host.setWindowTitle(QStringLiteral("Cad3D"));
    host.resize(1100, 700);
    host.emplace<app::LoadingSession>();
    auto* mainSession = host.emplace<app::MainSession>();
    host.show();
    host.start();

    const QStringList args = app.arguments();
    if (const int i = args.indexOf(QStringLiteral("--grab")); i >= 0 && i + 1 < args.size())
        captureScreens(host, mainSession, args.at(i + 1));

    return app.exec();
}
