#include <ui/TabMenuBar.h>
#include <ui/Theme.h>

#include <QApplication>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace ui {

namespace {

constexpr int kCloseDelayMs = 220;
constexpr int kItemMinWidth = 96;

class Panel : public QWidget {
public:
    explicit Panel(QWidget* parent) : QWidget(parent) {}

protected:
    void mousePressEvent(QMouseEvent* event) override { event->accept(); }

    void paintEvent(QPaintEvent*) override {
        const Theme& t = Theme::current();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(t.border, 1));
        painter.setBrush(t.surfaceAlt);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t.radius, t.radius);
    }
};

QLabel* makeHeading(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text.toUpper(), parent);
    QFont font = label->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 0.85);
    font.setLetterSpacing(QFont::PercentageSpacing, 105);
    label->setFont(font);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, Theme::current().textMuted);
    label->setPalette(palette);
    return label;
}

}  // namespace

TabMenuBar::TabMenuBar(QWidget* parent)
    : QWidget(parent), layout_(new QHBoxLayout(this)), closeTimer_(new QTimer(this)) {
    const Theme& t = Theme::current();
    layout_->setContentsMargins(t.padding, 4, t.padding, 4);
    layout_->setSpacing(t.spacing / 2);
    layout_->addStretch(1);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    closeTimer_->setSingleShot(true);
    closeTimer_->setInterval(kCloseDelayMs);
    connect(closeTimer_, &QTimer::timeout, this, [this] {
        if (!pinned_)
            closeMenu();
    });
}

TabMenuBar::~TabMenuBar() {
    closeMenu();
}

int TabMenuBar::addTab(const QString& label) {
    const int index = buttons_.size();
    auto* button = new QToolButton(this);
    button->setText(label + QStringLiteral(" ▾"));
    button->setAutoRaise(true);
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->installEventFilter(this);
    connect(button, &QToolButton::clicked, this, [this, index] { onTabClicked(index); });

    layout_->insertWidget(index, button);
    buttons_.append(button);
    groups_.append(QList<Group>());
    actionTabs_.append(false);
    return index;
}

int TabMenuBar::addActionTab(const QString& label) {
    const int index = addTab(label);
    actionTabs_[index] = true;
    buttons_[index]->setCheckable(false);
    buttons_[index]->setText(label);
    return index;
}

void TabMenuBar::setTabLabel(int tab, const QString& label) {
    if (tab >= 0 && tab < buttons_.size())
        buttons_[tab]->setText(actionTabs_[tab] ? label : label + QStringLiteral(" ▾"));
}

void TabMenuBar::setGroups(int tab, const QList<Group>& groups) {
    if (tab < 0 || tab >= groups_.size() || actionTabs_[tab])
        return;
    groups_[tab] = groups;
    if (isOpen() && openTab_ == tab)
        open(tab, pinned_);
}

QToolButton* TabMenuBar::tabButton(int tab) const {
    return tab >= 0 && tab < buttons_.size() ? buttons_[tab] : nullptr;
}

void TabMenuBar::openMenu(int tab) {
    if (tab >= 0 && tab < buttons_.size() && !actionTabs_[tab])
        open(tab, true);
}

void TabMenuBar::closeMenu() {
    if (!panel_)
        return;
    qApp->removeEventFilter(this);
    if (QWidget* top = window())
        top->removeEventFilter(this);
    panel_->hide();
    panel_->deleteLater();
    panel_.clear();
    openTab_ = -1;
    pinned_ = false;
    closeTimer_->stop();
    updateChecked();
}

void TabMenuBar::open(int tab, bool pinned) {
    closeTimer_->stop();
    const bool wasOpen = isOpen();
    if (panel_) {
        panel_->hide();
        panel_->deleteLater();
        panel_.clear();
    }

    pinned_ = pinned;
    openTab_ = tab;
    buildPanel(tab);
    placePanel(tab);
    panel_->show();
    panel_->raise();

    if (!wasOpen) {
        qApp->installEventFilter(this);
        if (QWidget* top = window())
            top->installEventFilter(this);
    }
    updateChecked();
}

