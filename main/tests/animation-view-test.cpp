#include <cad/blocks.h>
#include <cad/skin.h>
#include <QLabel>
#include <app/AnimationView.h>
#include <app/Evaluator.h>
#include <app/GeometryView.h>
#include <app/HistorySettings.h>
#include <app/Language.h>
#include <app/MainSession.h>
#include <app/ProjectController.h>
#include <app/ProjectFile.h>
#include <app/TimelineBar.h>
#include <app/Viewport.h>

#include <ui/ChoiceField.h>
#include <ui/ModeTabBar.h>
#include <ui/NumberField.h>
#include <ui/TabMenuBar.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>
#include <array>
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

void typeValue(ui::NumberField* field, const QString& text) {
    field->setFocus();
    field->setText(text);
    emit field->textEdited(text);
}

void testBonesAndKeys() {
    app::GeometryView geometry;
    app::AnimationView view(&geometry);
    int poseCount = 0, geometryCount = 0, animCount = 0;
    QObject::connect(&view, &app::AnimationView::poseChanged, [&] { ++poseCount; });
    QObject::connect(&geometry, &app::GeometryView::changed, [&] { ++geometryCount; });
    QObject::connect(&geometry, &app::GeometryView::animationChanged, [&] { ++animCount; });

    CHECK(view.addBone(true) == 0);  // belum ada bone terpilih
    const int root = view.addBone(false);
    CHECK(root == 1 && view.selectedBone() == root);
    const int child = view.addBone(true);
    CHECK(child == 2 && view.selectedBone() == child);
    CHECK(geometry.animation().bones.size() == 2 && geometry.animation().bones[1].parent == root);
    CHECK(geometryCount == 0);  // evaluasi geometri tidak dipicu
    CHECK(animCount >= 2);
    CHECK(view.pose().size() == 2 && poseCount > 0);
    CHECK(view.selectedIndex() == 1);

    QCoreApplication::processEvents();
    view.selectBone(root);
    QCoreApplication::processEvents();

    // kunci awal di frame 0, lalu mengubah pose di frame 10 membuat kunci baru
    view.setFrame(0);
    CHECK(view.addKey());
    view.setFrame(10);
    auto* rotZ = view.findChild<ui::NumberField*>(QStringLiteral("poseRot2"));
    CHECK(rotZ != nullptr);
    typeValue(rotZ, QStringLiteral("90"));
    const cad::Bone* b = cad::findBone(geometry.animation(), root);
    CHECK(b && b->keys.size() == 2);
    CHECK(b && near(cad::findKey(*b, 10)->pose.rotation[2], 90.0));
    view.setFrame(5);
    CHECK(near(cad::sampleBone(*cad::findBone(geometry.animation(), root), 5).rotation[2], 45.0));
    rotZ = view.findChild<ui::NumberField*>(QStringLiteral("poseRot2"));
    rotZ->clearFocus();
    view.setFrame(5);
    CHECK(near(rotZ->value(), 45.0));

    // pose viewport mengikuti: ekor bone akar pada frame 10 berputar 90 derajat di sekitar Z (sumbu bone sendiri)
    view.setFrame(10);
    CHECK(view.pose().size() == 2);

    // kunci eksplisit, hapus kunci, lompat
    view.setFrame(20);
    CHECK(view.addKey());
    CHECK(cad::findKey(*cad::findBone(geometry.animation(), root), 20) != nullptr);
    view.jumpKey(-1);
    CHECK(near(view.currentFrame(), 10));
    view.jumpKey(-1);
    CHECK(near(view.currentFrame(), 0));
    view.jumpKey(1);
    view.jumpKey(1);
    CHECK(near(view.currentFrame(), 20));
    CHECK(view.removeKey());
    CHECK(!view.removeKey());
    CHECK(cad::findBone(geometry.animation(), root)->keys.size() == 2);

    // undo membatalkan perubahan animasi
    const int depthBefore = geometry.undoDepth();
    CHECK(depthBefore > 0);
    CHECK(geometry.undo());
    CHECK(cad::findBone(geometry.animation(), root)->keys.size() == 3);
    CHECK(geometry.redo());
    CHECK(cad::findBone(geometry.animation(), root)->keys.size() == 2);

    // hapus bone akar menghapus anaknya
    view.selectBone(root);
    CHECK(view.removeSelectedBone());
    CHECK(geometry.animation().bones.empty() && view.selectedBone() == 0 && view.pose().empty());
    CHECK(geometry.undo());
    CHECK(geometry.animation().bones.size() == 2);
}

