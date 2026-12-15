#include <ui/ModeTabBar.h>
#include <ui/NumberField.h>
#include <ui/ProgressIndicator.h>
#include <ui/TabMenuBar.h>
#include <ui/Theme.h>
#include <ui/View.h>

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTimer>

namespace {

using ui::ProgressIndicator;
using ui::View;

QLabel* caption(View& view, const QString& text) {
    auto* label = view.emplace<QLabel>(text);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, ui::Theme::current().textMuted);
    label->setPalette(palette);
    return label;
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    ui::Theme::apply(app);

    QString grabDir;
    const QStringList args = app.arguments();
    if (const int i = args.indexOf(QStringLiteral("--grab")); i >= 0 && i + 1 < args.size())
        grabDir = args.at(i + 1);

    View root;
    root.setWindowTitle(QStringLiteral("UI-framework test"));
    root.resize(560, 700);

    auto* title = root.emplace<QLabel>(QStringLiteral("Progress indicators"));
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.4);
    titleFont.setBold(true);
    title->setFont(titleFont);

    caption(root, QStringLiteral("Bar, determinate"));
    auto* bar = root.emplace<ProgressIndicator>(ProgressIndicator::Style::Bar);
    bar->setTextVisible(true);

    caption(root, QStringLiteral("Bar, indeterminate"));
    auto* barBusy = root.emplace<ProgressIndicator>(ProgressIndicator::Style::Bar);
    barBusy->setIndeterminate(true);

    caption(root, QStringLiteral("Spinner, determinate and indeterminate"));
    auto* row = root.emplace<View>(View::Orientation::Horizontal);
    row->setPadding(0);
    auto* spinner = row->emplace<ProgressIndicator>(ProgressIndicator::Style::Spinner);
    spinner->setTextVisible(true);
    auto* spinnerBusy = row->emplace<ProgressIndicator>(ProgressIndicator::Style::Spinner);
    spinnerBusy->setIndeterminate(true);
    row->addStretch();

    caption(root, QStringLiteral("Value"));
    auto* slider = root.emplace<QSlider>(Qt::Horizontal);
    slider->setRange(0, 100);
    QObject::connect(slider, &QSlider::valueChanged, slider, [bar, spinner](int v) {
        bar->setValue(v / 100.0);
        spinner->setValue(v / 100.0);
    });

    auto* autoRun = root.emplace<QCheckBox>(QStringLiteral("Auto-advance"));
    auto* timer = new QTimer(&root);
    timer->setInterval(30);
    QObject::connect(timer, &QTimer::timeout, slider, [slider] {
        slider->setValue((slider->value() + 1) % (slider->maximum() + 1));
    });
    QObject::connect(autoRun, &QCheckBox::toggled, timer, [timer](bool on) {
        if (on)
            timer->start();
        else
            timer->stop();
    });

    auto* busyButton = root.emplace<QPushButton>(QStringLiteral("Show busy overlay (2 s)"));
    QObject::connect(busyButton, &QPushButton::clicked, &root, [&root] {
        root.setBusy(true);
        QTimer::singleShot(2000, &root, [&root] { root.setBusy(false); });
    });

    caption(root, QStringLiteral("NumberField: Float, Int 0-255, non-negatif"));
    auto* last = new QLabel(QStringLiteral("(belum ada input)"));
    auto* fields = root.emplace<View>(View::Orientation::Horizontal);
    fields->setPadding(0);
    auto* f1 = new ui::NumberField(ui::NumberField::Kind::Float);
    auto* f2 = new ui::NumberField(ui::NumberField::Kind::Int);
    f2->setRange(0, 255);
    auto* f3 = new ui::NumberField(ui::NumberField::Kind::Float);
    f3->setRange(0, 1e6);
    for (auto* f : {f1, f2, f3}) {
        fields->add(f, 1);
        QObject::connect(f, &ui::NumberField::valueChanged, last,
                         [last](double v) { last->setText(QStringLiteral("nilai: %1").arg(v)); });
    }
    root.add(last);

    caption(root, QStringLiteral("TabMenuBar (hover atau klik)"));
    auto* tabs = root.emplace<ui::TabMenuBar>();
    const int tab = tabs->addTab(QStringLiteral("Contoh"));
    tabs->setGroups(tab, {{QStringLiteral("Grup A"), {{"a1", "Satu"}, {"a2", "Dua"}}, {}},
                          {QStringLiteral("Grup Kosong"), {}, QStringLiteral("Belum ada")}});
    QObject::connect(tabs, &ui::TabMenuBar::itemActivated, last,
                     [last](int, const QString& id) { last->setText(QStringLiteral("menu: %1").arg(id)); });

    caption(root, QStringLiteral("ModeTabBar (tab aktif terfokus)"));
    auto* modes = root.emplace<ui::ModeTabBar>();
    modes->addTab(QStringLiteral("Geometri"));
    modes->addTab(QStringLiteral("Animasi"));
    QObject::connect(modes, &ui::ModeTabBar::currentChanged, last,
                     [last](int tab) { last->setText(QStringLiteral("mode: %1").arg(tab)); });

    root.addStretch();

    if (grabDir.isEmpty()) {
        root.show();
        return app.exec();
    }

    QDir().mkpath(grabDir);
    slider->setValue(65);
    root.show();

    bool ok = true;
    QTimer::singleShot(600, &root, [&] {
        ok = root.grab().save(grabDir + QStringLiteral("/normal.png")) && ok;
        root.setBusy(true);
        QTimer::singleShot(600, &root, [&] {
            ok = root.grab().save(grabDir + QStringLiteral("/busy.png")) && ok;
            QCoreApplication::exit(ok ? 0 : 1);
        });
    });
    return app.exec();
}
