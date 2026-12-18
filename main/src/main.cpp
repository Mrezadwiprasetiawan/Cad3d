#include <app/DebugBar.h>
#include <app/FontSettings.h>
#include <app/GeometryView.h>
#include <app/Language.h>
#include <app/LibraryStore.h>
#include <app/ProjectController.h>
#include <app/LoadingSession.h>
#include <app/SettingsSession.h>
#include <app/MainSession.h>
#include <app/Viewport.h>

#include <ui/ChoiceField.h>
#include <ui/NumberField.h>
#include <ui/SessionHost.h>
#include <ui/TabMenuBar.h>
#include <ui/Theme.h>

#include <app/AnimationView.h>
#include <app/SceneView.h>
#include <cad/blocks.h>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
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
    QTimer::singleShot(6120, &host, [session] {
        app::ViewportOptions options = session->viewport()->options();
        options.vertices = true;
        options.edges = true;
        options.origin = true;
        session->viewport()->setOptions(options);
    });
    QTimer::singleShot(6190, &host, [save] { save(QStringLiteral("main-edges.png")); });
    QTimer::singleShot(6195, &host, [session] {
        app::ViewportOptions options = session->viewport()->options();
        options.vertices = false;
        options.edges = false;
        options.origin = false;
        session->viewport()->setOptions(options);
    });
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
    QTimer::singleShot(7000, &host, [session] {
        session->viewport()->camera().orbit(60.0f, 0.0f);
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cad::setParam(cube, "pos.x", -8);
        cad::Modifier smooth = cad::makeModifier("subdivision");
        smooth.values = {2, 0, 0, 0};
        cube.modifiers.push_back(smooth);
        doc.blocks.push_back(cube);
        cad::Block plain = cad::makeBlock("cube");
        cad::setParam(plain, "pos.x", 8);
        doc.blocks.push_back(plain);
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(7700, &host, [save] { save(QStringLiteral("main-subdivision.png")); });
    QTimer::singleShot(7900, &host, [session] {
        session->viewport()->camera().orbit(-40.0f, 0.0f);
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cad::Modifier extrude = cad::makeModifier("extrude");
        extrude.selection = {cad::SelectionKind::Face, {1, 3}};
        extrude.values = {6};
        cube.modifiers.push_back(extrude);
        cad::Modifier move = cad::makeModifier("move");
        move.selection = {cad::SelectionKind::Vertex, {6, 7}};
        move.values = {4, 0, 0};
        cube.modifiers.push_back(move);
        doc.blocks.push_back(cube);
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(8800, &host, [save] { save(QStringLiteral("main-selection.png")); });
    QTimer::singleShot(8830, &host, [session] { session->viewport()->setHighlightFocus(0, 0); });
    QTimer::singleShot(8950, &host, [save] { save(QStringLiteral("main-selection-focus.png")); });
    QTimer::singleShot(9000, &host, [session] {
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cad::Modifier first = cad::makeModifier("mirror");
        first.values = {1, 0, 0, 8, 0, 0};
        cad::Modifier second = cad::makeModifier("mirror");
        second.values = {0, 1, 0, 0, 8, 0};
        cube.modifiers = {first, second};
        doc.blocks.push_back(cube);
        session->geometryView()->setDocument(doc);
        session->viewport()->camera().orbit(25.0f, 20.0f);
    });
    QTimer::singleShot(9800, &host, [save] { save(QStringLiteral("main-two-modifiers.png")); });
    QTimer::singleShot(10000, &host, [session] {
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cad::Modifier mirror = cad::makeModifier("mirror");
        mirror.values = {1, 0, 0, 8, 0, 0};
        cube.modifiers.push_back(mirror);
        cube.modifiers.push_back(cad::makeModifier("subdivision"));
        doc.blocks.push_back(cube);
        cad::Block sphere = cad::makeBlock("sphere");
        cad::setParam(sphere, "pos.y", 20);
        sphere.modifiers.push_back(cad::makeModifier("mirror"));
        sphere.modifiers.push_back(cad::makeModifier("subdivision"));
        doc.blocks.push_back(sphere);
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(10800, &host, [save] { save(QStringLiteral("main-mirror-subdivision.png")); });
    QTimer::singleShot(10900, &host, [session] {
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cube.name = "Bentuk";
        cad::Modifier extrude = cad::makeModifier("extrude");
        extrude.selection = {cad::SelectionKind::Face, {1}};
        extrude.values = {6};
        cube.modifiers.push_back(extrude);
        doc.blocks.push_back(cube);
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(11500, &host, [session] { Q_EMIT session->geometryView()->bakeRequested(0); });
    QTimer::singleShot(11700, &host, [session] {
        session->geometryView()->addBlock(QStringLiteral("lib:0"));
        cad::Block* copy = session->geometryView()->blockAt({1});
        if (copy)
            cad::setParam(*copy, "pos.x", 25);
        session->geometryView()->setDocument(session->geometryView()->document());
        session->tabs()->openMenu(session->geometryTab());
    });
    QTimer::singleShot(12400, &host, [save] { save(QStringLiteral("main-library.png")); });
    QTimer::singleShot(12420, &host, [session] {
        cad::Document doc;
        cad::Block a = cad::makeBlock("cube");
        a.id = 1;
        a.name = "Dasar";
        cad::Block b = cad::makeBlock("sphere");
        b.id = 2;
        cad::setParam(b, "pos.x", 6);
        cad::setParam(b, "pos.y", 4);
        cad::setParam(b, "pos.z", 9);
        a.merges.push_back({2, false});
        doc.blocks = {a, b};
        session->geometryView()->setDocument(doc);
    });
    QTimer::singleShot(13000, &host, [save] { save(QStringLiteral("main-merge.png")); });
    QTimer::singleShot(13200, &host, [session] { Q_EMIT session->tabs()->tabTriggered(session->settingsTab()); });
    QTimer::singleShot(13800, &host, [save] { save(QStringLiteral("main-settings.png")); });
    QTimer::singleShot(13900, &host, [&host] {
        if (auto* settings = qobject_cast<app::SettingsSession*>(host.current()))
            settings->languageChoice()->indexChanged(0);
    });
    QTimer::singleShot(14700, &host, [save] { save(QStringLiteral("main-english.png")); });
    QTimer::singleShot(14800, &host, [&host] {
        if (auto* settings = qobject_cast<app::SettingsSession*>(host.current()))
            settings->goBack();
    });
    QTimer::singleShot(16300, &host, [save] { save(QStringLiteral("main-back.png")); });
    QTimer::singleShot(16400, &host, [session] {
        cad::Document doc;
        doc.blocks.push_back(cad::makeBlock("cube"));
        cad::Animation& anim = doc.animation;
        const int hip = cad::addBone(anim, 0);
        const int spine = cad::addBone(anim, hip);
        const int arm = cad::addBone(anim, spine);
        anim.bones[0].name = "Pinggul";
        anim.bones[1].name = "Tulang belakang";
        anim.bones[2].name = "Lengan";
        anim.bones[2].restRotation = {0, 90, 0};
        cad::Keyframe a;
        a.frame = 0;
        cad::Keyframe b;
        b.frame = 30;
        b.pose.rotation = {0, 35, 0};
        cad::Keyframe c;
        c.frame = 60;
        cad::setKey(anim.bones[1], a);
        cad::setKey(anim.bones[1], b);
        cad::setKey(anim.bones[1], c);
        b.pose.rotation = {60, 0, 0};
        cad::setKey(anim.bones[2], a);
        cad::setKey(anim.bones[2], b);
        (void)hip;
        doc.blocks[0].bone = spine;
        cad::Block ball = cad::makeBlock("sphere");
        cad::setParam(ball, "pos.y", 14);
        ball.bone = arm;
        doc.blocks.push_back(ball);
        session->geometryView()->setDocument(doc);
        session->setAnimationMode(true);
        session->animationView()->selectBone(spine);
        session->animationView()->setFrame(30);
        session->viewport()->camera().orbit(-30.0f, 10.0f);
    });
    QTimer::singleShot(17100, &host, [save] { save(QStringLiteral("main-animation.png")); });
    QTimer::singleShot(17200, &host, [session] { session->setAnimationMode(false); });
    QTimer::singleShot(17700, &host, [save] { save(QStringLiteral("main-animation-back.png")); });
    QTimer::singleShot(18300, &host, [session] {
        cad::Document doc;
        doc.blocks.push_back(cad::makeBlock("cube"));
        session->geometryView()->setDocument(doc);
        session->setAnimationMode(true);
        app::AnimationView* view = session->animationView();
        view->addBone(false);
        view->setFrame(0);
        view->addKey();
        view->setFrame(20);
    });
    QTimer::singleShot(18500, &host, [session] {
        if (auto* field = session->animationView()->findChild<ui::NumberField*>(QStringLiteral("poseRot2"))) {
            field->setFocus();
            field->setText(QStringLiteral("80"));
            emit field->textEdited(QStringLiteral("80"));
        }
    });
    QTimer::singleShot(18700, &host, [session] { session->setAnimationMode(false); });
    QTimer::singleShot(18900, &host, [session] {
        if (!session->geometryView()->animation().bones.empty())
            session->animationView()->bindRigid(0, session->geometryView()->animation().bones.front().id);
    });
    QTimer::singleShot(19400, &host, [save] { save(QStringLiteral("main-bind-geometry.png")); });
    QTimer::singleShot(19800, &host, [session] {
        session->setAnimationMode(true);
        session->animationView()->setFrame(20);
    });
    QTimer::singleShot(20400, &host, [save] { save(QStringLiteral("main-bind-20.png")); });
    QTimer::singleShot(20500, &host, [session] { session->animationView()->setFrame(0); });
    QTimer::singleShot(21000, &host, [save] { save(QStringLiteral("main-bind-0.png")); });
    QTimer::singleShot(21500, &host, [session] {
        cad::Document doc;
        doc.blocks.push_back(cad::makeBlock("cube"));
        cad::Stage& st = doc.stage;
        const int cam = cad::addCamera(st);
        cad::findCamera(st, cam)->position = {-30, 30, 20};
        cad::findCamera(st, cam)->fov = 35;
        const int point = cad::addLight(st, cad::LightType::Point);
        cad::findLight(st, point)->position = {25, 10, 25};
        cad::findLight(st, point)->color = {1.0, 0.55, 0.25};
        cad::findLight(st, point)->range = 160;
        const int spot = cad::addLight(st, cad::LightType::Spot);
        cad::findLight(st, spot)->position = {-20, -25, 30};
        cad::findLight(st, spot)->color = {0.4, 0.6, 1.0};
        cad::findLight(st, spot)->spotAngle = 50;
        st.ambient = 0.15;
        session->geometryView()->setDocument(doc);
        session->setSceneMode(true);
        session->sceneView()->selectObject(cam);
        session->viewport()->frameScene();
    });
    QTimer::singleShot(22800, &host, [save] { save(QStringLiteral("main-scene-gizmos.png")); });
    QTimer::singleShot(23000, &host, [session] { session->sceneView()->viewThrough(session->geometryView()->stage().activeCamera); });
    QTimer::singleShot(23800, &host, [save] { save(QStringLiteral("main-scene-camera.png")); });
    QTimer::singleShot(24200, &host, [session] {
        cad::Document doc;
        doc.blocks.push_back(cad::makeBlock("sphere"));
        const int armature = cad::addArmature(doc.animation);
        cad::Animation& a = doc.animation;
        a.bones[0].restPosition = {0, 0, -5};
        a.bones[0].length = 5;
        const int upper = cad::addBone(a, a.bones[0].id);
        cad::findBone(a, upper)->length = 5;
        cad::Keyframe zero;
        zero.frame = 0;
        cad::Keyframe bent;
        bent.frame = 10;
        bent.pose.rotation = {0, 70, 0};
        cad::setKey(*cad::findBone(a, upper), zero);
        cad::setKey(*cad::findBone(a, upper), bent);
        doc.blocks[0].skin.armature = armature;
        session->geometryView()->setDocument(doc);
        session->setAnimationMode(true);
        session->animationView()->selectBone(upper);
        session->animationView()->setFrame(0);
        session->viewport()->frameScene();
    });
    QTimer::singleShot(25200, &host, [session] {
        session->animationView()->setWeightBlock(0);
        session->animationView()->applyWeightSelection({0, 1, 2}, false);
    });
    QTimer::singleShot(26200, &host, [save] { save(QStringLiteral("main-skin-weights.png")); });
    QTimer::singleShot(26400, &host, [session] { session->animationView()->setFrame(10); });
    QTimer::singleShot(27200, &host, [save] { save(QStringLiteral("main-skin-bent.png")); });
    QTimer::singleShot(27500, &host, [] { QCoreApplication::exit(0); });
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
    app::FontSettings::instance().initialize();

    ui::SessionHost host;
    host.setWindowTitle(QStringLiteral("Cad3D"));
    host.resize(1100, 700);
    const bool grabbing = app.arguments().contains(QStringLiteral("--grab"));
    if (grabbing) {
        const QString scratch = QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
                                QStringLiteral("/cad3d-grab-library.cad3dlib");
        QFile::remove(scratch);
        app::LibraryStore::setPath(scratch);
    }
    host.emplace<app::LoadingSession>(grabbing ? 1000 : 400);
    auto* mainSession = host.emplace<app::MainSession>();
    host.show();
    host.start();

    const QStringList args = app.arguments();
    if (const int i = args.indexOf(QStringLiteral("--grab")); i >= 0 && i + 1 < args.size())
        captureScreens(host, mainSession, args.at(i + 1));

    return app.exec();
}
