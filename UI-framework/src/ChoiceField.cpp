#include <ui/ChoiceField.h>

#include <ui/Theme.h>

#include <QPalette>
#include <QWheelEvent>

namespace ui {

ChoiceField::ChoiceField(QWidget* parent) : QComboBox(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QComboBox::activated, this, &ChoiceField::indexChanged);
    applyTheme();
}

void ChoiceField::setChoices(const QStringList& choices) {
    const QSignalBlocker blocker(this);
    clear();
    addItems(choices);
}

void ChoiceField::setIndex(int index) {
    const QSignalBlocker blocker(this);
    setCurrentIndex(index);
}

void ChoiceField::wheelEvent(QWheelEvent* event) {
    if (hasFocus())
        QComboBox::wheelEvent(event);
    else
        event->ignore();
}

bool ChoiceField::event(QEvent* event) {
    if (event->type() == Theme::changedEventType())
        applyTheme();
    return QComboBox::event(event);
}

void ChoiceField::applyTheme() {
    const Theme& t = Theme::current();
    QPalette p = palette();
    p.setColor(QPalette::Base, t.surface);
    p.setColor(QPalette::Button, t.surface);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Highlight, t.accent);
    setPalette(p);
}

}  // namespace ui