void testTimeControls() {
    app::GeometryView geometry;
    app::AnimationView view(&geometry);
    auto* frames = view.findChild<ui::NumberField*>(QStringLiteral("framesField"));
    auto* fps = view.findChild<ui::NumberField*>(QStringLiteral("fpsField"));
    auto* frameField = view.findChild<ui::NumberField*>(QStringLiteral("frameField"));
    CHECK(frames && fps && frameField);
    typeValue(frames, QStringLiteral("30"));
    typeValue(fps, QStringLiteral("12"));
    CHECK(geometry.animation().frames == 30 && near(geometry.animation().fps, 12));
    view.setFrame(99);
    CHECK(near(view.currentFrame(), 30));
    typeValue(frameField, QStringLiteral("7"));
    CHECK(near(view.currentFrame(), 7));

    view.addBone(false);
    view.setFrame(0);
    view.addKey();
    view.setFrame(30);
    view.addKey();
    view.togglePlay();
    CHECK(view.isPlaying());
    view.togglePlay();
    CHECK(!view.isPlaying());

    auto* timeline = view.findChild<app::TimelineBar*>(QStringLiteral("timeline"));
    CHECK(timeline && timeline->frames() == 30);
    timeline->resize(300, 54);
    CHECK(timeline->frameAt(timeline->xOf(15)) == 15);
    emit timeline->frameRequested(12);
    CHECK(near(view.currentFrame(), 12));
}

void testProjectRoundtrip() {
    cad::Document doc;
    cad::addBone(doc.animation, 0);
    cad::addBone(doc.animation, 1);
    doc.animation.fps = 30;
    doc.animation.frames = 90;
    doc.animation.loop = false;
    cad::Keyframe k;
    k.frame = 12;
    k.pose.position = {1, 2, 3};
    k.pose.rotation = {10, 20, 30};
    k.pose.scale = {1, 2, 1};
    k.interpolation = cad::Interpolation::Smooth;
    cad::setKey(doc.animation.bones[1], k);
    doc.animation.bones[1].restRotation = {0, 45, 0};

    const QByteArray data = app::serializeProject(doc);
    cad::Document back;
    QString error;
    CHECK(app::parseProject(data, back, &error));
    CHECK(back.animation.bones.size() == 2 && back.animation.frames == 90 && near(back.animation.fps, 30));
    CHECK(!back.animation.loop);
    const cad::Bone& bone = back.animation.bones[1];
    CHECK(bone.parent == 1 && bone.keys.size() == 1 && near(bone.keys[0].frame, 12));
    CHECK(bone.keys[0].interpolation == cad::Interpolation::Smooth && near(bone.keys[0].pose.scale[1], 2));
    CHECK(near(bone.restRotation[1], 45));

    cad::Document plain;
    CHECK(!app::serializeProject(plain).contains("animation"));

    QByteArray broken = data;
    broken.replace("\"parent\": 1", "\"parent\": 7");
    CHECK(!app::parseProject(broken, back, &error) && error.contains(QStringLiteral("animasi")));
}

