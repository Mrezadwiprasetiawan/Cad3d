#include <app/MainSession.h>
#include <app/Picking.h>

#include <app/AnimationView.h>
#include <app/DebugBar.h>
#include <app/Language.h>
#include <app/LibraryStore.h>
#include <app/Evaluator.h>
#include <app/ProjectController.h>
#include <app/SceneView.h>
#include <app/SettingsSession.h>
#include <app/GeometryView.h>
#include <ui/Splitter.h>
#include <app/Viewport.h>

#include <ui/ModeTabBar.h>
#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <cad/blocks.h>
#include <cad/mesh_ops.h>

#include <QDir>
#include <QFileDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>
#include <QKeySequence>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <set>
#include <map>

namespace app {

MainSession::MainSession(QObject* parent)
    : ui::Session(parent), evaluator_(new Evaluator(&cad::build, this)) {
    view()->setOrientation(ui::View::Orientation::Vertical);
    view()->setPadding(0);
    view()->setSpacing(0);

    tabs_ = new ui::TabMenuBar;
    fileTab_ = tabs_->addTab(QString());
    geometryTab_ = tabs_->addTab(QString());
    settingsTab_ = tabs_->addActionTab(QString());
    view()->add(tabs_);
    modes_ = new ui::ModeTabBar;
    modes_->setObjectName(QStringLiteral("modeTabs"));
    modes_->addTab(QString());
    modes_->addTab(QString());
    modes_->addTab(QString());
    view()->add(modes_);

    auto* content = new ui::View(ui::View::Orientation::Horizontal);
    content->setPadding(8);
    auto* split = new ui::Splitter(Qt::Horizontal);
    split->setObjectName(QStringLiteral("panelSplitter"));
    content->add(split, 1);
    geometry_ = new GeometryView;
    viewport_ = new Viewport;
    animation_ = new AnimationView(geometry_);
    leftStack_ = new QStackedWidget;
    leftStack_->addWidget(geometry_);
    leftStack_->addWidget(animation_);
    scene_ = new SceneView(geometry_);
    leftStack_->addWidget(scene_);
    split->add(leftStack_, 1);
    auto* right = new ui::View(ui::View::Orientation::Vertical);
    right->setPadding(0);
    debugBar_ = new DebugBar(viewport_->options());
    right->add(debugBar_);
    right->add(viewport_, 1);
    split->add(right, 2);
    split->setRatio({1, 2});
    view()->add(content, 1);

    QString libraryError;
    std::vector<cad::LibraryMesh> library;
    const bool libraryLoaded = LibraryStore::load(library, &libraryError);
    geometry_->setLibrary(std::move(library));

    cad::Document start;
    start.blocks.push_back(cad::makeBlock("cube"));
    geometry_->setDocument(std::move(start));
    if (!libraryLoaded)
        report(QStringLiteral("pustaka mesh gagal dimuat: %1").arg(libraryError), true);

    connect(debugBar_, &DebugBar::optionsChanged, viewport_, &Viewport::setOptions);
    project_ = new ProjectController(geometry_, this);
    lastDir_ = QDir::homePath();
    connect(project_, &ProjectController::stateChanged, this, &MainSession::updateTitle);

    connect(tabs_, &ui::TabMenuBar::itemActivated, this, [this](int tab, const QString& id) {
        if (tab == fileTab_)
            fileAction(id);
        else if (id == GeometryView::manageLibraryId())
            manageLibrary();
        else {
            setAnimationMode(false);
            geometry_->addBlock(id);
        }
    });
    connect(animation_, &AnimationView::poseChanged, this, &MainSession::updateBones);
    connect(modes_, &ui::ModeTabBar::currentChanged, this, [this](int tab) {
        if (tab == 1)
            setAnimationMode(true);
        else if (tab == 2)
            setSceneMode(true);
        else {
            animationMode_ = false;
            sceneMode_ = false;
            applyMode();
        }
    });
    connect(geometry_, &GeometryView::stageChanged, this, [this] {
        updateStage();
    });
    connect(scene_, &SceneView::selectionChanged, this, &MainSession::updateStage);
    connect(scene_, &SceneView::viewRequested, this, [this](int) {
        debugBar_->setThroughCamera(true);
        updateStage();
    });
    updateStage();

    const auto shortcut = [this](const QKeySequence& keys, const QString& id) {
        auto* sc = new QShortcut(keys, view());
        connect(sc, &QShortcut::activated, this, [this, id] { fileAction(id); });
    };
    shortcut(QKeySequence::New, QStringLiteral("new"));
    shortcut(QKeySequence::Open, QStringLiteral("open"));
    shortcut(QKeySequence::Save, QStringLiteral("save"));
    shortcut(QKeySequence::SaveAs, QStringLiteral("saveAs"));
    shortcut(QKeySequence::Quit, QStringLiteral("quit"));
    const auto historyShortcut = [this](const QKeySequence& keys, bool redo) {
        auto* sc = new QShortcut(keys, view());
        connect(sc, &QShortcut::activated, this, [this, redo] {
            if (redo)
                geometry_->redo();
            else
                geometry_->undo();
        });
    };
    historyShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z), false);
    historyShortcut(QKeySequence(Qt::CTRL | Qt::Key_Y), true);
    historyShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), true);
    connect(geometry_, &GeometryView::libraryChanged, this,
            [this] { tabs_->setGroups(geometryTab_, GeometryView::menuGroups(geometry_->library())); });
    connect(geometry_, &GeometryView::libraryModified, this, [this] {
        QString error;
        if (!LibraryStore::save(geometry_->library(), &error))
            report(QStringLiteral("pustaka mesh gagal disimpan: %1").arg(error), true);
    });
    connect(geometry_, &GeometryView::bakeRequested, this, &MainSession::bakeBlock);
    connect(geometry_, &GeometryView::focusChanged, viewport_, &Viewport::setHighlightFocus);
    connect(geometry_, &GeometryView::pickModeChanged, this, [this] { updatePickMode(); });
    connect(animation_, &AnimationView::weightViewChanged, this, [this] {
        updatePickMode();
        updateWeightView();
    });
    connect(animation_, &AnimationView::weightAssignRequested, this, &MainSession::assignWeights);
    connect(animation_, &AnimationView::weightResetRequested, this, &MainSession::resetWeights);
    connect(viewport_, &Viewport::clicked, this, &MainSession::pickAt);
    connect(viewport_, &Viewport::areaSelected, this, &MainSession::pickArea);
    connect(viewport_, &Viewport::cameraViewNavigated, this,
            [this](Viewport::Navigation kind, double dx, double dy) { navigateCamera(static_cast<int>(kind), dx, dy); });
    connect(viewport_, &Viewport::stageObjectDragged, this, &MainSession::dragStageObject);
    connect(viewport_, &Viewport::exitCameraViewRequested, this, [this] { debugBar_->setThroughCamera(false); });
    connect(geometry_, &GeometryView::changed, this,
            [this] { evaluator_->request(geometry_->document()); });
    connect(evaluator_, &Evaluator::evaluated, this, &MainSession::showResult);

    connect(&Language::instance(), &Language::changed, this, &MainSession::retranslate);
    connect(tabs_, &ui::TabMenuBar::tabTriggered, this, [this](int tab) {
        if (tab == settingsTab_)
            push(new SettingsSession);
    });
    retranslate();
}

