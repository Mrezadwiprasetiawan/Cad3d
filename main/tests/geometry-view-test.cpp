#include <app/Language.h>
#include <app/BlockCard.h>
#include <app/GeometryView.h>
#include <app/HistorySettings.h>

#include <ui/ChoiceField.h>
#include <ui/NumberField.h>

#include <QApplication>
#include <QAction>
#include <QKeyEvent>
#include <QCheckBox>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>

#include <cstdio>
#include <set>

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

void testUniformFields() {
    app::GeometryView view;
    view.resize(600, 600);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();

    const auto toggles = view.findChildren<QCheckBox*>(QStringLiteral("uniformToggle"));
    const auto alls = view.findChildren<ui::NumberField*>(QStringLiteral("uniformField"));
    CHECK(toggles.size() == 2 && alls.size() == 2);
    CHECK(!alls[1]->isEnabled());

    const cad::BlockType* cube = cad::findBlockType("cube");
    const int sx = cad::paramIndex(*cube, "scale.x");
    const auto fields = view.findChildren<ui::NumberField*>();
    int scaleXField = -1;
    for (int i = 0; i < fields.size(); ++i)
        if (fields[i] == alls[1]) scaleXField = i - 3;
    CHECK(scaleXField >= 0 && fields[scaleXField]->isEnabled());

    toggles[1]->setChecked(true);
    CHECK(alls[1]->isEnabled());
    for (int a = 0; a < 3; ++a)
        CHECK(!fields[scaleXField + a]->isEnabled());

    alls[1]->setFocus();
    alls[1]->selectAll();
    key(alls[1], Qt::Key_3, "3");
    key(alls[1], Qt::Key_Return);
    const auto& values = view.document().blocks[0].values;
    CHECK(values[static_cast<std::size_t>(sx)] == 3.0 && values[static_cast<std::size_t>(sx + 1)] == 3.0 &&
          values[static_cast<std::size_t>(sx + 2)] == 3.0);
    CHECK(fields[scaleXField + 2]->value() == 3.0);

    toggles[1]->setChecked(false);
    CHECK(!alls[1]->isEnabled());
    for (int a = 0; a < 3; ++a)
        CHECK(fields[scaleXField + a]->isEnabled());
}

void testFocusAndPick() {
    app::GeometryView view;
    view.resize(600, 800);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();

    int focusBlock = -2, focusModifier = -2, focusEvents = 0, pickEvents = 0;
    bool pickMode = false;
    QObject::connect(&view, &app::GeometryView::focusChanged, [&](int block, int modifier) {
        focusBlock = block;
        focusModifier = modifier;
        ++focusEvents;
    });
    QObject::connect(&view, &app::GeometryView::pickModeChanged, [&](bool on) {
        pickMode = on;
        ++pickEvents;
    });

    auto addModifier = [&](const QString& label) {
        auto* button = view.findChild<QToolButton*>(QStringLiteral("addModifier"));
        for (QAction* action : button->menu()->actions())
            if (action->text() == label)
                action->trigger();
        flush();
    };
    addModifier(QStringLiteral("Geser"));
    CHECK(focusBlock == 0 && focusModifier == 0);
    CHECK(view.focusBlock() == 0 && view.focusModifier() == 0);

    int block = 0, modifier = 0;
    cad::SelectionKind kind = cad::SelectionKind::Face;
    CHECK(!view.pickTarget(block, modifier, kind));

    auto* toggle = view.findChild<QToolButton*>(QStringLiteral("pickToggle"));
    CHECK(toggle && !toggle->isChecked());
    toggle->setChecked(true);
    CHECK(pickMode && pickEvents == 1);
    CHECK(view.pickTarget(block, modifier, kind) && block == 0 && modifier == 0 && kind == cad::SelectionKind::Vertex);

    CHECK(view.togglePickedElement(0));
    CHECK(view.togglePickedElement(3));
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == (std::vector<int>{0, 3}));
    CHECK(view.findChild<QToolButton*>(QStringLiteral("pickToggle"))->isChecked());
    CHECK(view.togglePickedElement(0));
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{3});
    CHECK(!view.togglePickedElement(-1));

    CHECK(view.applyPickedElements({3, 5, 6, 5, 7}, false));
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == (std::vector<int>{3, 5, 6, 7}));
    CHECK(!view.applyPickedElements({5}, false));
    CHECK(view.applyPickedElements({5, 6, 99}, true));
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == (std::vector<int>{3, 7}));
    CHECK(!view.applyPickedElements({}, false));
    auto* clearButton = view.findChild<QToolButton*>(QStringLiteral("clearSelection"));
    CHECK(clearButton != nullptr);
    if (clearButton)
        clearButton->click();
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices.empty());
    CHECK(view.togglePickedElement(3));
    flush();

    addModifier(QStringLiteral("Geser"));
    CHECK(focusModifier == 1 && !pickMode && pickEvents == 2);
    CHECK(!view.pickTarget(block, modifier, kind));
    CHECK(!view.findChildren<QToolButton*>(QStringLiteral("pickToggle")).first()->isChecked());

    view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).last()->click();
    flush();
    CHECK(focusBlock == -1 && focusModifier == -1);
    CHECK(focusEvents >= 3);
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

