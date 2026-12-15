#include <ui/ChoiceField.h>
#include <ui/NumberField.h>
#include <ui/ModeTabBar.h>
#include <ui/TabMenuBar.h>
#include <ui/Splitter.h>
#include <ui/View.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QThread>
#include <QToolButton>

#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 2000) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return predicate();
}

void settle(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}

void type(QWidget* widget, const QString& text) {
    for (const QChar c : text) {
        QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
        QApplication::sendEvent(widget, &press);
        QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(c));
        QApplication::sendEvent(widget, &release);
    }
}

void pressKey(QWidget* widget, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(widget, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(widget, &release);
}

void enter(QWidget* widget) {
    QEnterEvent event(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
    QApplication::sendEvent(widget, &event);
}

void leave(QWidget* widget) {
    QEvent event(QEvent::Leave);
    QApplication::sendEvent(widget, &event);
}

void testFloatField() {
    ui::NumberField field(ui::NumberField::Kind::Float);
    field.setRange(-100, 100);
    std::vector<double> got;
    QObject::connect(&field, &ui::NumberField::valueChanged, [&](double v) { got.push_back(v); });

    field.selectAll();
    type(&field, "abc");
    CHECK(field.text() == "0");

    field.selectAll();
    type(&field, "-12,5x");
    CHECK(field.text() == "-12.5");
    CHECK(!got.empty() && got.back() == -12.5);
    CHECK(field.value() == -12.5);

    field.selectAll();
    type(&field, "1.2.3");
    CHECK(field.text() == "1.23");

    field.selectAll();
    type(&field, "1e5");
    CHECK(field.text() == "15");
}

void testNonNegativeAndClamp() {
    ui::NumberField field(ui::NumberField::Kind::Float);
    field.setRange(0, 10);
    std::vector<double> got;
    QObject::connect(&field, &ui::NumberField::valueChanged, [&](double v) { got.push_back(v); });

    field.selectAll();
    type(&field, "-");
    CHECK(field.text() == "0");

    type(&field, "7");
    CHECK(field.text() == "7");
    CHECK(!got.empty() && got.back() == 7.0);
    type(&field, "0");
    CHECK(field.text() == "70");
    CHECK(got.back() == 7.0);
    CHECK(field.value() == 7.0);

    pressKey(&field, Qt::Key_Return);
    CHECK(field.text() == "10");
    CHECK(field.value() == 10.0);
    CHECK(got.back() == 10.0);

    field.clear();
    pressKey(&field, Qt::Key_Return);
    CHECK(field.text() == "10");
    CHECK(field.value() == 10.0);
}

void testIntField() {
    ui::NumberField field(ui::NumberField::Kind::Int);
    field.setRange(3, 256);
    field.selectAll();
    type(&field, "12.5a");
    CHECK(field.text() == "125");

    field.selectAll();
    type(&field, "1");
    pressKey(&field, Qt::Key_Return);
    CHECK(field.text() == "3");
    CHECK(field.value() == 3.0);

    ui::NumberField signedField(ui::NumberField::Kind::Int);
    signedField.setRange(-5, 5);
    signedField.selectAll();
    type(&signedField, "-4");
    CHECK(signedField.text() == "-4");
    CHECK(signedField.value() == -4.0);
}

void testSetValue() {
    ui::NumberField field(ui::NumberField::Kind::Float);
    field.setRange(-1000, 1000);
    int emitted = 0;
    QObject::connect(&field, &ui::NumberField::valueChanged, [&](double) { ++emitted; });

    field.setValue(0.5);
    CHECK(field.text() == "0.5");
    field.setValue(10);
    CHECK(field.text() == "10");
    field.setValue(-0.0);
    CHECK(field.text() == "0");
    field.setValue(1e9);
    CHECK(field.value() == 1000.0);
    field.setValue(0.000000001);
    CHECK(field.text() == "0.000000001");
    CHECK(emitted == 0);

    CHECK(ui::NumberField::format(3.0, ui::NumberField::Kind::Int) == "3");
    CHECK(ui::NumberField::format(2.5, ui::NumberField::Kind::Float) == "2.5");
}

void testChoiceField() {
    ui::ChoiceField field;
    field.setChoices({"Catmull-Clark", "Simple"});
    CHECK(field.count() == 2 && field.index() == 0);
    int emitted = 0, last = -1;
    QObject::connect(&field, &ui::ChoiceField::indexChanged, [&](int i) {
        ++emitted;
        last = i;
    });
    field.setIndex(1);
    CHECK(field.index() == 1 && emitted == 0);
    field.show();
    QCoreApplication::processEvents();
    field.setChoices({"A", "B", "C"});
    CHECK(field.count() == 3 && emitted == 0);
    Q_EMIT field.activated(2);
    CHECK(emitted == 1 && last == 2);
}

QList<ui::TabMenuBar::Group> sampleGroups() {
    QList<ui::TabMenuBar::Group> groups;
    groups.append({"Dasar", {{"triangle", "Segitiga"}, {"rectangle", "Persegi"}}, {}});
    groups.append({"Tinggi", {}, "Belum ada"});
    return groups;
}

QToolButton* findItem(ui::TabMenuBar& bar, const QString& text) {
    if (!bar.panel())
        return nullptr;
    for (QToolButton* button : bar.panel()->findChildren<QToolButton*>())
        if (button->text() == text)
            return button;
    return nullptr;
}

void testTabMenuHover() {
    ui::View root;
    auto* bar = root.emplace<ui::TabMenuBar>();
    bar->addTab("Geometri");
    bar->setTabLabel(0, "Geometry");
    CHECK(bar->tabButton(0)->text().startsWith("Geometry"));
    bar->setTabLabel(5, "x");
    bar->setTabLabel(0, "Geometri");
    bar->setGroups(0, sampleGroups());
    root.addStretch();
    root.resize(600, 400);
    root.show();
    QToolButton* tab = bar->tabButton(0);

    CHECK(bar->tabCount() == 1);
    CHECK(!bar->isOpen());

    enter(tab);
    CHECK(bar->isOpen());
    CHECK(bar->openTab() == 0);
    CHECK(!bar->isPinned());
    CHECK(bar->panel()->parentWidget() == &root);
    CHECK(bar->panel()->y() == bar->mapTo(&root, QPoint(0, bar->height())).y());
    CHECK(tab->isChecked());
    CHECK(findItem(*bar, "Segitiga") != nullptr);
    CHECK(findItem(*bar, "Persegi") != nullptr);
    bool hasEmptyText = false;
    for (const QLabel* label : bar->panel()->findChildren<QLabel*>())
        hasEmptyText = hasEmptyText || label->text() == "Belum ada";
    CHECK(hasEmptyText);

    leave(tab);
    CHECK(bar->isOpen());
    CHECK(waitFor([&] { return !bar->isOpen(); }));
    CHECK(!tab->isChecked());

    enter(tab);
    CHECK(bar->isOpen());
    leave(tab);
    enter(bar->panel());
    settle(450);
    CHECK(bar->isOpen());
    leave(bar->panel());
    CHECK(waitFor([&] { return !bar->isOpen(); }));
}

void testActionTab() {
    ui::View root;
    auto* bar = root.emplace<ui::TabMenuBar>();
    bar->addTab("Geometri");
    bar->setGroups(0, sampleGroups());
    const int action = bar->addActionTab("Pengaturan");
    bar->setGroups(action, sampleGroups());
    root.addStretch();
    root.resize(600, 400);
    root.show();

    CHECK(!bar->tabButton(action)->text().contains(QChar(0x25BE)) && bar->tabButton(0)->text().contains(QChar(0x25BE)));
    int triggered = -1;
    QObject::connect(bar, &ui::TabMenuBar::tabTriggered, [&](int tab) { triggered = tab; });

    enter(bar->tabButton(action));
    settle(100);
    CHECK(!bar->isOpen());
    bar->openMenu(action);
    CHECK(!bar->isOpen());

    bar->openMenu(0);
    CHECK(bar->isOpen());
    bar->tabButton(action)->click();
    CHECK(triggered == action && !bar->isOpen());
    bar->setTabLabel(action, "Settings");
    CHECK(bar->tabButton(action)->text() == "Settings");
}

void testTabMenuClick() {
    ui::View root;
    auto* bar = root.emplace<ui::TabMenuBar>();
    bar->addTab("Geometri");
    bar->setGroups(0, sampleGroups());
    root.addStretch();
    auto* outside = new QLabel("di luar", &root);
    root.resize(600, 400);
    root.show();
    QToolButton* tab = bar->tabButton(0);

    enter(tab);
    tab->click();
    CHECK(bar->isOpen() && bar->isPinned());
    leave(tab);
    settle(450);
    CHECK(bar->isOpen());
    tab->click();
    CHECK(!bar->isOpen());

    bar->openMenu(0);
    CHECK(bar->isOpen() && bar->isPinned());
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(1, 1), QPointF(1, 1), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(bar->panel(), &press);
    CHECK(bar->isOpen());
    QApplication::sendEvent(outside, &press);
    CHECK(!bar->isOpen());

    bar->openMenu(0);
    pressKey(&root, Qt::Key_Escape);
    CHECK(!bar->isOpen());

    QString activatedId;
    int activatedTab = -1;
    QObject::connect(bar, &ui::TabMenuBar::itemActivated, [&](int t, const QString& id) {
        activatedTab = t;
        activatedId = id;
    });
    enter(tab);
    QToolButton* item = findItem(*bar, "Segitiga");
    CHECK(item != nullptr);
    if (item)
        item->click();
    CHECK(activatedTab == 0);
    CHECK(activatedId == "triangle");
    CHECK(!bar->isOpen());
}

void testTabMenuClampsToWindow() {
    ui::View root;
    auto* bar = root.emplace<ui::TabMenuBar>();
    bar->addTab("Geometri");
    bar->setGroups(0, sampleGroups());
    root.addStretch();
    root.resize(300, 300);
    root.show();
    bar->openMenu(0);
    CHECK(bar->panel()->x() >= 0);
    CHECK(bar->panel()->x() + bar->panel()->width() <= root.width());
    bar->closeMenu();
}

void testSplitter() {
    ui::Splitter split(Qt::Horizontal);
    auto* left = new QLabel("kiri");
    auto* right = new QLabel("kanan");
    split.add(left, 1);
    split.add(right, 2);
    split.setRatio({1, 2});
    split.resize(900, 200);
    split.show();
    QApplication::processEvents();
    CHECK(split.count() == 2 && split.handle(1) != nullptr);
    CHECK(std::abs(right->width() - 2 * left->width()) < 40);
    split.setSizes({600, 291});
    QApplication::processEvents();
    CHECK(left->width() > right->width());
    CHECK(!split.childrenCollapsible());
}

void testModeTabBar() {
    ui::ModeTabBar bar;
    bar.addTab(QStringLiteral("Satu"));
    bar.addTab(QStringLiteral("Dua"));
    bar.resize(400, bar.sizeHint().height());
    bar.show();
    QApplication::processEvents();
    int changes = 0, last = -1;
    QObject::connect(&bar, &ui::ModeTabBar::currentChanged, [&](int tab) {
        ++changes;
        last = tab;
    });
    CHECK(bar.tabCount() == 2 && bar.current() == 0);
    const auto click = [&](int tab) {
        const QPointF position = bar.tabRect(tab).center();
        QMouseEvent press(QEvent::MouseButtonPress, position, bar.mapToGlobal(position), Qt::LeftButton, Qt::LeftButton,
                          Qt::NoModifier);
        QApplication::sendEvent(&bar, &press);
    };
    click(1);
    CHECK(bar.current() == 1 && changes == 1 && last == 1);
    click(1);
    CHECK(changes == 1);
    bar.setCurrent(0);
    CHECK(bar.current() == 0 && changes == 1);
    bar.setCurrent(5);
    CHECK(bar.current() == 0);
    bar.setTabLabel(1, QStringLiteral("Tab yang jauh lebih panjang"));
    CHECK(bar.tabRect(1).width() > bar.tabRect(0).width());
    CHECK(bar.tabLabel(1) == QStringLiteral("Tab yang jauh lebih panjang"));
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    testFloatField();
    testNonNegativeAndClamp();
    testIntField();
    testSetValue();
    testChoiceField();
    testTabMenuHover();
    testActionTab();
    testTabMenuClick();
    testTabMenuClampsToWindow();
    testSplitter();
    testModeTabBar();
    if (failures == 0)
        std::puts("ui-widgets-test: ok");
    return failures == 0 ? 0 : 1;
}
