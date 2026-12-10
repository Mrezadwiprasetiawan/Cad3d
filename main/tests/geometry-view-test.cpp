#include <app/Language.h>
#include <app/BlockCard.h>
#include <app/GeometryView.h>

#include <ui/ChoiceField.h>
#include <ui/NumberField.h>

#include <QApplication>
#include <QAction>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QToolButton>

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

void key(QWidget* w, int k, const QString& text = QString()) {
    QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier, text);
    QCoreApplication::sendEvent(w, &press);
    QKeyEvent release(QEvent::KeyRelease, k, Qt::NoModifier, text);
    QCoreApplication::sendEvent(w, &release);
}

void flush() {
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
}

void testAddAndEdit() {
    app::GeometryView view;
    view.resize(400, 600);
    view.show();
    int changes = 0;
    QObject::connect(&view, &app::GeometryView::changed, [&] { ++changes; });

    view.addBlock(QStringLiteral("cube"));
    flush();
    CHECK(view.document().blocks.size() == 1);
    CHECK(changes == 1);
    CHECK(view.document().blocks[0].type == "cube");

    view.addBlock(QStringLiteral("tidak-ada"));
    CHECK(view.document().blocks.size() == 1);
    CHECK(changes == 1);

    auto fields = view.findChildren<ui::NumberField*>();
    CHECK(!fields.isEmpty());
    ui::NumberField* first = fields.first();
    first->setFocus();
    first->selectAll();
    key(first, Qt::Key_2, "2");
    key(first, Qt::Key_0, "0");
    key(first, Qt::Key_Return);
    CHECK(view.document().blocks[0].values[0] == 20.0);
    CHECK(changes > 1);

    first->selectAll();
    key(first, Qt::Key_A, "a");
    CHECK(first->text() != "a" && !first->text().contains('a'));
}

void testRemove() {
    app::GeometryView view;
    view.resize(400, 600);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    view.addBlock(QStringLiteral("sphere"));
    flush();
    CHECK(view.document().blocks.size() == 2);

    auto buttons = view.findChildren<QToolButton*>(QStringLiteral("remove"));
    CHECK(buttons.size() == 2);
    buttons.first()->click();
    flush();
    CHECK(view.document().blocks.size() == 1);
    CHECK(view.document().blocks[0].type == "sphere");
    flush();
    CHECK(view.findChildren<QToolButton*>(QStringLiteral("remove")).size() == 1);
}

int visibleFields(app::GeometryView& view) {
    int n = 0;
    for (auto* f : view.findChildren<ui::NumberField*>())
        if (f->isVisible())
            ++n;
    return n;
}

void testChildren() {
    app::GeometryView view;
    view.resize(420, 700);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    view.addChild({0}, QStringLiteral("sphere"));
    view.addChild({0, 0}, QStringLiteral("cone"));
    view.addChild({5}, QStringLiteral("cone"));
    flush();

    const cad::Document& doc = view.document();
    CHECK(doc.blocks.size() == 1);
    CHECK(doc.blocks[0].children.size() == 1);
    CHECK(doc.blocks[0].children[0].type == "sphere");
    CHECK(doc.blocks[0].children[0].children.size() == 1);
    CHECK(view.findChildren<app::BlockCard*>().size() == 3);

    auto cards = view.findChildren<app::BlockCard*>();
    auto* addButton = cards[0]->findChild<QToolButton*>(QStringLiteral("addChild"));
    CHECK(addButton && addButton->menu());
    bool triggered = false;
    for (QAction* action : addButton->menu()->actions())
        if (action->text() == QStringLiteral("Torus")) {
            action->trigger();
            triggered = true;
        }
    CHECK(triggered);
    flush();
    CHECK(view.document().blocks[0].children.size() == 2);
    CHECK(view.document().blocks[0].children[1].type == "torus");
    CHECK(view.findChildren<app::BlockCard*>().size() == 4);

    auto* nested = view.findChildren<app::BlockCard*>()[1]->findChildren<ui::NumberField*>().first();
    nested->setFocus();
    nested->selectAll();
    key(nested, Qt::Key_7, "7");
    key(nested, Qt::Key_Return);
    CHECK(view.document().blocks[0].children[0].values[0] == 7.0);

    const int before = visibleFields(view);
    CHECK(before > 0);
    auto toggles = view.findChildren<QToolButton*>(QStringLiteral("toggle"));
    CHECK(toggles.size() == 4);
    toggles[0]->click();
    flush();
    CHECK(view.document().blocks[0].collapsed);
    CHECK(visibleFields(view) == 0);
    toggles[0]->click();
    flush();
    CHECK(!view.document().blocks[0].collapsed);
    CHECK(visibleFields(view) == before);

    auto buttons = view.findChildren<QToolButton*>(QStringLiteral("remove"));
    CHECK(buttons.size() == 4);
    buttons[1]->click();
    flush();
    CHECK(view.document().blocks[0].children.size() == 1);
    CHECK(view.document().blocks[0].children[0].type == "torus");
    CHECK(view.findChildren<app::BlockCard*>().size() == 2);
}

