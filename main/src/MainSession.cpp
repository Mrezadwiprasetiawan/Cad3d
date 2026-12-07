#include <app/MainSession.h>

#include <app/DebugBar.h>
#include <app/Evaluator.h>
#include <app/ProjectController.h>
#include <app/GeometryView.h>
#include <app/Viewport.h>

#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <cad/blocks.h>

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
    fileTab_ = tabs_->addTab(QStringLiteral("File"));
    geometryTab_ = tabs_->addTab(QStringLiteral("Geometri"));
    tabs_->setGroups(fileTab_,
                     {{QStringLiteral("Proyek"),
                       {{QStringLiteral("new"), QStringLiteral("Baru (Ctrl+N)")},
                        {QStringLiteral("open"), QStringLiteral("Buka... (Ctrl+O)")},
                        {QStringLiteral("save"), QStringLiteral("Simpan (Ctrl+S)")},
                        {QStringLiteral("saveAs"), QStringLiteral("Simpan sebagai... (Ctrl+Shift+S)")}},
                       {}, 1},
                      {QStringLiteral("Impor dan ekspor"),
                       {{QStringLiteral("importObj"), QStringLiteral("Impor OBJ...")},
                        {QStringLiteral("exportObj"), QStringLiteral("Ekspor OBJ...")}},
                       {}, 1},
                      {QStringLiteral("Aplikasi"), {{QStringLiteral("quit"), QStringLiteral("Keluar (Ctrl+Q)")}}, {}, 1}});
    tabs_->setGroups(geometryTab_, GeometryView::menuGroups());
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
    connect(geometry_, &GeometryView::changed, this,
            [this] { evaluator_->request(geometry_->document()); });
    connect(evaluator_, &Evaluator::evaluated, this, &MainSession::showResult);
}

void MainSession::onEnter() {
    updateTitle();
    evaluator_->requestNow(geometry_->document());
}

void MainSession::showResult() {
    const cad::EvalResult& result = evaluator_->result();
    if (result.ok())
        viewport_->setScene(result.scene);

    QStringList errorLines;
    QStringList warningLines;
    for (const cad::Diagnostic& d : result.diagnostics) {
        const QString where = d.block >= 0 ? QStringLiteral("Block %1: ").arg(d.block + 1) : QString();
        const QString line = where + QString::fromStdString(d.message);
        (d.severity == cad::Severity::Error ? errorLines : warningLines) << line;
    }

    auto firstThree = [](QStringList lines) {
        const int extra = static_cast<int>(lines.size()) - 3;
        lines = lines.mid(0, 3);
        if (extra > 0)
            lines << QStringLiteral("(+%1 lain)").arg(extra);
        return lines.join(QLatin1Char('\n'));
    };

    if (!errorLines.isEmpty()) {
        geometry_->setStatus(firstThree(errorLines), true);
        return;
    }
    QString text = QStringLiteral("OK: %1 bagian").arg(result.scene.parts.size());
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
        return QFileDialog::getOpenFileName(view(), QStringLiteral("Buka proyek"), suggestion,
                                            QStringLiteral("Proyek CAD3D (*.cad3d);;Semua berkas (*)"));
    case FileChoice::Save:
        return QFileDialog::getSaveFileName(view(), QStringLiteral("Simpan proyek"), suggestion,
                                            QStringLiteral("Proyek CAD3D (*.cad3d)"));
    case FileChoice::ImportObj:
        return QFileDialog::getOpenFileName(view(), QStringLiteral("Impor OBJ"), suggestion,
                                            QStringLiteral("Wavefront OBJ (*.obj);;Semua berkas (*)"));
    case FileChoice::ExportObj:
        return QFileDialog::getSaveFileName(view(), QStringLiteral("Ekspor OBJ"), suggestion,
                                            QStringLiteral("Wavefront OBJ (*.obj)"));
    }
    return {};
}

MainSession::Decision MainSession::confirm(const QString& name) {
    if (confirmer_)
        return confirmer_(name);
    QMessageBox box(QMessageBox::Question, QStringLiteral("CAD3D"),
                    QStringLiteral("Simpan perubahan pada \"%1\"?").arg(name), QMessageBox::NoButton,
                    view()->window());
    QPushButton* save = box.addButton(QStringLiteral("Simpan"), QMessageBox::AcceptRole);
    QPushButton* discard = box.addButton(QStringLiteral("Buang"), QMessageBox::DestructiveRole);
    box.addButton(QStringLiteral("Batal"), QMessageBox::RejectRole);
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
        report(QStringLiteral("Gagal menyimpan: %1").arg(error), true);
        return false;
    }
    report(QStringLiteral("Tersimpan: %1").arg(project_->path()), false);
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
        report(QStringLiteral("Gagal menyimpan: %1").arg(error), true);
        return false;
    }
    report(QStringLiteral("Tersimpan: %1").arg(path), false);
    return true;
}

void MainSession::fileAction(const QString& id) {
    QString error;
    if (id == QStringLiteral("new")) {
        if (!confirmDiscard())
            return;
        project_->newProject();
        report(QStringLiteral("Proyek baru"), false);
    } else if (id == QStringLiteral("open")) {
        if (!confirmDiscard())
            return;
        const QString path = choose(FileChoice::Open, lastDir_);
        if (path.isEmpty())
            return;
        lastDir_ = QFileInfo(path).absolutePath();
        if (!project_->open(path, &error))
            report(QStringLiteral("Gagal membuka: %1").arg(error), true);
        else
            report(QStringLiteral("Dibuka: %1").arg(path), false);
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
            report(QStringLiteral("Gagal impor: %1").arg(error), true);
        else
            report(QStringLiteral("Impor: %1 objek dari %2").arg(count).arg(QFileInfo(path).fileName()), false);
    } else if (id == QStringLiteral("exportObj")) {
        const QString base = project_->hasPath() ? QFileInfo(project_->path()).completeBaseName() : QStringLiteral("model");
        QString path = choose(FileChoice::ExportObj, QDir(lastDir_).filePath(base + QStringLiteral(".obj")));
        if (path.isEmpty())
            return;
        if (QFileInfo(path).suffix().isEmpty())
            path += QStringLiteral(".obj");
        lastDir_ = QFileInfo(path).absolutePath();
        if (!project_->exportObj(path, &error))
            report(QStringLiteral("Gagal ekspor: %1").arg(error), true);
        else
            report(QStringLiteral("Diekspor: %1").arg(path), false);
    } else if (id == QStringLiteral("quit")) {
        view()->window()->close();
    }
}

}  // namespace app
