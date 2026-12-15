#include <app/MainSession.h>
#include <app/Picking.h>

#include <app/AnimationView.h>
#include <app/DebugBar.h>
#include <app/Language.h>
#include <app/LibraryStore.h>
#include <app/Evaluator.h>
#include <app/ProjectController.h>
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

#include <array>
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
    connect(modes_, &ui::ModeTabBar::currentChanged, this, [this](int tab) { setAnimationMode(tab == 1); });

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
    connect(geometry_, &GeometryView::pickModeChanged, viewport_, &Viewport::setPickMode);
    connect(viewport_, &Viewport::clicked, this, &MainSession::pickAt);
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
    if (animationMode_ == on)
        return;
    animationMode_ = on;
    modes_->setCurrent(on ? 1 : 0);
    if (!on)
        animation_->pause();
    leftStack_->setCurrentWidget(on ? static_cast<QWidget*>(animation_) : static_cast<QWidget*>(geometry_));
    int block = 0, modifier = 0;
    cad::SelectionKind kind = cad::SelectionKind::Face;
    viewport_->setPickMode(!on && geometry_->pickTarget(block, modifier, kind));
    updateBones();
}

void MainSession::updateBones() {
    if (animationMode_) {
        viewport_->setPose(animation_->pose(), animation_->selectedIndex());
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
}

void MainSession::pickAt(const QPointF& position) {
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

void MainSession::showResult() {
    const cad::EvalResult& result = evaluator_->result();
    if (result.ok())
        viewport_->setScene(result.scene);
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
    animation_->setStatus(text, error);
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