void testParameterlessModifiers() {
    app::GeometryView view;
    view.resize(420, 700);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    flush();
    auto* add = view.findChildren<app::BlockCard*>().first()->findChild<QToolButton*>(QStringLiteral("addModifier"));
    for (const char* label : {"Hapus", "Hubungkan"})
        for (QAction* action : add->menu()->actions())
            if (action->text() == QString::fromUtf8(label))
                action->trigger();
    flush();
    const auto& modifiers = view.document().blocks[0].modifiers;
    CHECK(modifiers.size() == 2 && modifiers[0].type == "remove" && modifiers[1].type == "connect");
    CHECK(modifiers[0].selection.kind == cad::SelectionKind::Vertex && modifiers[0].selection.indices.empty());
    CHECK(modifiers[1].selection.indices.empty());
    CHECK(view.findChildren<QToolButton*>(QStringLiteral("removeModifier")).size() == 2);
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
    CHECK(choices.size() == 3);
    Q_EMIT choices[1]->activated(1);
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
    CHECK(selection.kind == cad::SelectionKind::Vertex && selection.indices.empty());

    view.setSelectionInfos({{0, 0, 8, {}, {}, {}, false}});
    view.findChild<QToolButton*>(QStringLiteral("addElement"))->click();
    flush();
    CHECK(view.document().blocks[0].modifiers[0].selection.indices == std::vector<int>{0});
    view.setSelectionInfos({{0, 0, 8, {"Titik 1 / 8 contoh"}, {}, {}, false}});
    auto* info = view.findChild<QLabel*>(QStringLiteral("selectionInfo"));
    CHECK(info && info->text() == QStringLiteral("Titik 1 / 8 contoh"));

    cad::ElementInfo face;
    face.kind = cad::SelectionKind::Face;
    face.index = 1;
    face.count = 10;
    face.valid = true;
    face.vertexCount = 4;
    face.center[2] = 5;
    face.normal[2] = 1;
    view.setSelectionInfos({{0, 0, 8, {"x"}, {face}, {}, false}});
    info = view.findChild<QLabel*>(QStringLiteral("selectionInfo"));
    CHECK(info && info->text() == QStringLiteral("Wajah 2 / 10 \u00B7 4 titik \u00B7 pusat (0, 0, 5) \u00B7 normal (0, 0, 1)"));
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("en")));
    flush();
    info = view.findChild<QLabel*>(QStringLiteral("selectionInfo"));
    CHECK(info && info->text() == QStringLiteral("Face 2 / 10 \u00B7 4 points \u00B7 center (0, 0, 5) \u00B7 normal (0, 0, 1)"));
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    flush();
    view.setSelectionInfos({{0, 0, 8, {"Titik 1 / 8 contoh"}, {}, {}, false}});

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
    CHECK(view.document().blocks[0].modifiers[0].selection.indices.empty());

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
    int libraryEdits = 0;
    int documentChanges = 0;
    QObject::connect(&view, &app::GeometryView::libraryChanged, [&] { ++libraryChanges; });
    QObject::connect(&view, &app::GeometryView::libraryModified, [&] { ++libraryEdits; });
    QObject::connect(&view, &app::GeometryView::changed, [&] { ++documentChanges; });
    const int undoBefore = view.undoDepth();
    view.addToLibrary(QStringLiteral("Kotak"), mesh);
    view.addToLibrary(QStringLiteral("Kotak"), mesh);
    flush();
    CHECK(view.library().size() == 2 && libraryChanges == 2 && libraryEdits == 2);
    CHECK(documentChanges == 0 && view.undoDepth() == undoBefore);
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

    view.addToLibrary(QStringLiteral("Tetap"), mesh);
    view.setDocument({});
    CHECK(view.library().size() == 1 && view.library()[0].name == "Tetap");
    view.addBlock(QStringLiteral("cube"));
    view.addBlock(QStringLiteral("sphere"));
    CHECK(view.undo() && view.library().size() == 1);
    CHECK(view.redo() && view.library().size() == 1);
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