void testModifiers() {
    app::GeometryView view;
    view.resize(420, 700);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();

    auto* card = view.findChildren<app::BlockCard*>().first();
    auto* add = card->findChild<QToolButton*>(QStringLiteral("addModifier"));
    CHECK(add && add->menu());
    CHECK(view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).isEmpty());
    const int fieldsBefore = view.findChildren<ui::NumberField*>().size();

    int changes = 0;
    QObject::connect(&view, &app::GeometryView::changed, [&] { ++changes; });
    bool triggered = false;
    for (QAction* action : add->menu()->actions())
        if (action->text() == QStringLiteral("Cermin")) {
            action->trigger();
            triggered = true;
        }
    CHECK(triggered);
    {
        QStringList labels;
        for (QAction* action : add->menu()->actions())
            labels << action->text();
        CHECK(labels.contains(QStringLiteral("Subdivisi (perhalus)")));
    }
    flush();
    CHECK(changes == 1);
    CHECK(view.document().blocks[0].modifiers.size() == 1);
    CHECK(view.document().blocks[0].modifiers[0].type == "mirror");
    CHECK(view.findChildren<ui::NumberField*>().size() == fieldsBefore + 6);
    CHECK(view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).size() == 1);

    auto fields = view.findChildren<ui::NumberField*>();
    ui::NumberField* positionX = fields[fields.size() - 3];
    positionX->setFocus();
    positionX->selectAll();
    key(positionX, Qt::Key_9, "9");
    key(positionX, Qt::Key_Return);
    CHECK(view.document().blocks[0].modifiers[0].values[3] == 9.0);

    view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).first()->click();
    flush();
    CHECK(view.document().blocks[0].modifiers.empty());
    CHECK(view.findChildren<ui::NumberField*>().size() == fieldsBefore);
}

void testTwoModifiers() {
    app::GeometryView view;
    view.resize(460, 900);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();
    auto* card = view.findChildren<app::BlockCard*>().first();
    auto* add = card->findChild<QToolButton*>(QStringLiteral("addModifier"));
    for (int i = 0; i < 2; ++i) {
        for (QAction* action : add->menu()->actions())
            if (action->text() == QStringLiteral("Cermin"))
                action->trigger();
        flush();
        card = view.findChildren<app::BlockCard*>().first();
        add = card->findChild<QToolButton*>(QStringLiteral("addModifier"));
    }
    CHECK(view.document().blocks[0].modifiers.size() == 2);
    CHECK(view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).size() == 2);

    auto fields = view.findChildren<ui::NumberField*>();
    ui::NumberField* secondNormalY = fields[fields.size() - 5];
    secondNormalY->setFocus();
    secondNormalY->selectAll();
    key(secondNormalY, Qt::Key_5, "5");
    key(secondNormalY, Qt::Key_Return);
    CHECK(view.document().blocks[0].modifiers[1].values[1] == 5.0);
    CHECK(view.document().blocks[0].modifiers[0].values[1] == 0.0);

    view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).first()->click();
    flush();
    CHECK(view.document().blocks[0].modifiers.size() == 1);
    CHECK(view.document().blocks[0].modifiers[0].values[1] == 5.0);
}

