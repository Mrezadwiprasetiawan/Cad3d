#include <app/AnimationView.h>
#include <app/DebugBar.h>
#include <app/GeometryView.h>
#include <app/Language.h>
#include <app/MainSession.h>
#include <app/Picking.h>
#include <app/ProjectFile.h>
#include <app/SceneView.h>
#include <app/Viewport.h>

#include <ui/ModeTabBar.h>
#include <ui/NumberField.h>

#include <QApplication>
#include <QMouseEvent>

#include <cmath>
#include <cstdio>

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

bool near(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

void testRoundtrip() {
    cad::Document doc;
    cad::addBone(doc.animation, 0);
    const int cam = cad::addCamera(doc.stage);
    const int light = cad::addLight(doc.stage, cad::LightType::Spot);
    cad::CameraObject* c = cad::findCamera(doc.stage, cam);
    c->name = "Utama";
    c->fov = 70;
    c->aim = false;
    c->rotation = {90, 0, 15};
    c->bone = 1;
    c->width = 1280;
    c->height = 720;
    cad::Light* l = cad::findLight(doc.stage, light);
    l->color = {1, 0.5, 0.25};
    l->spotAngle = 60;
    l->range = 120;
    l->enabled = false;
    doc.stage.ambient = 0.4;

    const QByteArray data = app::serializeProject(doc);
    cad::Document back;
    QString error;
    CHECK(app::parseProject(data, back, &error));
    CHECK(back.stage.cameras.size() == 1 && back.stage.lights.size() == 1 && back.stage.activeCamera == cam);
    const cad::CameraObject& bc = back.stage.cameras[0];
    CHECK(bc.name == "Utama" && near(bc.fov, 70) && !bc.aim && near(bc.rotation[2], 15) && bc.bone == 1);
    CHECK(bc.width == 1280 && bc.height == 720);
    const cad::Light& bl = back.stage.lights[0];
    CHECK(bl.type == cad::LightType::Spot && near(bl.color[1], 0.5) && near(bl.range, 120) && !bl.enabled);
    CHECK(near(back.stage.ambient, 0.4));

    cad::Document plain;
    CHECK(!app::serializeProject(plain).contains("stage"));

    QByteArray broken = data;
    broken.replace("\"fov\": 70", "\"fov\": 0");
    CHECK(!app::parseProject(broken, back, &error) && error.contains(QStringLiteral("scene")));
    broken = data;
    broken.replace("\"type\": 2", "\"type\": 9");
    CHECK(!app::parseProject(broken, back, &error));
}

void testPicking() {
    QMatrix4x4 vp;
    vp.perspective(45, 1.0f, 0.1f, 100.0f);
    vp.translate(0, 0, -10);
    const std::vector<app::StagePoint> points{{1, {0, 0, 0}}, {2, {3, 0, 0}}};
    const QSizeF size(400, 400);
    CHECK(app::pickStageObject(points, vp, size, QPointF(200, 200)) == 1);
    CHECK(app::pickStageObject(points, vp, size, QPointF(5, 5)) == 0);
}

void testSession() {
    app::MainSession session;
    ui::ModeTabBar* modes = session.modeTabs();
    const QPointF click = modes->tabRect(2).center();
    QMouseEvent press(QEvent::MouseButtonPress, click, modes->mapToGlobal(click), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(modes, &press);
    CHECK(session.sceneMode() && !session.animationMode() && modes->current() == 2);

    app::SceneView* scene = session.sceneView();
    app::GeometryView* geometry = session.geometryView();
    const int cam = scene->addCamera();
    CHECK(cam != 0 && geometry->stage().cameras.size() == 1 && scene->selectedId() == cam);
    CHECK(!session.viewport()->sceneLighting());
    const int light = scene->addLight(cad::LightType::Point);
    CHECK(light != 0 && geometry->stage().lights.size() == 1);
    CHECK(session.viewport()->sceneLighting());
    session.setSceneMode(false);
    CHECK(!session.viewport()->sceneLighting());
    session.setAnimationMode(true);
    CHECK(session.viewport()->sceneLighting());
    session.setAnimationMode(false);
    session.setSceneMode(true);
    QApplication::processEvents();

    auto* fov = scene->findChild<ui::NumberField*>(QStringLiteral("fov"));
    CHECK(fov == nullptr);  // kamera belum terpilih
    scene->selectObject(cam);
    QApplication::processEvents();
    fov = scene->findChild<ui::NumberField*>(QStringLiteral("fov"));
    CHECK(fov != nullptr);
    if (fov) {
        fov->setFocus();
        fov->setText(QStringLiteral("70"));
        emit fov->textEdited(QStringLiteral("70"));
        CHECK(near(geometry->stage().cameras[0].fov, 70));
    }

    scene->viewThrough(cam);
    CHECK(session.debugBar()->options().throughCamera);
    CHECK(session.viewport()->viewingThroughCamera());

    geometry->undo();
    CHECK(near(geometry->stage().cameras[0].fov, 45));
    geometry->undo();
    CHECK(geometry->stage().lights.empty());
    geometry->redo();
    CHECK(geometry->stage().lights.size() == 1);

    {
        scene->viewThrough(cam);
        app::Viewport* viewport = session.viewport();
        CHECK(viewport->viewingThroughCamera());
        const auto before = geometry->stage().cameras[0].position;
        emit viewport->cameraViewNavigated(app::Viewport::Navigation::Orbit, 40.0, 10.0);
        const auto orbited = geometry->stage().cameras[0].position;
        CHECK(orbited != before);
        const auto radius = [](const std::array<double, 3>& p, const std::array<double, 3>& t) {
            return std::hypot(p[0] - t[0], p[1] - t[1], p[2] - t[2]);
        };
        const auto target = geometry->stage().cameras[0].target;
        CHECK(near(radius(before, target), radius(orbited, target)));
        emit viewport->cameraViewNavigated(app::Viewport::Navigation::Zoom, 1.0, 0.0);
        CHECK(radius(geometry->stage().cameras[0].position, target) < radius(orbited, target));
        emit viewport->cameraViewNavigated(app::Viewport::Navigation::Pan, 20.0, 0.0);
        CHECK(geometry->stage().cameras[0].target != target);

        emit viewport->exitCameraViewRequested();
        CHECK(!session.debugBar()->options().throughCamera && !viewport->viewingThroughCamera());

        const auto start = geometry->stage().cameras[0].position;
        emit viewport->stageObjectDragged(cam, QVector3D(1, 2, 3));
        const auto moved = geometry->stage().cameras[0].position;
        CHECK(near(moved[0], start[0] + 1) && near(moved[1], start[1] + 2) && near(moved[2], start[2] + 3));
    }

    CHECK(scene->removeSelected() == true);
    QApplication::processEvents();
    CHECK(geometry->stage().cameras.empty() && geometry->stage().activeCamera == 0);
    CHECK(!session.viewport()->viewingThroughCamera());

    session.setSceneMode(false);
    CHECK(!session.sceneMode() && modes->current() == 0);
    session.setAnimationMode(true);
    CHECK(session.animationMode() && !session.sceneMode() && modes->current() == 1);
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    testRoundtrip();
    testPicking();
    testSession();
    if (failures == 0)
        std::puts("scene-test: ok");
    return failures == 0 ? 0 : 1;
}