void testDuplicateAndMerge() {
    app::GeometryView view;
    view.resize(500, 700);
    view.show();
    view.addBlock(QStringLiteral("cube"));
    view.addBlock(QStringLiteral("sphere"));
    flush();
    CHECK(view.document().blocks[0].id > 0 && view.document().blocks[1].id > 0 &&
          view.document().blocks[0].id != view.document().blocks[1].id);

    int changes = 0;
    QObject::connect(&view, &app::GeometryView::changed, [&] { ++changes; });

    auto merges = view.findChildren<QToolButton*>(QStringLiteral("addMerge"));
    CHECK(merges.size() == 2);
    merges[0]->click();
    flush();
    CHECK(view.document().blocks[0].merges.size() == 1);
    CHECK(view.document().blocks[0].merges[0].target == view.document().blocks[1].id);
    CHECK(changes == 1);

    auto targets = view.findChildren<ui::ChoiceField*>(QStringLiteral("mergeTarget"));
    CHECK(targets.size() == 1);
    CHECK(targets[0]->count() == 1);

    auto force = view.findChildren<QCheckBox*>(QStringLiteral("mergeForce"));
    CHECK(force.size() == 1);
    force[0]->setChecked(true);
    CHECK(view.document().blocks[0].merges[0].removeHidden);
    view.resize(260, 700);
    flush();
    {
        auto* area = view.findChild<QScrollArea*>();
        CHECK(area && area->horizontalScrollBar()->maximum() > 0);
        view.resize(900, 700);
        flush();
        CHECK(area->horizontalScrollBar()->maximum() == 0);
    }
    auto modes = view.findChildren<ui::ChoiceField*>(QStringLiteral("mergeMode"));
    CHECK(modes.size() == 1 && modes[0]->count() == 3 && modes[0]->index() == 0);
    emit modes[0]->indexChanged(1);
    CHECK(view.document().blocks[0].merges[0].mode == 1);
    flush();

    view.addBlock(QStringLiteral("cube"));
    flush();
    targets = view.findChildren<ui::ChoiceField*>(QStringLiteral("mergeTarget"));
    CHECK(targets.size() == 1 && targets[0]->count() == 2);
    targets[0]->setIndex(1);
    emit targets[0]->indexChanged(1);
    CHECK(view.document().blocks[0].merges[0].target == view.document().blocks[2].id);

    CHECK(view.duplicateBlock({0}, false));
    flush();
    CHECK(view.document().blocks.size() == 4);
    CHECK(view.document().blocks[1].type == "cube" && view.document().blocks[1].merges.size() == 1);
    std::set<int> ids;
    for (const auto& block : view.document().blocks)
        ids.insert(block.id);
    CHECK(ids.size() == 4 && !ids.count(0));

    view.addChild({3}, QStringLiteral("cube"));
    flush();
    CHECK(view.duplicateBlock({3}, true));
    flush();
    CHECK(view.document().blocks.size() == 5 && view.document().blocks[4].children.size() == 1);
    CHECK(view.document().blocks[3].children[0].id != view.document().blocks[4].children[0].id);
    CHECK(view.duplicateBlock({3}, false));
    flush();
    CHECK(view.document().blocks[4].children.empty());
    CHECK(!view.duplicateBlock({9}, true));

    const int targetId = view.document().blocks[3].id;
    auto* first = view.blockAt({0});
    first->merges[0].target = targetId;
    auto removeButtons = view.findChildren<QToolButton*>(QStringLiteral("removeMerge"));
    CHECK(removeButtons.size() == 2);
    removeButtons[0]->click();
    flush();
    CHECK(view.document().blocks[0].merges.empty());
}

