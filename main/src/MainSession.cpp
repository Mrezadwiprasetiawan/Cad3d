#include <app/MainSession.h>

#include <app/DebugBar.h>
#include <app/Language.h>
#include <app/Evaluator.h>
#include <app/ProjectController.h>
#include <app/SettingsSession.h>
#include <app/GeometryView.h>
#include <app/Viewport.h>

#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <cad/blocks.h>
#include <cad/mesh_ops.h>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>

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

    auto* content = new ui::View(ui::View::Orientation::Horizontal);
    content->setPadding(8);
    geometry_ = new GeometryView;
    viewport_ = new Viewport;
    content->add(geometry_, 1);
    auto* right = new ui::View(ui::View::Orientation::Vertical);
    right->setPadding(0);
    debugBar_ = new DebugBar(viewport_->options());
    right->add(debugBar_);
    right->add(viewport_, 1);
    content->add(right, 2);
    view()->add(content, 1);

    cad::Document start;
    start.blocks.push_back(cad::makeBlock("cube"));
    geometry_->setDocument(std::move(start));

    connect(debugBar_, &DebugBar::optionsChanged, viewport_, &Viewport::setOptions);
    project_ = new ProjectController(geometry_, this);
    lastDir_ = QDir::homePath();
    connect(project_, &ProjectController::stateChanged, this, &MainSession::updateTitle);

    connect(tabs_, &ui::TabMenuBar::itemActivated, this, [this](int tab, const QString& id) {
        if (tab == fileTab_)
            fileAction(id);
        else
            geometry_->addBlock(id);
    });

    const auto shortcut = [this](const QKeySequence& keys, const QString& id) {
        auto* sc = new QShortcut(keys, view());
        connect(sc, &QShortcut::activated, this, [this, id] { fileAction(id); });
    };
    shortcut(QKeySequence::New, QStringLiteral("new"));
    shortcut(QKeySequence::Open, QStringLiteral("open"));
    shortcut(QKeySequence::Save, QStringLiteral("save"));
    shortcut(QKeySequence::SaveAs, QStringLiteral("saveAs"));
    shortcut(QKeySequence::Quit, QStringLiteral("quit"));
    connect(geometry_, &GeometryView::libraryChanged, this,
            [this] { tabs_->setGroups(geometryTab_, GeometryView::menuGroups(geometry_->library())); });
    connect(geometry_, &GeometryView::bakeRequested, this, &MainSession::bakeBlock);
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
    tabs_->closeMenu();
}

void MainSession::onEnter() {
    updateTitle();
    evaluator_->requestNow(geometry_->document());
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
        geometry_->addToLibrary(QString::fromStdString(part.name),
                                std::make_shared<const cad::Mesh>(cad::bakeTransform(part.mesh, part.transform)));
        report(translate("status.bake.saved", {QString::fromStdString(geometry_->library().back().name)}), false);
        return;
    }
    report(translate("status.bake.noResult"), true);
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
