#include <cad/mesh_ops.h>
#include <app/Language.h>
#include <app/GeometryView.h>
#include <app/ProjectController.h>
#include <app/LibraryStore.h>
#include <app/ProjectFile.h>

#include <cad/blocks.h>
#include <cad/obj.h>

#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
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

cad::Document sample() {
    cad::Document doc;
    cad::Block cube = cad::makeBlock("cube");
    cube.name = QStringLiteral("Kotak ü").toStdString();
    cad::setParam(cube, "pos.x", 1.0 / 3.0);
    cube.collapsed = true;
    cube.modifiers.push_back(cad::makeModifier("mirror"));
    cad::Modifier extrude = cad::makeModifier("extrude");
    extrude.selection = {cad::SelectionKind::Face, {4, 2}};
    cube.modifiers.push_back(extrude);
    cad::Block child = cad::makeBlock("sphere");
    cube.children.push_back(child);
    doc.blocks.push_back(cube);

    cad::Block imported = cad::makeBlock("mesh");
    auto mesh = std::make_shared<cad::Mesh>();
    mesh->positions = {0, 0, 0, 1, 0, 0, 1, 1, 0.5f, 0, 1, 0};
    cad::addFace(*mesh, {0, 1, 2, 3});
    cad::triangulate(*mesh);
    imported.mesh = mesh;
    doc.blocks.push_back(imported);
    doc.library.push_back({"Salinan \u00FC", mesh});
    return doc;
}

void write(const QString& path, const QByteArray& data) {
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    file.write(data);
}

void testLooseEdges() {
    cad::Document doc;
    cad::Block cube = cad::makeBlock("cube");
    cad::Modifier connect = cad::makeModifier("connect");
    connect.selection.kind = cad::SelectionKind::Vertex;
    connect.selection.indices = {0, 6};
    cube.modifiers.push_back(connect);
    CHECK(cad::applyModifiers(cube, 1).empty());
    doc.blocks.push_back(cube);
    cad::Document back;
    QString error;
    CHECK(app::parseProject(app::serializeProject(doc), back, &error));
    CHECK(back.blocks[0].mesh && back.blocks[0].mesh->looseEdges == std::vector<uint32_t>({0, 6}));
}

void testOldProjectWithoutPivot() {
    cad::Document doc;
    doc.blocks.push_back(cad::makeBlock("cube"));
    QJsonDocument json = QJsonDocument::fromJson(app::serializeProject(doc));
    QJsonObject root = json.object();
    QJsonArray blocks = root.value(QStringLiteral("blocks")).toArray();
    QJsonObject block = blocks[0].toObject();
    QJsonArray values = block.value(QStringLiteral("values")).toArray();
    for (int i = 0; i < 4; ++i)
        values.removeLast();
    block.insert(QStringLiteral("values"), values);
    blocks[0] = block;
    root.insert(QStringLiteral("blocks"), blocks);
    cad::Document back;
    QString error;
    CHECK(app::parseProject(QJsonDocument(root).toJson(), back, &error));
    CHECK(back.blocks[0].values == doc.blocks[0].values);
    CHECK(cad::build(back).ok());
}