void testBinding() {
    app::GeometryView geometry;
    app::AnimationView view(&geometry);
    geometry.addBlock(QStringLiteral("cube"));
    CHECK(geometry.document().blocks.size() == 1);
    CHECK(geometry.findChild<QLabel*>(QStringLiteral("bindingStatus")) == nullptr);
    const int bone = view.addBone(false);
    QCoreApplication::processEvents();
    CHECK(view.bindRigid(0, bone));
    QCoreApplication::processEvents();
    CHECK(geometry.document().blocks[0].bone == bone);
    CHECK(geometry.findChild<QLabel*>(QStringLiteral("bindingStatus")) != nullptr);
    CHECK(geometry.findChild<ui::ChoiceField*>(QStringLiteral("boneBinding")) == nullptr);

    cad::Keyframe key;
    key.frame = 10;
    key.pose.position = {4, 0, 0};
    cad::Animation edited = geometry.animation();
    cad::setKey(edited.bones[0], key);
    geometry.setAnimation(edited);
    view.setFrame(10);
    CHECK(view.deltas().size() == 1 && near(view.deltas()[0][12], 4.0));

    const QByteArray data = app::serializeProject(geometry.document());
    cad::Document back;
    QString error;
    CHECK(app::parseProject(data, back, &error) && back.blocks[0].bone == bone);
    QByteArray orphan = data;
    orphan.replace("\"bone\": 1", "\"bone\": 9");
    CHECK(app::parseProject(orphan, back, &error) && back.blocks[0].bone == 0);

    view.selectBone(bone);
    QCoreApplication::processEvents();
    CHECK(view.removeSelectedBone());
    QCoreApplication::processEvents();
    CHECK(geometry.document().blocks[0].bone == 0);
    CHECK(geometry.undo());
    CHECK(geometry.document().blocks[0].bone == bone && geometry.animation().bones.size() == 1);
}

void waitEvaluated(app::MainSession& session) {
    QElapsedTimer timer;
    timer.start();
    QCoreApplication::processEvents();
    while (timer.elapsed() < 4000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (!session.evaluator()->isBusy() && timer.elapsed() > 600)
            break;
    }
}

void testBoundMeshMoves() {
    app::MainSession session;
    session.setAnimationMode(true);
    app::AnimationView* view = session.animationView();
    const int bone = view->addBone(false);
    QCoreApplication::processEvents();
    view->setFrame(0);
    CHECK(view->addKey());
    view->setFrame(10);
    auto* rotZ = view->findChild<ui::NumberField*>(QStringLiteral("poseRot2"));
    CHECK(rotZ != nullptr);
    if (rotZ)
        typeValue(rotZ, QStringLiteral("90"));

    session.setAnimationMode(false);
    CHECK(session.animationView()->bindRigid(0, bone));
    CHECK(session.geometryView()->document().blocks[0].bone == bone);
    waitEvaluated(session);
    CHECK(session.viewport()->scene().parts.size() == 1);
    CHECK(session.viewport()->scene().parts[0].bone == bone);

    const std::array<float, 16> rest = [&] {
        std::array<float, 16> r;
        std::copy(std::begin(session.viewport()->scene().parts[0].transform),
                  std::end(session.viewport()->scene().parts[0].transform), r.begin());
        return r;
    }();
    session.setAnimationMode(true);
    view->setFrame(10);
    const float* now = session.viewport()->scene().parts[0].transform;
    bool differs = false;
    for (int k = 0; k < 16; ++k)
        differs = differs || std::fabs(now[k] - rest[static_cast<std::size_t>(k)]) > 1e-4f;
    CHECK(differs);
    view->setFrame(0);
    const float* start = session.viewport()->scene().parts[0].transform;
    for (int k = 0; k < 16; ++k)
        CHECK(std::fabs(start[k] - rest[static_cast<std::size_t>(k)]) < 1e-4f);
}

void testPlayMovesBoundMesh() {
    app::MainSession session;
    session.setAnimationMode(true);
    app::AnimationView* view = session.animationView();
    const int bone = view->addBone(false);
    QCoreApplication::processEvents();
    for (int step = 0; step <= 5; ++step) {
        view->setFrame(step * 10);
        QCoreApplication::processEvents();
        auto* rotZ = view->findChild<ui::NumberField*>(QStringLiteral("poseRot2"));
        CHECK(rotZ != nullptr);
        if (rotZ)
            typeValue(rotZ, QString::number(step * 10 + (step == 0 ? 0 : 0)));
        if (step == 0)
            view->addKey();
        QCoreApplication::processEvents();
    }
    CHECK(session.geometryView()->animation().bones[0].keys.size() == 6);
    session.setAnimationMode(false);
    CHECK(session.animationView()->bindRigid(0, bone));
    waitEvaluated(session);
    CHECK(session.viewport()->scene().parts[0].bone == bone);
    session.setAnimationMode(true);
    view->setFrame(0);
    std::array<float, 16> a{}, b{};
    std::copy(std::begin(session.viewport()->scene().parts[0].transform),
              std::end(session.viewport()->scene().parts[0].transform), a.begin());
    view->play();
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 700)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    CHECK(view->isPlaying());
    std::copy(std::begin(session.viewport()->scene().parts[0].transform),
              std::end(session.viewport()->scene().parts[0].transform), b.begin());
    view->pause();
    bool differs = false;
    for (int k = 0; k < 16; ++k)
        differs = differs || std::fabs(a[static_cast<std::size_t>(k)] - b[static_cast<std::size_t>(k)]) > 1e-4f;
    CHECK(differs);
}

