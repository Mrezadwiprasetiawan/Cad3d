#include <ui/Splitter.h>
#include <ui/Theme.h>

#include <QEnterEvent>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSplitterHandle>

namespace ui {

namespace {

constexpr int kHandleWidth = 9;

class Handle : public QSplitterHandle {
public:
    Handle(Qt::Orientation orientation, QSplitter* parent) : QSplitterHandle(orientation, parent) {
        setAttribute(Qt::WA_Hover);
    }

protected:
    bool event(QEvent* event) override {
        if (event->type() == Theme::changedEventType())
            update();
        return QSplitterHandle::event(event);
    }

    void enterEvent(QEnterEvent* event) override {
        hover_ = true;
        update();
        QSplitterHandle::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        hover_ = false;
        update();
        QSplitterHandle::leaveEvent(event);
    }

    void paintEvent(QPaintEvent*) override {
        const Theme& theme = Theme::current();
        QPainter painter(this);
        const QColor color = hover_ || down_ ? theme.accent : theme.border;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        constexpr int kLine = 2;
        if (orientation() == Qt::Horizontal)
            painter.drawRect((width() - kLine) / 2, 0, kLine, height());
        else
            painter.drawRect(0, (height() - kLine) / 2, width(), kLine);
    }

    void mousePressEvent(QMouseEvent* event) override {
        down_ = true;
        update();
        QSplitterHandle::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        down_ = false;
        update();
        QSplitterHandle::mouseReleaseEvent(event);
    }

private:
    bool hover_ = false;
    bool down_ = false;
};

}  // namespace

Splitter::Splitter(Qt::Orientation orientation, QWidget* parent) : QSplitter(orientation, parent) {
    setHandleWidth(kHandleWidth);
    setChildrenCollapsible(false);
    setOpaqueResize(true);
}

QSplitterHandle* Splitter::createHandle() {
    return new Handle(orientation(), this);
}

void Splitter::add(QWidget* widget, int stretch) {
    addWidget(widget);
    setStretchFactor(indexOf(widget), stretch);
}

void Splitter::setRatio(const QList<int>& weights) {
    QList<int> sizes;
    for (const int weight : weights)
        sizes.push_back(weight * 1000);
    setSizes(sizes);
}

}  // namespace ui
