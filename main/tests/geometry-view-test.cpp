#include <app/BlockCard.h>
#include <app/GeometryView.h>

#include <ui/NumberField.h>

#include <QApplication>
#include <QAction>
#include <QKeyEvent>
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
    testAddAndEdit();
    testRemove();
    testChildren();
    testModifiers();
    testMenuGroups();
    if (failures == 0)
        std::puts("geometry-view-test: ok");
    return failures == 0 ? 0 : 1;
}