void testApplyAndHistory() {
    app::GeometryView view;
    view.resize(500, 700);
    view.show();
    view.setDocument({});
    CHECK(!view.canUndo() && !view.undo() && !view.redo());

    view.addBlock(QStringLiteral("cube"));
    flush();
    CHECK(view.undoDepth() == 1 && view.document().blocks.size() == 1);
    view.addBlock(QStringLiteral("sphere"));
    CHECK(view.undoDepth() == 2);

    int changes = 0;
    QObject::connect(&view, &app::GeometryView::changed, [&] { ++changes; });
    CHECK(view.undo());
    flush();
    CHECK(changes == 1 && view.document().blocks.size() == 1 && view.canRedo());
    CHECK(view.redo());
    flush();
    CHECK(view.document().blocks.size() == 2 && !view.canRedo());
    CHECK(view.undo() && view.undo() && view.document().blocks.empty());
    CHECK(!view.undo());
    CHECK(view.redo() && view.document().blocks.size() == 1);
    view.addBlock(QStringLiteral("cone"));
    CHECK(!view.canRedo());

    const auto edits = view.findChildren<ui::NumberField*>();
    CHECK(!edits.isEmpty());
    const int depth = view.undoDepth();
    cad::Block* block = view.blockAt({0});
    const double original = block->values[0];
    edits[0]->setValue(original + 1.0);
    emit edits[0]->valueChanged(original + 1.0);
    edits[0]->setValue(original + 2.0);
    emit edits[0]->valueChanged(original + 2.0);
    CHECK(view.undoDepth() == depth + 1);
    CHECK(view.undo());
    CHECK(view.blockAt({0})->values[0] == original);

    view.setDocument({});
    CHECK(!view.canUndo());
    view.addBlock(QStringLiteral("cube"));
    view.addBlock(QStringLiteral("cube"));
    app::HistorySettings::instance().setLength(1);
    view.addBlock(QStringLiteral("cube"));
    CHECK(view.undoDepth() == 1);
    app::HistorySettings::instance().setLength(0);
    view.addBlock(QStringLiteral("cube"));
    CHECK(view.undoDepth() == 0 && !view.canUndo());
    app::HistorySettings::instance().setLength(app::HistorySettings::kDefaultLength);

    view.setDocument({});
    view.addBlock(QStringLiteral("cube"));
    view.blockAt({0})->modifiers.push_back(cad::makeModifier("extrude"));
    view.blockAt({0})->modifiers.push_back(cad::makeModifier("move"));
    view.setDocument(view.document());
    flush();
    auto applyButtons = view.findChildren<QToolButton*>(QStringLiteral("applyModifier"));
    CHECK(applyButtons.size() == 2);
    applyButtons[0]->click();
    flush();
    CHECK(view.document().blocks[0].type == "mesh" && view.document().blocks[0].modifiers.size() == 1);
    CHECK(view.document().blocks[0].modifiers[0].type == "move");
    CHECK(view.undoDepth() == 1);
    CHECK(view.undo() && view.document().blocks[0].type == "cube" && view.document().blocks[0].modifiers.size() == 2);
    view.setDocument({});
    view.addBlock(QStringLiteral("cube"));
    view.addBlock(QStringLiteral("sphere"));
    view.blockAt({1})->values[static_cast<std::size_t>(cad::paramIndex(*cad::findBlockType("sphere"), "pos.x"))] = 6.0;
    view.blockAt({0})->merges.push_back({view.document().blocks[1].id, false});
    view.setDocument(view.document());
    flush();
    auto mergeApply = view.findChildren<QToolButton*>(QStringLiteral("applyMerge"));
    CHECK(mergeApply.size() == 1);
    mergeApply[0]->click();
    flush();
    CHECK(view.document().blocks.size() == 2 && view.document().blocks[0].type == "mesh" &&
          view.document().blocks[0].merges.empty() && view.document().blocks[0].mesh);
    const cad::EvalResult merged = cad::build(view.document());
    CHECK(merged.ok() && merged.scene.parts.size() == 2);
    CHECK(view.undo() && view.document().blocks[0].type == "cube" && view.document().blocks[0].merges.size() == 1);
    CHECK(!view.applyMerge({0}, 3) && !view.applyMerge({7}, 0));
    view.setDocument({});
    view.addBlock(QStringLiteral("cube"));
    view.addBlock(QStringLiteral("sphere"));
    view.blockAt({0})->modifiers.push_back(cad::makeModifier("extrude"));
    view.blockAt({0})->modifiers.push_back(cad::makeModifier("move"));
    view.setDocument(view.document());
    flush();
    CHECK(!view.applyModifier({0}, 5) && !view.applyModifier({4}, 0));
    view.blockAt({0})->modifiers[0].selection.indices = {99};
    CHECK(!view.applyModifier({0}, 0) && view.document().blocks[0].type == "cube");
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));
    testAddAndEdit();
    testUniformFields();
    testFocusAndPick();
    testDuplicateAndMerge();
    testApplyAndHistory();
    testRemove();
    testChildren();
    testModifiers();
    testParameterlessModifiers();
    testTwoModifiers();
    testMirrorWithSubdivision();
    testSelections();
    testLibrary();
    testMenuGroups();
    if (failures == 0)
        std::puts("geometry-view-test: ok");
    return failures == 0 ? 0 : 1;
}