void MainSession::retranslate() {
    tabs_->setTabLabel(fileTab_, translate("tab.file"));
    tabs_->setTabLabel(geometryTab_, translate("tab.geometry"));
    modes_->setTabLabel(0, translate("mode.geometry"));
    modes_->setTabLabel(1, translate("mode.animation"));
    modes_->setTabLabel(2, translate("mode.scene"));
    tabs_->setTabLabel(settingsTab_, translate("tab.settings"));
    tabs_->setGroups(fileTab_,
                     {{translate("menu.project"),
                       {{QStringLiteral("new"), translate("menu.project.new")},
                        {QStringLiteral("open"), translate("menu.project.open")},
                        {QStringLiteral("save"), translate("menu.project.save")},
                        {QStringLiteral("saveAs"), translate("menu.project.saveAs")}},
                       {}, 1},
                      {translate("menu.transfer"),
                       {{QStringLiteral("importObj"), translate("menu.transfer.importObj")},
                        {QStringLiteral("exportObj"), translate("menu.transfer.exportObj")}},
                       {}, 1},
                      {translate("menu.app"), {{QStringLiteral("quit"), translate("menu.app.quit")}}, {}, 1}});
    tabs_->setGroups(geometryTab_, GeometryView::menuGroups(geometry_->library()));

    updateTitle();
}

