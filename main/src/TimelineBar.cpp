#include <app/TimelineBar.h>

#include <ui/Theme.h>

#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>

#include <algorithm>
#include <cmath>

namespace app {

namespace {
constexpr int kMargin = 12;
constexpr int kRulerHeight = 18;
}  // namespace

TimelineBar::TimelineBar(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(false);
}

void TimelineBar::setFrames(int frames) {
    frames_ = std::max(1, frames);
    update();
}

void TimelineBar::setCurrent(double frame) {
    current_ = frame;
    update();
}

void TimelineBar::setKeys(std::vector<double> selected, std::vector<double> others) {
    selected_ = std::move(selected);
    others_ = std::move(others);
    update();
}

double TimelineBar::xOf(double frame) const {
    const double span = std::max(1, width() - 2 * kMargin);
    return kMargin + span * std::clamp(frame / frames_, 0.0, 1.0);
}

int TimelineBar::frameAt(double x) const {
    const double span = std::max(1, width() - 2 * kMargin);
    const double t = std::clamp((x - kMargin) / span, 0.0, 1.0);
    return static_cast<int>(std::lround(t * frames_));
}

QSize TimelineBar::sizeHint() const {
    return {240, 54};
}

QSize TimelineBar::minimumSizeHint() const {
    return {80, 54};
}

void TimelineBar::paintEvent(QPaintEvent*) {
    const ui::Theme& theme = ui::Theme::current();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), theme.surfaceAlt);

    const double span = std::max(1, width() - 2 * kMargin);
    const double perFrame = span / frames_;
    int step = 1;
    for (const int candidate : {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000}) {
        step = candidate;
        if (perFrame * candidate >= 44.0)
            break;
    }
    const int minorStep = std::max(1, step / 5);
    painter.setPen(theme.textMuted);
    QFont small = font();
    small.setPointSizeF(std::max(6.0, font().pointSizeF() * 0.85));
    painter.setFont(small);
    for (int f = 0; f <= frames_; f += minorStep) {
        const double x = xOf(f);
        const bool major = f % step == 0;
        painter.setPen(QPen(major ? theme.textMuted : theme.border, 1.0));
        painter.drawLine(QPointF(x, kRulerHeight - (major ? 7 : 3)), QPointF(x, kRulerHeight));
        if (major) {
            painter.setPen(theme.textMuted);
            painter.drawText(QRectF(x - 20, 0, 40, kRulerHeight - 7), Qt::AlignHCenter | Qt::AlignVCenter,
                             QString::number(f));
        }
    }

    const double rowY = kRulerHeight + (height() - kRulerHeight) / 2.0;
    const auto diamond = [&](double frame, double radius, const QColor& fill) {
        const double x = xOf(frame);
        painter.setPen(QPen(theme.background, 1.0));
        painter.setBrush(fill);
        painter.drawPolygon(QPolygonF{{x, rowY - radius}, {x + radius, rowY}, {x, rowY + radius}, {x - radius, rowY}});
    };
    QColor dim = theme.textMuted;
    dim.setAlpha(110);
    for (const double f : others_)
        diamond(f, 3.5, dim);
    for (const double f : selected_)
        diamond(f, 6.0, theme.selection);

    const double x = xOf(current_);
    painter.setPen(QPen(theme.accent, 2.0));
    painter.drawLine(QPointF(x, 0), QPointF(x, height()));
    painter.setBrush(theme.accent);
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(QPolygonF{{x - 5, 0}, {x + 5, 0}, {x, 8}});
}

void TimelineBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton)
        emit frameRequested(frameAt(event->position().x()));
}

void TimelineBar::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton)
        emit frameRequested(frameAt(event->position().x()));
}

}  // namespace app
