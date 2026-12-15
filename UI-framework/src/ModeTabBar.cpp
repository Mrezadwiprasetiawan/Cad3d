#include <ui/ModeTabBar.h>

#include <ui/FontStyle.h>
#include <ui/Theme.h>

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace ui {

namespace {
constexpr int kUnderline = 3;
}

ModeTabBar::ModeTabBar(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

int ModeTabBar::addTab(const QString& label) {
    labels_.append(label);
    updateGeometry();
    update();
    return labels_.size() - 1;
}

void ModeTabBar::setTabLabel(int tab, const QString& label) {
    if (tab < 0 || tab >= labels_.size())
        return;
    labels_[tab] = label;
    updateGeometry();
    update();
}

QString ModeTabBar::tabLabel(int tab) const {
    return tab >= 0 && tab < labels_.size() ? labels_[tab] : QString();
}

void ModeTabBar::setCurrent(int tab) {
    if (tab < 0 || tab >= labels_.size() || tab == current_)
        return;
    current_ = tab;
    update();
}

int ModeTabBar::tabWidth(int tab) const {
    const Theme& t = Theme::current();
    QFont bold = font();
    bold.setBold(true);
    return QFontMetrics(bold).horizontalAdvance(labels_[tab]) + t.padding * 3;
}

QRect ModeTabBar::tabRect(int tab) const {
    if (tab < 0 || tab >= labels_.size())
        return {};
    const Theme& t = Theme::current();
    int x = t.padding;
    for (int i = 0; i < tab; ++i)
        x += tabWidth(i);
    return QRect(x, 0, tabWidth(tab), height());
}

int ModeTabBar::tabAt(const QPoint& position) const {
    for (int i = 0; i < labels_.size(); ++i)
        if (tabRect(i).contains(position))
            return i;
    return -1;
}

QSize ModeTabBar::sizeHint() const {
    const Theme& t = Theme::current();
    int width = t.padding * 2;
    for (int i = 0; i < labels_.size(); ++i)
        width += tabWidth(i);
    return {width, fontMetrics().height() + t.padding + kUnderline};
}

QSize ModeTabBar::minimumSizeHint() const {
    return sizeHint();
}

bool ModeTabBar::event(QEvent* event) {
    if (event->type() == Theme::changedEventType())
        update();
    return QWidget::event(event);
}

void ModeTabBar::paintEvent(QPaintEvent*) {
    const Theme& t = Theme::current();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), t.background);
    painter.setPen(t.border);
    painter.drawLine(0, height() - 1, width(), height() - 1);

    for (int i = 0; i < labels_.size(); ++i) {
        const QRect r = tabRect(i);
        const bool active = i == current_;
        if (active)
            painter.fillRect(r.adjusted(0, 3, 0, 0), t.surface);
        else if (i == hover_)
            painter.fillRect(r.adjusted(0, 3, 0, 0), t.surfaceAlt);
        QFont f = font();
        f.setBold(active);
        painter.setFont(f);
        painter.setPen(active ? t.text : t.textMuted);
        painter.drawText(r.adjusted(0, 0, 0, -kUnderline), Qt::AlignCenter, labels_[i]);
        if (active)
            painter.fillRect(QRect(r.left(), height() - kUnderline, r.width(), kUnderline), t.accent);
    }
}

void ModeTabBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton)
        return;
    const int tab = tabAt(event->position().toPoint());
    if (tab < 0 || tab == current_)
        return;
    current_ = tab;
    update();
    emit currentChanged(tab);
}

void ModeTabBar::mouseMoveEvent(QMouseEvent* event) {
    const int tab = tabAt(event->position().toPoint());
    if (tab != hover_) {
        hover_ = tab;
        setCursor(tab >= 0 && tab != current_ ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void ModeTabBar::leaveEvent(QEvent* event) {
    hover_ = -1;
    unsetCursor();
    update();
    QWidget::leaveEvent(event);
}

}  // namespace ui