void MainSession::onLeave() {
    animation_->pause();
    tabs_->closeMenu();
}

void MainSession::onEnter() {
    updateTitle();
    evaluator_->requestNow(geometry_->document());
}

namespace {

const cad::Block* blockByPreorder(const std::vector<cad::Block>& blocks, int target, int& counter) {
    for (const cad::Block& block : blocks) {
        if (counter++ == target)
            return &block;
        if (const cad::Block* found = blockByPreorder(block.children, target, counter))
            return found;
    }
    return nullptr;
}

}  // namespace

QString MainSession::askLibraryName(const QString& suggestion) {
    if (namer_)
        return namer_(suggestion);
    bool accepted = false;
    const QString name = QInputDialog::getText(view(), translate("dialog.libraryName.title"),
                                               translate("dialog.libraryName.label"), QLineEdit::Normal, suggestion, &accepted);
    return accepted ? name : QString();
}

void MainSession::bakeBlock(int block) {
    const cad::EvalResult fresh = cad::build(geometry_->document());
    for (const cad::Part& part : fresh.scene.parts) {
        if (part.block != block)
            continue;
        if (part.mesh.empty()) {
            report(translate("status.bake.noMesh"), true);
            return;
        }
        int counter = 0;
        const cad::Block* source = blockByPreorder(geometry_->document().blocks, block, counter);
        QString suggestion;
        if (source && !source->name.empty())
            suggestion = QString::fromStdString(source->name);
        else if (source)
            suggestion = translateOr(QStringLiteral("block.") + QString::fromStdString(source->type),
                                     QString::fromStdString(part.name));
        else
            suggestion = QString::fromStdString(part.name);
        const QString chosen = askLibraryName(suggestion).trimmed();
        if (chosen.isEmpty())
            return;
        geometry_->addToLibrary(chosen,
                                std::make_shared<const cad::Mesh>(cad::bakeTransform(part.mesh, part.transform)));
        report(translate("status.bake.saved", {QString::fromStdString(geometry_->library().back().name)}), false);
        return;
    }
    report(translate("status.bake.noResult"), true);
}