void testFormat() {
    cad::Document doc = sample();
    cad::ensureBlockIds(doc);
    doc.blocks[0].merges.push_back({doc.blocks[1].id, true});
    doc.blocks[0].merges.push_back({doc.blocks[0].children[0].id, false});
    const QByteArray data = app::serializeProject(doc);

    cad::Document back;
    QString error;
    CHECK(app::parseProject(data, back, &error));
    CHECK(back.blocks.size() == 2);
    CHECK(back.blocks[0].id == 1 && back.blocks[0].children[0].id == 2 && back.blocks[1].id == 3);
    CHECK(back.blocks[0].merges.size() == 2 && back.blocks[0].merges[0].target == 3 &&
          back.blocks[0].merges[0].removeHidden && back.blocks[0].merges[1].target == 2 &&
          !back.blocks[0].merges[1].removeHidden);
    CHECK(back.blocks[0].name == doc.blocks[0].name);
    CHECK(back.blocks[0].values == doc.blocks[0].values);
    CHECK(back.blocks[0].collapsed);
    CHECK(back.blocks[0].modifiers.size() == 2);
    CHECK(back.blocks[0].modifiers[1].selection.kind == cad::SelectionKind::Face &&
          back.blocks[0].modifiers[1].selection.indices == (std::vector<int>{4, 2}));
    CHECK(back.blocks[0].modifiers[0].values == doc.blocks[0].modifiers[0].values);
    CHECK(back.library.empty());
    CHECK(!QJsonDocument::fromJson(data).object().contains(QStringLiteral("library")));
    CHECK(back.blocks[0].children.size() == 1);
    CHECK(back.blocks[0].children[0].type == "sphere");
    CHECK(!back.blocks[0].mesh);
    CHECK(back.blocks[1].mesh);
    CHECK(back.blocks[1].mesh->positions == doc.blocks[1].mesh->positions);
    CHECK(back.blocks[1].mesh->indices == doc.blocks[1].mesh->indices);
    CHECK(back.blocks[1].mesh->faceSizes == doc.blocks[1].mesh->faceSizes);
    CHECK(back.blocks[1].mesh->faceIndices == doc.blocks[1].mesh->faceIndices);
    CHECK(app::serializeProject(back) == data);

    CHECK(!app::parseProject("bukan json", back, &error));
    CHECK(!app::parseProject("[1,2]", back, &error));
    CHECK(!app::parseProject(R"({"format":"lain","version":1,"blocks":[]})", back, &error));
    CHECK(!app::parseProject(R"({"format":"cad3d","version":99,"blocks":[]})", back, &error));
    CHECK(!app::parseProject(R"({"format":"cad3d","version":1})", back, &error));
    CHECK(!app::parseProject(R"({"format":"cad3d","version":1,"blocks":[{"name":"x"}]})", back, &error));
    CHECK(!app::parseProject(R"({"format":"cad3d","version":1,"blocks":[{"type":"cube","values":["a"]}]})", back, &error));
    CHECK(app::parseProject(R"({"format":"cad3d","version":1,"blocks":[]})", back, &error));
    CHECK(back.blocks.empty());

    cad::Document bad = doc;
    bad.blocks[1].mesh = std::make_shared<cad::Mesh>(*doc.blocks[1].mesh);
    const_cast<cad::Mesh&>(*bad.blocks[1].mesh).indices = {0, 1, 7};
    CHECK(!app::parseProject(app::serializeProject(bad), back, &error));

    QString deep = R"({"format":"cad3d","version":1,"blocks":[)";
    QString open, close;
    for (int i = 0; i < 100; ++i) {
        open += R"({"type":"cube","values":[],"children":[)";
        close += "]}";
    }
    CHECK(!app::parseProject((deep + open + close + "]}").toUtf8(), back, &error));
}

void testLibraryFile() {
    const cad::Document doc = sample();
    QTemporaryDir dir;
    CHECK(dir.isValid());
    app::LibraryStore::setPath(dir.filePath("sub/library.cad3dlib"));

    std::vector<cad::LibraryMesh> loaded = {{"x", nullptr}};
    QString error;
    CHECK(app::LibraryStore::load(loaded, &error) && loaded.empty());

    CHECK(app::LibraryStore::save(doc.library, &error));
    loaded.clear();
    CHECK(app::LibraryStore::load(loaded, &error));
    CHECK(loaded.size() == 1 && loaded[0].name == doc.library[0].name && loaded[0].mesh &&
          loaded[0].mesh->positions == doc.library[0].mesh->positions &&
          loaded[0].mesh->faceSizes == doc.library[0].mesh->faceSizes &&
          loaded[0].mesh->indices == doc.library[0].mesh->indices);

    QFile bad(app::LibraryStore::path());
    CHECK(bad.open(QIODevice::WriteOnly));
    bad.write("{rusak");
    bad.close();
    CHECK(!app::LibraryStore::load(loaded, &error) && !error.isEmpty());
    CHECK(!QFile::exists(app::LibraryStore::path()) && QFile::exists(app::LibraryStore::path() + ".rusak"));
    CHECK(app::LibraryStore::load(loaded, &error) && loaded.empty());

    CHECK(!app::parseLibrary("{\"format\":\"cad3d\"}", loaded, &error));
    CHECK(!app::parseLibrary("{\"format\":\"cad3d-library\",\"version\":2,\"meshes\":[]}", loaded, &error));
    CHECK(!app::parseLibrary("{\"format\":\"cad3d-library\",\"version\":1,\"meshes\":[{\"name\":\"a\"}]}", loaded, &error));

    QJsonObject legacy = QJsonDocument::fromJson(app::serializeProject(doc)).object();
    legacy.insert(QStringLiteral("library"), QJsonDocument::fromJson(app::serializeLibrary(doc.library)).object().value(QStringLiteral("meshes")));
    cad::Document old;
    CHECK(app::parseProject(QJsonDocument(legacy).toJson(), old, &error));
    CHECK(old.library.size() == 1 && old.library[0].name == doc.library[0].name);

    app::GeometryView view;
    view.setLibrary({{"Lama", doc.library[0].mesh}});
    int modified = 0;
    QObject::connect(&view, &app::GeometryView::libraryModified, [&] { ++modified; });
    view.setDocument(old);
    CHECK(view.library().size() == 2 && view.library()[0].name == "Lama" && view.library()[1].name == doc.library[0].name);
    CHECK(modified == 1);
    view.setDocument(old);
    CHECK(view.library().size() == 2 && modified == 1);
    view.setDocument({});
    CHECK(view.library().size() == 2);
    app::LibraryStore::setPath(QString());
}