void testMirrorWithSubdivision() {
    app::GeometryView view;
    view.resize(460, 900);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();
    for (const char* label : {"Cermin", "Subdivisi (perhalus)"}) {
        auto* card = view.findChildren<app::BlockCard*>().first();
        auto* add = card->findChild<QToolButton*>(QStringLiteral("addModifier"));
        for (QAction* action : add->menu()->actions())
            if (action->text() == QString::fromUtf8(label))
                action->trigger();
        flush();
    }
    const auto& modifiers = view.document().blocks[0].modifiers;
    CHECK(modifiers.size() == 2 && modifiers[0].type == "mirror" && modifiers[1].type == "subdivision");
    CHECK(modifiers[1].values.size() == 4);

    auto choices = view.findChildren<ui::ChoiceField*>();
    CHECK(choices.size() == 2);
    Q_EMIT choices[0]->activated(1);
    flush();
    CHECK(view.document().blocks[0].modifiers[1].values[1] == 1.0);
    CHECK(view.document().blocks[0].modifiers[0].values == std::vector<double>({1, 0, 0, 0, 0, 0}));

    auto fields = view.findChildren<ui::NumberField*>();
    ui::NumberField* level = nullptr;
    for (auto* f : fields)
        if (f->toolTip().startsWith(QLatin1String("Level")))
            level = f;
    CHECK(level);
    level->setFocus();
    level->selectAll();
    key(level, Qt::Key_3, "3");
    key(level, Qt::Key_Return);
    CHECK(view.document().blocks[0].modifiers[1].values[0] == 3.0);
    const cad::EvalResult result = cad::build(view.document());
    CHECK(result.ok() && result.scene.parts.size() == 1);
}

void testSelections() {
    app::GeometryView view;
    view.resize(460, 800);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();

    CHECK(!view.findChild<QToolButton*>(QStringLiteral("addElement")));
    auto* card = view.findChildren<app::BlockCard*>().first();
    auto* addModifier = card->findChild<QToolButton*>(QStringLiteral("addModifier"));
    for (QAction* action : addModifier->menu()->actions())
        if (action->text() == QStringLiteral("Geser"))
            action->trigger();
    flush();
    CHECK(view.document().blocks[0].modifiers.size() == 1);
    const cad::Selection& selection = view.document().blocks[0].modifiers[0].selection;
    CHECK(selection.kind == cad::SelectionKind::Vertex && selection.indices == std::vector<int>{0});

    view.setSelectionInfos({{0, 0, 8, {"Titik 1 / 8 contoh"}}});
    auto* info = view.findChild<QLabel*>(QStringLiteral("selectionInfo"));
    CHECK(info && info->text() == QStringLiteral("Titik 1 / 8 contoh"));

    int changes = 0;
    QObject::connect(&view, &app::GeometryView::changed, [&] { ++changes; });
    view.findChild<QToolButton*>(QStringLiteral("selectionNext"))->click();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{1} && changes == 1);
    view.findChild<QToolButton*>(QStringLiteral("selectionPrevious"))->click();
    view.findChild<QToolButton*>(QStringLiteral("selectionPrevious"))->click();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{7});
    view.findChild<QToolButton*>(QStringLiteral("selectionNext"))->click();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{0});

    view.findChild<QToolButton*>(QStringLiteral("addElement"))->click();
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == (std::vector<int>{0, 1}));
    CHECK(view.findChildren<QLabel*>(QStringLiteral("selectionInfo")).size() == 2);
    view.findChildren<QToolButton*>(QStringLiteral("removeElement")).first()->click();
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{1});

    auto* kind = view.findChild<ui::ChoiceField*>(QStringLiteral("selectionKind"));
    CHECK(kind && kind->count() == 3 && kind->index() == 0);
    Q_EMIT kind->activated(2);
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.kind == cad::SelectionKind::Face);
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{0});

    for (QAction* action : view.findChildren<app::BlockCard*>().first()
                               ->findChild<QToolButton*>(QStringLiteral("addModifier"))->menu()->actions())
        if (action->text() == QStringLiteral("Extrude"))
            action->trigger();
    flush();
    CHECK(view.document().blocks[0].modifiers.size() == 2);
    const auto kinds = view.findChildren<ui::ChoiceField*>(QStringLiteral("selectionKind"));
    CHECK(kinds.size() == 2 && kinds[1]->count() == 1);
}