void TabMenuBar::buildPanel(int tab) {
    const Theme& t = Theme::current();
    auto* panel = new Panel(window());
    panel->installEventFilter(this);
    panel_ = panel;

    auto* column = new QVBoxLayout(panel);
    column->setContentsMargins(t.padding, t.padding - 2, t.padding, t.padding);
    column->setSpacing(t.spacing / 2);

    for (const Group& group : groups_[tab]) {
        column->addWidget(makeHeading(group.label, panel));

        if (group.items.isEmpty()) {
            auto* empty = new QLabel(group.emptyText.isEmpty() ? QStringLiteral("Kosong") : group.emptyText, panel);
            QFont font = empty->font();
            font.setItalic(true);
            empty->setFont(font);
            QPalette palette = empty->palette();
            palette.setColor(QPalette::WindowText, t.textMuted);
            empty->setPalette(palette);
            column->addWidget(empty);
            continue;
        }

        auto* grid = new QGridLayout;
        grid->setSpacing(2);
        int row = 0, col = 0;
        for (const Item& item : group.items) {
            auto* button = new QToolButton(panel);
            button->setText(item.label);
            button->setAutoRaise(true);
            button->setCursor(Qt::PointingHandCursor);
            button->setMinimumWidth(kItemMinWidth);
            if (group.columns == 1) {
                button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
                button->setStyleSheet(QStringLiteral("QToolButton { text-align: left; padding: 4px 10px; }"));
            }
            connect(button, &QToolButton::clicked, this, [this, tab, id = item.id] {
                emit itemActivated(tab, id);
                closeMenu();
            });
            grid->addWidget(button, row, col);
            if (++col == std::max(1, group.columns)) {
                col = 0;
                ++row;
            }
        }
        column->addLayout(grid);
    }
}

void TabMenuBar::placePanel(int tab) {
    QWidget* top = window();
    panel_->adjustSize();

    const int width = std::min(panel_->width(), top->width());
    panel_->resize(width, panel_->height());

    const int buttonX = buttons_[tab]->mapTo(this, QPoint(0, 0)).x();
    const QPoint anchor = mapTo(top, QPoint(buttonX, height()));
    const int x = std::clamp(anchor.x(), 0, std::max(0, top->width() - width));
    panel_->move(x, anchor.y());
}

void TabMenuBar::onTabClicked(int tab) {
    if (actionTabs_[tab]) {
        closeMenu();
        emit tabTriggered(tab);
        return;
    }
    if (isOpen() && openTab_ == tab) {
        if (pinned_)
            closeMenu();
        else
            pinned_ = true;
    } else {
        open(tab, true);
        if (!buttons_[tab]->underMouse() && panel_) {
            if (auto* first = panel_->findChild<QToolButton*>())
                first->setFocus();
        }
    }
    updateChecked();
}

void TabMenuBar::scheduleClose() {
    if (isOpen() && !pinned_)
        closeTimer_->start();
}

void TabMenuBar::updateChecked() {
    for (int i = 0; i < buttons_.size(); ++i)
        buttons_[i]->setChecked(isOpen() && openTab_ == i);
}

int TabMenuBar::tabOf(const QObject* object) const {
    for (int i = 0; i < buttons_.size(); ++i)
        if (buttons_[i] == object)
            return i;
    return -1;
}

bool TabMenuBar::belongsToMenu(const QWidget* widget) const {
    if (widget == this || isAncestorOf(widget))
        return true;
    return panel_ && (widget == panel_ || panel_->isAncestorOf(widget));
}

bool TabMenuBar::eventFilter(QObject* watched, QEvent* event) {
    switch (event->type()) {
    case QEvent::Enter: {
        const int tab = tabOf(watched);
        if (tab >= 0 && actionTabs_[tab]) {
            scheduleClose();
        } else if (tab >= 0) {
            closeTimer_->stop();
            if (!isOpen() || openTab_ != tab)
                open(tab, isOpen() && pinned_);
        } else if (panel_ && watched == panel_) {
            closeTimer_->stop();
        }
        break;
    }
    case QEvent::Leave:
        if (tabOf(watched) >= 0 || (panel_ && watched == panel_))
            scheduleClose();
        break;
    case QEvent::MouseButtonPress: {
        const auto* widget = qobject_cast<const QWidget*>(watched);
        if (isOpen() && widget && !belongsToMenu(widget))
            closeMenu();
        break;
    }
    case QEvent::KeyPress:
        if (isOpen() && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            const int tab = openTab_;
            closeMenu();
            if (QToolButton* button = tabButton(tab))
                button->setFocus();
        }
        break;
    case QEvent::WindowDeactivate:
    case QEvent::Resize:
        if (isOpen() && watched == window())
            closeMenu();
        break;
    default:
        break;
    }
    return false;
}

bool TabMenuBar::event(QEvent* event) {
    if (event->type() == Theme::changedEventType())
        update();
    return QWidget::event(event);
}

void TabMenuBar::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    closeMenu();
}

void TabMenuBar::paintEvent(QPaintEvent*) {
    const Theme& t = Theme::current();
    QPainter painter(this);
    painter.fillRect(rect(), t.surface);
    painter.setPen(t.border);
    painter.drawLine(0, height() - 1, width(), height() - 1);
}

}  // namespace ui
