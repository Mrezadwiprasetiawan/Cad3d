#include <ui/View.h>
#include <ui/ProgressIndicator.h>
#include <ui/Theme.h>

#include <QBoxLayout>
#include <QPainter>

namespace ui {

class BusyOverlay : public QWidget {
public:
    explicit BusyOverlay(QWidget* parent)
        : QWidget(parent),
          indicator_(new ProgressIndicator(ProgressIndicator::Style::Spinner, this)) {
        indicator_->setIndeterminate(true);
        auto* layout = new QVBoxLayout(this);
        layout->addStretch();
        layout->addWidget(indicator_, 0, Qt::AlignHCenter);
        layout->addStretch();
        hide();
    }

    ProgressIndicator* indicator() const { return indicator_; }

protected:
    void paintEvent(QPaintEvent*) override {
        QColor veil = Theme::current().background;
        veil.setAlpha(150);
        QPainter(this).fillRect(rect(), veil);
    }

private:
    ProgressIndicator* indicator_;
};

View::View(Orientation orientation, QWidget* parent)
    : QWidget(parent),
      content_(new QWidget(this)),
      layout_(new QBoxLayout(QBoxLayout::TopToBottom, content_)) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(content_);

    overlay_ = new BusyOverlay(this);

    setOrientation(orientation);
    applyMetrics();
}

View::Orientation View::orientation() const {
    return layout_->direction() == QBoxLayout::TopToBottom ? Orientation::Vertical
                                                           : Orientation::Horizontal;
}

void View::setOrientation(Orientation orientation) {
    layout_->setDirection(orientation == Orientation::Vertical ? QBoxLayout::TopToBottom
                                                               : QBoxLayout::LeftToRight);
}

void View::setPadding(int pixels) {
    padding_ = pixels;
    applyMetrics();
}

void View::setSpacing(int pixels) {
    spacing_ = pixels;
    applyMetrics();
}

void View::add(QWidget* widget, int stretch) {
    layout_->addWidget(widget, stretch);
}

void View::addStretch(int stretch) {
    layout_->addStretch(stretch);
}

void View::addSpacing(int pixels) {
    layout_->addSpacing(pixels);
}

void View::clear() {
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

ProgressIndicator* View::busyIndicator() const {
    return overlay_->indicator();
}

void View::setBusy(bool busy) {
    if (busy_ == busy)
        return;
    busy_ = busy;
    content_->setEnabled(!busy);
    if (busy) {
        overlay_->setGeometry(rect());
        overlay_->raise();
        overlay_->show();
    } else {
        overlay_->hide();
    }
}

bool View::event(QEvent* event) {
    if (event->type() == Theme::changedEventType()) {
        applyMetrics();
        update();
    }
    return QWidget::event(event);
}

void View::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    overlay_->setGeometry(rect());
}

void View::applyMetrics() {
    const Theme& t = Theme::current();
    const int padding = padding_.value_or(t.padding);
    layout_->setContentsMargins(padding, padding, padding, padding);
    layout_->setSpacing(spacing_.value_or(t.spacing));
}

}  // namespace ui