void testLibrary() {
    app::GeometryView view;
    view.resize(460, 800);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();

    int bakes = -2;
    QObject::connect(&view, &app::GeometryView::bakeRequested, [&](int block) { bakes = block; });
    view.findChild<QToolButton*>(QStringLiteral("bake"))->click();
    CHECK(bakes == 0);

    auto mesh = std::make_shared<cad::Mesh>(cad::build(view.document()).scene.parts[0].mesh);
    int libraryChanges = 0;
    QObject::connect(&view, &app::GeometryView::libraryChanged, [&] { ++libraryChanges; });
    view.addToLibrary(QStringLiteral("Kotak"), mesh);
    view.addToLibrary(QStringLiteral("Kotak"), mesh);
    flush();
    CHECK(view.library().size() == 2 && libraryChanges == 2);
    CHECK(view.library()[0].name == "Kotak" && view.library()[1].name == "Kotak 2");

    const auto groups = app::GeometryView::menuGroups(view.library());
    CHECK(groups.size() == 3 && groups[2].items.size() == 3 && groups[2].items[0].id == QStringLiteral("lib:0") &&
          groups[2].items[2].id == app::GeometryView::manageLibraryId());

    view.addBlock(QStringLiteral("lib:1"));
    CHECK(view.document().blocks.size() == 2 && view.document().blocks[1].type == "mesh" &&
          view.document().blocks[1].mesh == mesh && view.document().blocks[1].name == "Kotak 2");
    view.addChild({0}, QStringLiteral("lib:0"));
    CHECK(view.document().blocks[0].children.size() == 1 && view.document().blocks[0].children[0].mesh == mesh);
    view.addBlock(QStringLiteral("lib:9"));
    CHECK(view.document().blocks.size() == 2);
    const cad::EvalResult result = cad::build(view.document());
    CHECK(result.ok() && result.scene.parts.size() == 3);

    CHECK(view.renameLibrary(0, QStringLiteral("Baru")) && view.library()[0].name == "Baru");
    CHECK(view.renameLibrary(0, QStringLiteral("Kotak 2")) && view.library()[0].name == "Kotak 2 2");
    CHECK(view.renameLibrary(1, QStringLiteral("  ")) && view.library()[1].name == "Mesh");
    CHECK(!view.renameLibrary(5, QStringLiteral("x")));
    const int before = libraryChanges;
    CHECK(view.removeFromLibrary(0) && view.library().size() == 1 && libraryChanges == before + 1);
    CHECK(!view.removeFromLibrary(3));
    CHECK(view.document().blocks[1].mesh == mesh);
    CHECK(app::GeometryView::menuGroups(view.library())[2].items.size() == 2);
    CHECK(view.removeFromLibrary(0) && view.library().empty());
    CHECK(app::GeometryView::menuGroups(view.library())[2].items.isEmpty());
}

void testMenuGroups() {
    const auto groups = app::GeometryView::menuGroups();
    CHECK(groups.size() == 3);
    CHECK(groups[0].items.size() == 4);
    CHECK(groups[1].items.size() == 5);
    CHECK(groups[2].items.isEmpty());
    CHECK(!groups[2].emptyText.isEmpty());
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    testAddAndEdit();
    testRemove();
    testChildren();
    testModifiers();
    testTwoModifiers();
    testMirrorWithSubdivision();
    testSelections();
    testLibrary();
    testMenuGroups();
    if (failures == 0)
        std::puts("geometry-view-test: ok");
    return failures == 0 ? 0 : 1;
}