void testMainSessionMode() {
    app::MainSession session;
    CHECK(session.tabs()->tabCount() == 3);
    ui::ModeTabBar* modes = session.modeTabs();
    CHECK(modes->tabCount() == 3 && modes->current() == 0);
    CHECK(!session.animationMode());
    const QPointF click = modes->tabRect(1).center();
    QMouseEvent press(QEvent::MouseButtonPress, click, modes->mapToGlobal(click), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(modes, &press);
    CHECK(session.animationMode() && modes->current() == 1);
    session.animationView()->addBone(false);
    CHECK(session.geometryView()->animation().bones.size() == 1);
    CHECK(session.project()->isDirty());
    session.animationView()->addBone(true);
    session.animationView()->addKey();
    CHECK(session.geometryView()->animation().bones[1].keys.size() == 1);
    session.setAnimationMode(false);
    CHECK(!session.animationMode() && modes->current() == 0);
    session.setAnimationMode(true);
    CHECK(modes->current() == 1);
    const QPointF back = modes->tabRect(0).center();
    QMouseEvent release(QEvent::MouseButtonPress, back, modes->mapToGlobal(back), Qt::LeftButton, Qt::LeftButton,
                        Qt::NoModifier);
    QApplication::sendEvent(modes, &release);
    CHECK(!session.animationMode());

    QTemporaryDir dir;
    QString error;
    const QString path = dir.filePath(QStringLiteral("a.cad3d"));
    CHECK(session.project()->saveAs(path, &error));
    session.project()->newProject();
    CHECK(session.geometryView()->animation().bones.empty());
    CHECK(session.project()->open(path, &error));
    CHECK(session.geometryView()->animation().bones.size() == 2);
    CHECK(session.animationView()->selectedBone() == 0);
    CHECK(!session.project()->isDirty());
}

}  // namespace