void testController() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString project = dir.filePath("a.cad3d");

    app::GeometryView view;
    app::ProjectController controller(&view);
    int states = 0;
    QObject::connect(&controller, &app::ProjectController::stateChanged, [&] { ++states; });

    CHECK(!controller.isDirty());
    CHECK(!controller.hasPath());
    CHECK(controller.displayName() == "Tanpa judul");
    QString error;
    CHECK(!controller.save(&error));

    view.addBlock("cube");
    CHECK(controller.isDirty());
    CHECK(states == 1);

    CHECK(controller.saveAs(project, &error));
    CHECK(!controller.isDirty());
    CHECK(controller.path() == project);
    CHECK(controller.displayName() == "a.cad3d");

    view.addBlock("sphere");
    CHECK(controller.isDirty());
    CHECK(controller.save(&error));
    CHECK(!controller.isDirty());

    app::GeometryView view2;
    app::ProjectController controller2(&view2);
    CHECK(controller2.open(project, &error));
    CHECK(view2.document().blocks.size() == 2);
    CHECK(view2.document().blocks[1].type == "sphere");
    CHECK(!controller2.isDirty());
    CHECK(controller2.path() == project);

    write(dir.filePath("rusak.cad3d"), "{ bukan proyek");
    CHECK(!controller2.open(dir.filePath("rusak.cad3d"), &error));
    CHECK(!error.isEmpty());
    CHECK(view2.document().blocks.size() == 2);
    CHECK(controller2.path() == project);
    CHECK(!controller2.open(dir.filePath("tidak-ada.cad3d"), &error));

    const QString objPath = dir.filePath("keluar.obj");
    CHECK(controller.exportObj(objPath, &error));
    CHECK(QFile::exists(objPath));
    CHECK(QFile::exists(dir.filePath("keluar.mtl")));
    QFile objFile(objPath);
    CHECK(objFile.open(QIODevice::ReadOnly));
    const QByteArray objData = objFile.readAll();
    CHECK(objData.contains("mtllib keluar.mtl"));
    CHECK(objData.contains("o Kubus"));
    CHECK(objData.contains("o Bola"));

    app::GeometryView view3;
    app::ProjectController controller3(&view3);
    int count = 0;
    view3.setDocument({});
    CHECK(controller3.importObj(objPath, &error, &count));
    CHECK(count == 2);
    CHECK(view3.document().blocks.size() == 2);
    CHECK(view3.document().blocks[0].type == "mesh");
    CHECK(view3.document().blocks[0].mesh);
    CHECK(view3.document().blocks[0].name == "Kubus");
    CHECK(controller3.isDirty());
    const auto rebuilt = cad::build(view3.document());
    CHECK(rebuilt.ok());
    CHECK(rebuilt.scene.parts.size() == 2);

    write(dir.filePath("kosong.obj"), "# tidak ada apa-apa\n");
    CHECK(!controller3.importObj(dir.filePath("kosong.obj"), &error));
    CHECK(!controller3.importObj(dir.filePath("hilang.obj"), &error));
    CHECK(view3.document().blocks.size() == 2);

    controller3.saveAs(dir.filePath("mesh.cad3d"), &error);
    app::GeometryView view4;
    app::ProjectController controller4(&view4);
    CHECK(controller4.open(dir.filePath("mesh.cad3d"), &error));
    CHECK(view4.document().blocks[1].mesh);
    CHECK(view4.document().blocks[1].mesh->indices == view3.document().blocks[1].mesh->indices);

    controller3.newProject();
    CHECK(view3.document().blocks.empty());
    CHECK(!controller3.isDirty());
    CHECK(!controller3.hasPath());
    CHECK(!controller3.exportObj(dir.filePath("kosong-keluar.obj"), &error));

    cad::Document invalid;
    cad::Block cube = cad::makeBlock("cube");
    cad::setParam(cube, "scale.x", -1);
    invalid.blocks.push_back(cube);
    view3.setDocument(invalid);
    CHECK(!controller3.exportObj(dir.filePath("salah.obj"), &error));
    CHECK(error.contains("kesalahan"));
    CHECK(!QFile::exists(dir.filePath("salah.obj")));
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    testFormat();
    testOldProjectWithoutPivot();
    testLooseEdges();
    testLibraryFile();
    testController();
    if (failures == 0)
        std::puts("project-test: ok");
    return failures == 0 ? 0 : 1;
}
