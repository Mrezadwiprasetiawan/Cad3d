#include <ui/Theme.h>

#include <QApplication>
#include <QPalette>
#include <QWidget>

namespace ui {

namespace {

Theme& storage() {
    static Theme theme;
    return theme;
}

QPalette makePalette(const Theme& t) {
    QPalette p;
    p.setColor(QPalette::Window, t.background);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.surface);
    p.setColor(QPalette::AlternateBase, t.surfaceAlt);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::Button, t.surfaceAlt);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::BrightText, t.danger);
    p.setColor(QPalette::ToolTipBase, t.surfaceAlt);
    p.setColor(QPalette::ToolTipText, t.text);
    p.setColor(QPalette::PlaceholderText, t.textMuted);
    p.setColor(QPalette::Highlight, t.accent);
    p.setColor(QPalette::HighlightedText, t.background);
    p.setColor(QPalette::Link, t.accent);
    p.setColor(QPalette::Mid, t.border);
    p.setColor(QPalette::Dark, t.border.darker(130));
    p.setColor(QPalette::Light, t.surfaceAlt.lighter(130));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, t.textMuted);
    return p;
}

}  // namespace

Theme Theme::dark() {
    return Theme{};
}

Theme Theme::light() {
    Theme t;
    t.background = QColor(0xf4, 0xf5, 0xf7);
    t.surface = QColor(0xff, 0xff, 0xff);
    t.surfaceAlt = QColor(0xe6, 0xe8, 0xec);
    t.border = QColor(0xc9, 0xcd, 0xd5);
    t.text = QColor(0x1b, 0x1d, 0x23);
    t.textMuted = QColor(0x5f, 0x66, 0x73);
    t.accent = QColor(0x1f, 0x6f, 0xeb);
    t.danger = QColor(0xc9, 0x3a, 0x3a);
    t.viewportBackground = QColor(0xe9, 0xeb, 0xef);
    t.gridMinor = QColor(0xd6, 0xd9, 0xdf);
    t.gridMajor = QColor(0xb7, 0xbc, 0xc6);
    t.axisX = QColor(0xc9, 0x3a, 0x3a);
    t.axisY = QColor(0x2e, 0x9e, 0x45);
    t.axisZ = QColor(0x1f, 0x6f, 0xeb);
    t.selection = QColor(0xf0, 0x7a, 0x00);
    return t;
}

const Theme& Theme::current() {
    return storage();
}

void Theme::set(const Theme& theme) {
    storage() = theme;
    if (!QCoreApplication::instance())
        return;
    QApplication::setPalette(makePalette(theme));
    for (QWidget* w : QApplication::allWidgets()) {
        QEvent event(changedEventType());
        QCoreApplication::sendEvent(w, &event);
        w->update();
    }
}

void Theme::apply(QApplication& app) {
    app.setStyle(QStringLiteral("Fusion"));
    QApplication::setPalette(makePalette(storage()));
}

QEvent::Type Theme::changedEventType() {
    static const auto type = static_cast<QEvent::Type>(QEvent::registerEventType());
    return type;
}

}  // namespace ui