void testSkin() {
    app::MainSession session;
    session.setAnimationMode(true);
    app::AnimationView* view = session.animationView();
    app::GeometryView* geometry = session.geometryView();
    const int armature = view->addArmature();
    CHECK(armature == 1);
    cad::Animation a = geometry->animation();
    a.bones[0].length = 10;
    a.bones[0].restPosition = {0, 0, -5};
    const int child = cad::addBone(a, a.bones[0].id);
    cad::findBone(a, child)->length = 10;
    cad::Keyframe zero;
    zero.frame = 0;
    cad::setKey(*cad::findBone(a, child), zero);
    cad::Keyframe bent;
    bent.frame = 10;
    bent.pose.rotation = {0, 90, 0};
    cad::setKey(*cad::findBone(a, child), bent);
    geometry->setAnimation(a);
    QCoreApplication::processEvents();

    CHECK(view->bindSkin(0, armature));
    CHECK(geometry->document().blocks[0].skin.armature == armature && geometry->document().blocks[0].bone == 0);
    waitEvaluated(session);
    CHECK(session.viewport()->scene().parts.size() == 1);
    if (session.viewport()->scene().parts.size() != 1)
        return;
    CHECK(session.viewport()->scene().parts[0].skin.armature == armature && session.viewport()->scene().parts[0].bone == 0);

    view->setFrame(0);
    const std::vector<float> rest = session.viewport()->scene().parts[0].mesh.positions;
    view->setFrame(10);
    const std::vector<float> bentPositions = session.viewport()->scene().parts[0].mesh.positions;
    CHECK(rest.size() == bentPositions.size() && rest != bentPositions);
    view->setFrame(0);
    CHECK(session.viewport()->scene().parts[0].mesh.positions == rest);

    session.setAnimationMode(false);
    QCoreApplication::processEvents();
    auto* status = geometry->findChild<QLabel*>(QStringLiteral("bindingStatus"));
    CHECK(status != nullptr && status->text().contains(QStringLiteral("Skin")));
    CHECK(session.viewport()->scene().parts[0].mesh.positions == rest);

    session.setAnimationMode(true);
    view->setWeightBlock(0);
    QCoreApplication::processEvents();
    CHECK(view->weightBlock() == 0 && session.viewport()->pickMode());
    view->applyWeightSelection({0, 1, 1}, false);
    CHECK(view->weightSelection().size() == 2);
    view->toggleWeightVertex(1);
    CHECK(view->weightSelection().size() == 1);
    view->applyWeightSelection({1}, false);
    view->selectBone(a.bones[0].id);
    QCoreApplication::processEvents();
    auto* assign = view->findChild<QToolButton*>(QStringLiteral("weightSet"));
    CHECK(assign != nullptr && assign->isEnabled());
    if (assign)
        assign->click();
    waitEvaluated(session);
    CHECK(geometry->document().blocks[0].skin.overrides.size() == 2);
    CHECK(geometry->document().blocks[0].skin.vertexCount == 8);

    QCoreApplication::processEvents();
    auto* reset = view->findChild<QToolButton*>(QStringLiteral("weightReset"));
    CHECK(reset != nullptr);
    if (reset)
        reset->click();
    waitEvaluated(session);
    CHECK(geometry->document().blocks[0].skin.overrides.empty());

    CHECK(view->bindRigid(0, child));
    CHECK(geometry->document().blocks[0].skin.armature == 0 && view->weightBlock() == -1);
    CHECK(view->removeArmature(armature));
    CHECK(geometry->animation().bones.empty());
}

void testSkinFile() {
    cad::Document doc;
    doc.blocks.push_back(cad::makeBlock("cube"));
    cad::ensureBlockIds(doc);
    const int armature = cad::addArmature(doc.animation);
    cad::addBone(doc.animation, doc.animation.bones[0].id);
    doc.blocks[0].skin.armature = armature;
    doc.blocks[0].skin.sharpness = 5.0;
    cad::setSkinOverride(doc.blocks[0].skin, 8, 2, {{1, 0.25f}, {2, 0.75f}});
    cad::setSkinOverride(doc.blocks[0].skin, 8, 6, {{2, 1.0f}});
    const QByteArray data = app::serializeProject(doc);
    cad::Document back;
    QString error;
    CHECK(app::parseProject(data, back, &error));
    CHECK(back.animation.armatures.size() == 1 && back.animation.bones.size() == 2);
    CHECK(back.blocks[0].skin.armature == armature && back.blocks[0].skin.sharpness == 5.0);
    CHECK(back.blocks[0].skin.vertexCount == 8 && back.blocks[0].skin.overrides.size() == 2);
    CHECK(back.blocks[0].skin.overrides[0].weights.size() == 2 && back.blocks[0].skin.overrides[1].vertex == 6);

    QByteArray unordered = data;
    unordered.replace("\"vertex\": 6", "\"vertex\": 1");
    CHECK(!app::parseProject(unordered, back, &error) && error.contains(QStringLiteral("skin")));

    QByteArray legacy = data;
    legacy.replace("\"armature\": 1,", "");
    legacy.replace("\"armatures\": [", "\"unused\": [");
    cad::Document migrated;
    CHECK(app::parseProject(legacy, migrated, &error));
    CHECK(migrated.animation.armatures.size() == 1 && migrated.animation.bones[1].armature == migrated.animation.bones[0].armature);
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    testBonesAndKeys();
    testTimeControls();
    testProjectRoundtrip();
    testBinding();
    testBoundMeshMoves();
    testPlayMovesBoundMesh();
    testMainSessionMode();
    testSkin();
    testSkinFile();
    if (failures == 0)
        std::puts("animation-view-test: ok");
    return failures == 0 ? 0 : 1;
}