void MainSession::manageLibrary() {
    QDialog dialog(view());
    dialog.setWindowTitle(translate("dialog.library.title"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* list = new QListWidget;
    layout->addWidget(list);
    auto* buttons = new QDialogButtonBox;
    auto* rename = buttons->addButton(translate("dialog.library.rename"), QDialogButtonBox::ActionRole);
    auto* remove = buttons->addButton(translate("dialog.library.delete"), QDialogButtonBox::ActionRole);
    buttons->addButton(translate("dialog.library.close"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    const auto refill = [this, list, rename, remove](int select) {
        list->clear();
        for (const cad::LibraryMesh& entry : geometry_->library())
            list->addItem(QString::fromStdString(entry.name));
        if (list->count() > 0)
            list->setCurrentRow(qBound(0, select, list->count() - 1));
        rename->setEnabled(list->count() > 0);
        remove->setEnabled(list->count() > 0);
    };
    refill(0);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(rename, &QPushButton::clicked, &dialog, [this, list, refill, &dialog] {
        const int row = list->currentRow();
        if (row < 0)
            return;
        bool accepted = false;
        const QString name = QInputDialog::getText(&dialog, translate("dialog.libraryName.title"),
                                                   translate("dialog.libraryName.label"), QLineEdit::Normal,
                                                   list->currentItem()->text(), &accepted);
        if (accepted && !name.trimmed().isEmpty()) {
            geometry_->renameLibrary(row, name);
            refill(row);
        }
    });
    connect(remove, &QPushButton::clicked, &dialog, [this, list, refill] {
        const int row = list->currentRow();
        if (row >= 0 && geometry_->removeFromLibrary(row))
            refill(row);
    });
    dialog.exec();
}

void MainSession::setAnimationMode(bool on) {
    if (animationMode_ == on && !(on && sceneMode_))
        return;
    animationMode_ = on;
    if (on)
        sceneMode_ = false;
    applyMode();
}

void MainSession::setSceneMode(bool on) {
    if (sceneMode_ == on && !(on && animationMode_))
        return;
    sceneMode_ = on;
    if (on)
        animationMode_ = false;
    applyMode();
}

void MainSession::applyMode() {
    modes_->setCurrent(animationMode_ ? 1 : sceneMode_ ? 2 : 0);
    if (!animationMode_)
        animation_->pause();
    QWidget* left = geometry_;
    if (animationMode_)
        left = animation_;
    else if (sceneMode_)
        left = scene_;
    leftStack_->setCurrentWidget(left);
    updatePickMode();
    updateBones();
}

void MainSession::updatePickMode() {
    bool on = false;
    if (animationMode_) {
        on = animation_->weightBlock() >= 0;
    } else if (!sceneMode_) {
        int block = 0, modifier = 0;
        cad::SelectionKind kind = cad::SelectionKind::Face;
        on = geometry_->pickTarget(block, modifier, kind);
    }
    viewport_->setPickMode(on);
}

void MainSession::updateStage() {
    const cad::Stage& lit = geometry_->stage();
    const bool hasLight = std::any_of(lit.lights.begin(), lit.lights.end(), [](const cad::Light& l) { return l.enabled; });
    viewport_->setSceneLighting((animationMode_ || sceneMode_) && hasLight);
    const double frame = (animationMode_ || sceneMode_) ? animation_->frame() : 0.0;
    const cad::Stage& stage = geometry_->stage();
    viewport_->setStage(cad::evaluateStage(stage, geometry_->animation(), frame), stage.activeCamera,
                        sceneMode_ ? scene_->selectedId() : 0, sceneMode_);
}

void MainSession::updateBones() {
    if (animationMode_ || sceneMode_) {
        viewport_->setPose(animationMode_ ? animation_->pose() : std::vector<cad::PoseBone>{},
                           animationMode_ ? animation_->selectedIndex() : -1);
        std::map<int, std::array<double, 16>> transforms;
        const std::vector<cad::Bone>& bones = geometry_->animation().bones;
        const auto& deltas = animation_->deltas();
        for (std::size_t i = 0; i < bones.size() && i < deltas.size(); ++i)
            transforms[bones[i].id] = deltas[i];
        viewport_->setBoneTransforms(std::move(transforms));
    } else {
        viewport_->setPose({}, -1);
        viewport_->setBoneTransforms({});
    }
    pushScene();
    updateWeightView();
    updateStage();
}

const std::vector<cad::VertexInfluences>& MainSession::influencesFor(std::size_t part) {
    if (skinCache_.size() < baseScene_.parts.size())
        skinCache_.resize(baseScene_.parts.size());
    SkinCacheEntry& entry = skinCache_[part];
    const cad::Part& p = baseScene_.parts[part];
    const std::size_t signature = cad::influenceSignature(geometry_->animation(), p.skin, p.mesh.positions.size() / 3);
    if (!entry.valid || entry.signature != signature) {
        entry.influences = cad::computeInfluences(p.mesh, p.transform, geometry_->animation(), p.skin);
        entry.signature = signature;
        entry.valid = true;
    }
    return entry.influences;
}

void MainSession::pushScene() {
    if (!haveBase_)
        return;
    const bool posing = animationMode_ || sceneMode_;
    const bool anySkin = std::any_of(baseScene_.parts.begin(), baseScene_.parts.end(),
                                     [](const cad::Part& part) { return part.skin.armature != 0; });
    if (!posing || !anySkin) {
        if (shownDeformed_ || baseDirty_) {
            viewport_->setScene(baseScene_);
            shownDeformed_ = false;
            baseDirty_ = false;
        }
        return;
    }
    cad::Scene scene = baseScene_;
    const auto deltas = cad::boneDeltas(geometry_->animation(), animation_->frame());
    for (std::size_t i = 0; i < scene.parts.size(); ++i) {
        if (scene.parts[i].skin.armature == 0)
            continue;
        const auto& influences = influencesFor(i);
        if (influences.empty())
            continue;
        scene.parts[i].mesh.positions =
            cad::skinPositions(baseScene_.parts[i].mesh, baseScene_.parts[i].transform, influences, geometry_->animation(), deltas);
    }
    viewport_->setScene(scene);
    shownDeformed_ = true;
    baseDirty_ = false;
}

int MainSession::weightPartIndex() const {
    const int order = animationMode_ ? animation_->weightBlock() : -1;
    if (order < 0)
        return -1;
    for (std::size_t i = 0; i < baseScene_.parts.size(); ++i)
        if (baseScene_.parts[i].block == order && baseScene_.parts[i].skin.armature != 0)
            return static_cast<int>(i);
    return -1;
}

void MainSession::updateWeightView() {
    const int part = weightPartIndex();
    if (part < 0) {
        viewport_->clearWeightOverlay();
        return;
    }
    const auto& influences = influencesFor(static_cast<std::size_t>(part));
    const int bone = animation_->selectedBone();
    std::vector<float> weights;
    if (animation_->showWeights() && bone != 0 && !influences.empty()) {
        weights.assign(influences.size(), 0.0f);
        for (std::size_t v = 0; v < influences.size(); ++v)
            for (const cad::Influence& i : influences[v])
                if (i.bone == bone)
                    weights[v] = i.weight;
    }
    const std::set<int>& selection = animation_->weightSelection();
    viewport_->setWeightOverlay(part, std::move(weights), std::vector<int>(selection.begin(), selection.end()));

    QString info;
    if (!selection.empty() && !influences.empty()) {
        const int first = *selection.begin();
        if (static_cast<std::size_t>(first) < influences.size()) {
            QStringList parts;
            for (const cad::Influence& i : influences[static_cast<std::size_t>(first)]) {
                const cad::Bone* b = cad::findBone(geometry_->animation(), i.bone);
                parts << QStringLiteral("%1 %2").arg(b ? QString::fromStdString(b->name) : QString::number(i.bone))
                             .arg(static_cast<double>(i.weight), 0, 'f', 2);
            }
            info = translate("anim.weight.info", {QString::number(first), parts.join(QStringLiteral(" · "))});
        }
    }
    animation_->setWeightInfo(info);
}

void MainSession::assignWeights(int order, const std::vector<int>& vertices, int bone, double weight) {
    const int part = weightPartIndex();
    const cad::Bone* target = cad::findBone(geometry_->animation(), bone);
    if (part < 0 || !target || baseScene_.parts[static_cast<std::size_t>(part)].block != order)
        return;
    const cad::Part& p = baseScene_.parts[static_cast<std::size_t>(part)];
    if (target->armature != p.skin.armature) {
        animation_->showStatus(translate("anim.status.otherArmature"), true);
        return;
    }
    const auto& influences = influencesFor(static_cast<std::size_t>(part));
    std::map<int, std::vector<cad::Influence>> changes;
    for (int v : vertices)
        if (v >= 0 && static_cast<std::size_t>(v) < influences.size())
            changes[v] = cad::assignInfluence(influences[static_cast<std::size_t>(v)], bone, weight);
    geometry_->setSkinOverrides(order, static_cast<int>(p.mesh.positions.size() / 3), changes);
}

void MainSession::resetWeights(int order, const std::vector<int>& vertices) {
    const int part = weightPartIndex();
    if (part < 0 || baseScene_.parts[static_cast<std::size_t>(part)].block != order)
        return;
    const cad::Part& p = baseScene_.parts[static_cast<std::size_t>(part)];
    std::map<int, std::vector<cad::Influence>> changes;
    for (int v : vertices)
        changes[v] = {};
    geometry_->setSkinOverrides(order, static_cast<int>(p.mesh.positions.size() / 3), changes);
}

void MainSession::pickWeightVertices(const QPolygonF& region, bool subtract, const QPointF* click) {
    const int part = weightPartIndex();
    if (part < 0)
        return;
    const cad::Part& shown = viewport_->scene().parts[static_cast<std::size_t>(part)];
    const QSizeF size(viewport_->size());
    const QMatrix4x4 vp = viewport_->viewProjection();
    std::unique_ptr<DepthMap> depth;
    if (!viewport_->options().xray)
        depth = std::make_unique<DepthMap>(viewport_->scene(), vp, size);
    const QMatrix4x4 model = matrixFromColumns(shown.transform);
    std::vector<int> found = pickElementsInRegion(shown.mesh, cad::SelectionKind::Vertex, model, vp, size, region, depth.get());
    if (click) {
        int best = -1;
        double bestDistance = 1e300;
        for (int v : found) {
            const QVector4D clip = vp * model * QVector4D(shown.mesh.positions[static_cast<std::size_t>(v) * 3],
                                                           shown.mesh.positions[static_cast<std::size_t>(v) * 3 + 1],
                                                           shown.mesh.positions[static_cast<std::size_t>(v) * 3 + 2], 1.0f);
            const QPointF at((clip.x() / clip.w() * 0.5 + 0.5) * size.width(), (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * size.height());
            const double d = std::hypot(at.x() - click->x(), at.y() - click->y());
            if (d < bestDistance) {
                bestDistance = d;
                best = v;
            }
        }
        if (best >= 0)
            animation_->toggleWeightVertex(best);
        return;
    }
    animation_->applyWeightSelection(found, subtract);
}

void MainSession::pickAt(const QPointF& position) {
    if (sceneMode_) {
        const cad::StagePose pose = cad::evaluateStage(geometry_->stage(), geometry_->animation(), animation_->frame());
        std::vector<StagePoint> points;
        for (const cad::CameraPose& c : pose.cameras)
            points.push_back({c.id, {c.world[12], c.world[13], c.world[14]}});
        for (const cad::LightPose& l : pose.lights)
            points.push_back({l.id, l.position});
        const int id = pickStageObject(points, viewport_->viewProjection(), QSizeF(viewport_->size()), position);
        if (id != 0)
            scene_->selectObject(id);
        return;
    }
    if (animationMode_ && animation_->weightBlock() >= 0) {
        QPolygonF near;
        near << position + QPointF(-8, -8) << position + QPointF(8, -8) << position + QPointF(8, 8) << position + QPointF(-8, 8);
        pickWeightVertices(near, false, &position);
        return;
    }
    if (animationMode_) {
        const int index = pickBone(animation_->pose(), viewport_->viewProjection(), QSizeF(viewport_->size()), position);
        if (index >= 0)
            animation_->selectBone(geometry_->animation().bones[static_cast<std::size_t>(index)].id);
        return;
    }
    int block = 0, modifier = 0;
    cad::SelectionKind kind = cad::SelectionKind::Face;
    if (!geometry_->pickTarget(block, modifier, kind))
        return;
    cad::EvalOptions options;
    options.pickBlock = block;
    options.pickModifier = modifier;
    const cad::EvalResult fresh = cad::build(geometry_->document(), options);
    if (!fresh.pick.valid)
        return;
    const int element = pickElement(fresh.pick.mesh, fresh.pick.kind, matrixFromColumns(fresh.pick.transform),
                                    viewport_->viewProjection(), QSizeF(viewport_->size()), position);
    geometry_->togglePickedElement(element);
}

void MainSession::pickArea(const QPolygonF& region, bool subtract) {
    if (animationMode_ && animation_->weightBlock() >= 0) {
        pickWeightVertices(region, subtract, nullptr);
        return;
    }
    if (animationMode_ || sceneMode_)
        return;
    int block = 0, modifier = 0;
    cad::SelectionKind kind = cad::SelectionKind::Face;
    if (!geometry_->pickTarget(block, modifier, kind))
        return;
    cad::EvalOptions options;
    options.pickBlock = block;
    options.pickModifier = modifier;
    const cad::EvalResult fresh = cad::build(geometry_->document(), options);
    if (!fresh.pick.valid)
        return;
    const QSizeF size(viewport_->size());
    std::unique_ptr<DepthMap> depth;
    if (!viewport_->options().xray)
        depth = std::make_unique<DepthMap>(viewport_->scene(), viewport_->viewProjection(), size);
    const std::vector<int> elements =
        pickElementsInRegion(fresh.pick.mesh, fresh.pick.kind, matrixFromColumns(fresh.pick.transform),
                             viewport_->viewProjection(), size, region, depth.get());
    geometry_->applyPickedElements(elements, subtract);
}

void MainSession::navigateCamera(int kind, double dx, double dy) {
    cad::Stage stage = geometry_->stage();
    cad::CameraObject* camera = cad::findCamera(stage, stage.activeCamera);
    if (!camera)
        return;
    switch (static_cast<Viewport::Navigation>(kind)) {
    case Viewport::Navigation::Orbit:
        cad::orbitPlacement(camera->position, camera->rotation, camera->aim, camera->target, -dx * 0.008, dy * 0.008);
        break;
    case Viewport::Navigation::Pan: {
        const double distance = std::max(1.0, std::hypot(camera->position[0] - camera->target[0],
                                                          camera->position[1] - camera->target[1],
                                                          camera->position[2] - camera->target[2]));
        const double perPixel = 2.0 * distance * std::tan(camera->fov * 0.5 * 3.14159265358979 / 180.0) /
                                std::max(1.0, viewport_->cameraFrame().height());
        cad::panPlacement(camera->position, camera->rotation, camera->aim, camera->target, -dx * perPixel, dy * perPixel);
        break;
    }
    case Viewport::Navigation::Zoom:
        cad::dollyPlacement(camera->position, camera->rotation, camera->aim, camera->target, std::pow(0.88, dx));
        break;
    }
    geometry_->setStage(std::move(stage), QStringLiteral("navigate:camera"));
}

void MainSession::dragStageObject(int id, const QVector3D& delta) {
    cad::Stage stage = geometry_->stage();
    std::array<double, 3>* position = nullptr;
    if (cad::CameraObject* c = cad::findCamera(stage, id))
        position = &c->position;
    else if (cad::Light* l = cad::findLight(stage, id))
        position = &l->position;
    if (!position)
        return;
    (*position)[0] += delta.x();
    (*position)[1] += delta.y();
    (*position)[2] += delta.z();
    geometry_->setStage(std::move(stage), QStringLiteral("drag:%1").arg(id));
    if (scene_->selectedId() != id)
        scene_->selectObject(id);
}

void MainSession::showResult() {
    const cad::EvalResult& result = evaluator_->result();
    if (result.ok()) {
        baseScene_ = result.scene;
        haveBase_ = true;
        baseDirty_ = true;
        skinCache_.clear();
        pushScene();
        updateWeightView();
    }
    geometry_->setSelectionInfos(result.selections);

    QStringList errorLines;
    QStringList warningLines;
    for (const cad::Diagnostic& d : result.diagnostics) {
        const QString where = d.block >= 0 ? translate("status.block", {QString::number(d.block + 1)}) : QString();
        const QString line = where + QString::fromStdString(d.message);
        (d.severity == cad::Severity::Error ? errorLines : warningLines) << line;
    }

    auto firstThree = [](QStringList lines) {
        const int extra = static_cast<int>(lines.size()) - 3;
        lines = lines.mid(0, 3);
        if (extra > 0)
            lines << translate("status.more", {QString::number(extra)});
        return lines.join(QLatin1Char('\n'));
    };

    if (!errorLines.isEmpty()) {
        geometry_->setStatus(firstThree(errorLines), true);
        return;
    }
    QString text = translate("status.ok", {QString::number(result.scene.parts.size())});
    if (!warningLines.isEmpty())
        text += QLatin1Char('\n') + firstThree(warningLines);
    geometry_->setStatus(text, false);
}

}  // namespace app

namespace app {

void MainSession::updateTitle() {
    view()->window()->setWindowTitle(
        QStringLiteral("%1%2 - CAD3D").arg(project_->isDirty() ? QStringLiteral("*") : QString(), project_->displayName()));
}

void MainSession::report(const QString& text, bool error) {
    geometry_->setStatus(text, error);
    animation_->showStatus(text, error);
}

QString MainSession::choose(FileChoice choice, const QString& suggestion) {
    if (chooser_)
        return chooser_(choice, suggestion);
    switch (choice) {
    case FileChoice::Open:
        return QFileDialog::getOpenFileName(view(), translate("dialog.open.title"), suggestion,
                                            translate("dialog.open.filter"));
    case FileChoice::Save:
        return QFileDialog::getSaveFileName(view(), translate("dialog.save.title"), suggestion,
                                            translate("dialog.save.filter"));
    case FileChoice::ImportObj:
        return QFileDialog::getOpenFileName(view(), translate("dialog.import.title"), suggestion,
                                            translate("dialog.import.filter"));
    case FileChoice::ExportObj:
        return QFileDialog::getSaveFileName(view(), translate("dialog.export.title"), suggestion,
                                            translate("dialog.export.filter"));
    }
    return {};
}

MainSession::Decision MainSession::confirm(const QString& name) {
    if (confirmer_)
        return confirmer_(name);
    QMessageBox box(QMessageBox::Question, QStringLiteral("CAD3D"),
                    translate("dialog.confirm.text", {name}), QMessageBox::NoButton,
                    view()->window());
    QPushButton* save = box.addButton(translate("dialog.confirm.save"), QMessageBox::AcceptRole);
    QPushButton* discard = box.addButton(translate("dialog.confirm.discard"), QMessageBox::DestructiveRole);
    box.addButton(translate("dialog.confirm.cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(save);
    box.exec();
    if (box.clickedButton() == save)
        return Decision::Save;
    if (box.clickedButton() == discard)
        return Decision::Discard;
    return Decision::Cancel;
}

bool MainSession::confirmDiscard() {
    if (!project_->isDirty())
        return true;
    switch (confirm(project_->displayName())) {
    case Decision::Save:
        return saveCurrent();
    case Decision::Discard:
        return true;
    case Decision::Cancel:
        break;
    }
    return false;
}

bool MainSession::canClose() {
    return confirmDiscard();
}

bool MainSession::saveCurrent() {
    if (!project_->hasPath())
        return saveAsFlow();
    QString error;
    if (!project_->save(&error)) {
        report(translate("status.saveFailed", {error}), true);
        return false;
    }
    report(translate("status.saved", {project_->path()}), false);
    return true;
}

bool MainSession::saveAsFlow() {
    const QString suggestion =
        project_->hasPath() ? project_->path() : QDir(lastDir_).filePath(QStringLiteral("proyek.cad3d"));
    QString path = choose(FileChoice::Save, suggestion);
    if (path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".cad3d");
    lastDir_ = QFileInfo(path).absolutePath();

    QString error;
    if (!project_->saveAs(path, &error)) {
        report(translate("status.saveFailed", {error}), true);
        return false;
    }
    report(translate("status.saved", {path}), false);
    return true;
}

void MainSession::fileAction(const QString& id) {
    QString error;
    if (id == QStringLiteral("new")) {
        if (!confirmDiscard())
            return;
        project_->newProject();
        report(translate("status.newProject"), false);
    } else if (id == QStringLiteral("open")) {
        if (!confirmDiscard())
            return;
        const QString path = choose(FileChoice::Open, lastDir_);
        if (path.isEmpty())
            return;
        lastDir_ = QFileInfo(path).absolutePath();
        if (!project_->open(path, &error))
            report(translate("status.openFailed", {error}), true);
        else
            report(translate("status.opened", {path}), false);
    } else if (id == QStringLiteral("save")) {
        saveCurrent();
    } else if (id == QStringLiteral("saveAs")) {
        saveAsFlow();
    } else if (id == QStringLiteral("importObj")) {
        const QString path = choose(FileChoice::ImportObj, lastDir_);
        if (path.isEmpty())
            return;
        lastDir_ = QFileInfo(path).absolutePath();
        int count = 0;
        if (!project_->importObj(path, &error, &count))
            report(translate("status.importFailed", {error}), true);
        else
            report(translate("status.imported", {QString::number(count), QFileInfo(path).fileName()}), false);
    } else if (id == QStringLiteral("exportObj")) {
        const QString base = project_->hasPath() ? QFileInfo(project_->path()).completeBaseName() : QStringLiteral("model");
        QString path = choose(FileChoice::ExportObj, QDir(lastDir_).filePath(base + QStringLiteral(".obj")));
        if (path.isEmpty())
            return;
        if (QFileInfo(path).suffix().isEmpty())
            path += QStringLiteral(".obj");
        lastDir_ = QFileInfo(path).absolutePath();
        if (!project_->exportObj(path, &error))
            report(translate("status.exportFailed", {error}), true);
        else
            report(translate("status.exported", {path}), false);
    } else if (id == QStringLiteral("quit")) {
        view()->window()->close();
    }
}

}  // namespace app
