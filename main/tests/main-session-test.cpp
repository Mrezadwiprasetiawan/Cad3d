#include <app/Language.h>
#include <app/LibraryStore.h>
#include <app/GeometryView.h>
#include <app/MainSession.h>
#include <app/ProjectController.h>

#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <QApplication>
#include <QFile>
#include <QTemporaryDir>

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

using Choice = app::MainSession::FileChoice;
using Decision = app::MainSession::Decision;

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    QTemporaryDir dir;
    CHECK(dir.isValid());
    app::LibraryStore::setPath(dir.filePath("library.cad3dlib"));

    app::MainSession session;
    app::GeometryView* geometry = session.geometryView();
    app::ProjectController* project = session.project();

    QString nextPath;
    int chooserCalls = 0;
    Choice lastChoice = Choice::Open;
    session.setFileChooser([&](Choice choice, const QString&) {
        ++chooserCalls;
        lastChoice = choice;
        return nextPath;
    });
    Decision nextDecision = Decision::Cancel;
    int confirmCalls = 0;
    session.setConfirmer([&](const QString&) {
        ++confirmCalls;
        return nextDecision;
    });

    CHECK(session.fileTab() != session.geometryTab());
    CHECK(geometry->document().blocks.size() == 1);
    CHECK(!project->isDirty());

    nextPath = dir.filePath("a");
    session.fileAction("save");
    CHECK(chooserCalls == 1 && lastChoice == Choice::Save);
    CHECK(QFile::exists(dir.filePath("a.cad3d")));
    CHECK(project->displayName() == "a.cad3d");
    CHECK(session.view()->window()->windowTitle() == "a.cad3d - CAD3D");

    geometry->addBlock("sphere");
    CHECK(project->isDirty());
    CHECK(session.view()->window()->windowTitle() == "*a.cad3d - CAD3D");

    session.fileAction("save");
    CHECK(chooserCalls == 1);
    CHECK(!project->isDirty());

    geometry->addBlock("torus");
    nextDecision = Decision::Cancel;
    emit session.tabs()->itemActivated(session.fileTab(), "new");
    CHECK(confirmCalls == 1);
    CHECK(geometry->document().blocks.size() == 3);
    CHECK(!session.canClose());
    CHECK(confirmCalls == 2);

    nextDecision = Decision::Discard;
    CHECK(session.canClose());
    session.fileAction("new");
    CHECK(confirmCalls == 4);
    CHECK(geometry->document().blocks.empty());
    CHECK(session.view()->window()->windowTitle() == "Tanpa judul - CAD3D");
    CHECK(session.canClose());
    CHECK(confirmCalls == 4);

    nextPath = dir.filePath("a.cad3d");
    session.fileAction("open");
    CHECK(geometry->document().blocks.size() == 2);
    CHECK(project->path() == dir.filePath("a.cad3d"));

    geometry->addBlock("cone");
    nextDecision = Decision::Save;
    nextPath = dir.filePath("a.cad3d");
    CHECK(session.canClose());
    CHECK(!project->isDirty());

    nextPath = dir.filePath("keluar");
    session.fileAction("exportObj");
    CHECK(lastChoice == Choice::ExportObj);
    CHECK(QFile::exists(dir.filePath("keluar.obj")));

    nextPath = dir.filePath("keluar.obj");
    session.fileAction("importObj");
    CHECK(lastChoice == Choice::ImportObj);
    CHECK(geometry->document().blocks.size() == 3 + 3);
    CHECK(geometry->document().blocks.back().type == "mesh");
    CHECK(project->isDirty());

    QFile bad(dir.filePath("rusak.cad3d"));
    CHECK(bad.open(QIODevice::WriteOnly));
    bad.write("bukan proyek");
    bad.close();
    nextDecision = Decision::Discard;
    nextPath = dir.filePath("rusak.cad3d");
    session.fileAction("open");
    CHECK(geometry->document().blocks.size() == 6);

    nextPath = QString();
    const int before = chooserCalls;
    session.fileAction("open");
    session.fileAction("importObj");
    session.fileAction("exportObj");
    CHECK(chooserCalls == before + 3);
    CHECK(geometry->document().blocks.size() == 6);

    session.fileAction("tidak-dikenal");

    QString suggested;
    QString answer = QStringLiteral("Punyaku");
    session.setNamer([&](const QString& suggestion) {
        suggested = suggestion;
        return answer;
    });
    const std::size_t libraryBefore = geometry->library().size();
    emit geometry->bakeRequested(0);
    CHECK(geometry->library().size() == libraryBefore + 1 && geometry->library().back().name == "Punyaku");
    CHECK(suggested == "Kubus");
    answer = QString();
    emit geometry->bakeRequested(0);
    CHECK(geometry->library().size() == libraryBefore + 1);
    CHECK(app::translate("library.defaultName") == "Mesh");
    {
        std::vector<cad::LibraryMesh> stored;
        QString storeError;
        CHECK(app::LibraryStore::load(stored, &storeError) && stored.size() == libraryBefore + 1 &&
              stored.back().name == "Punyaku");
    }
    project->newProject();
    CHECK(geometry->library().size() == libraryBefore + 1);
    {
        app::MainSession second;
        CHECK(second.geometryView()->library().size() == libraryBefore + 1 &&
              second.geometryView()->library().back().name == "Punyaku");
    }
    CHECK(geometry->renameLibrary(static_cast<int>(libraryBefore), QStringLiteral("Ganti")));
    {
        std::vector<cad::LibraryMesh> stored;
        QString storeError;
        CHECK(app::LibraryStore::load(stored, &storeError) && stored.back().name == "Ganti");
    }
    CHECK(geometry->removeFromLibrary(static_cast<int>(libraryBefore)));
    {
        std::vector<cad::LibraryMesh> stored;
        QString storeError;
        CHECK(app::LibraryStore::load(stored, &storeError) && stored.size() == libraryBefore);
    }

    if (failures == 0)
        std::puts("main-session-test: ok");
    return failures == 0 ? 0 : 1;
}
