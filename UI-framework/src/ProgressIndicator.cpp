#include <ui/ProgressIndicator.h>
#include <ui/Theme.h>

#include <QEasingCurve>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ui {

ProgressIndicator::ProgressIndicator(Style style, QWidget* parent)
    : QWidget(parent),
      style_(style),
      spin_(new QVariantAnimation(this)),
      ease_(new QVariantAnimation(this)) {
    spin_->setStartValue(0.0);
    spin_->setEndValue(1.0);
    spin_->setLoopCount(-1);
    spin_->setEasingCurve(QEasingCurve::Linear);
    connect(spin_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        phase_ = v.toDouble();
        update();
    });

    ease_->setEasingCurve(QEasingCurve::OutCubic);
    connect(ease_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        shown_ = v.toDouble();
        update();
    });

    applyTheme();
    applySizePolicy();
}

void ProgressIndicator::setStyle(Style style) {
    if (style_ == style)
        return;
    style_ = style;
    applySizePolicy();
    updateGeometry();
    update();
}

void ProgressIndicator::setValue(double value) {
    value = std::clamp(value, 0.0, 1.0);
    if (std::abs(value - target_) < 1e-9)
        return;
    target_ = value;
    ease_->stop();
    if (isVisible() && !indeterminate_) {
        ease_->setStartValue(shown_);
        ease_->setEndValue(target_);
        ease_->start();
    } else {
        shown_ = target_;
        update();
    }
    emit valueChanged(target_);
}

void ProgressIndicator::setIndeterminate(bool on) {
    if (indeterminate_ == on)
        return;
    indeterminate_ = on;
    if (!on) {
        ease_->stop();
        shown_ = target_;
    }
    updateAnimations();
    updateGeometry();
    update();
}

void ProgressIndicator::setTextVisible(bool on) {
    if (textVisible_ == on)
        return;
    textVisible_ = on;
    updateGeometry();
    update();
}

void ProgressIndicator::setText(const QString& text) {
    if (text_ == text)
        return;
    text_ = text;
    update();
}

QSize ProgressIndicator::sizeHint() const {
    const Theme& t = Theme::current();
    if (style_ == Style::Spinner)
        return {t.spinnerSize, t.spinnerSize};
    const int height = textVisible_ ? std::max(t.progressBarHeight, fontMetrics().height())
                                    : t.progressBarHeight;
    return {200, height};
}

QSize ProgressIndicator::minimumSizeHint() const {
    const QSize hint = sizeHint();
    return style_ == Style::Spinner ? hint : QSize(40, hint.height());
}

bool ProgressIndicator::event(QEvent* event) {
    if (event->type() == Theme::changedEventType()) {
        applyTheme();
        updateGeometry();
        update();
    }
    return QWidget::event(event);
}

void ProgressIndicator::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    updateAnimations();
}

void ProgressIndicator::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    ease_->stop();
    shown_ = target_;
    updateAnimations();
}

void ProgressIndicator::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (style_ == Style::Bar)
        paintBar(painter);
    else
        paintSpinner(painter);
}

void ProgressIndicator::applyTheme() {
    const Theme& t = Theme::current();
    spin_->setDuration(t.spinMs);
    ease_->setDuration(t.animationMs);
}

void ProgressIndicator::applySizePolicy() {
    if (style_ == Style::Bar)
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    else
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void ProgressIndicator::updateAnimations() {
    const bool spin = indeterminate_ && isVisible();
    if (spin && spin_->state() != QAbstractAnimation::Running)
        spin_->start();
    else if (!spin && spin_->state() == QAbstractAnimation::Running)
        spin_->stop();
}

QString ProgressIndicator::displayText() const {
    if (!text_.isEmpty())
        return text_;
    if (indeterminate_)
        return {};
    return QString::number(qRound(shown_ * 100.0)) + QLatin1Char('%');
}

void ProgressIndicator::paintBar(QPainter& painter) {
    const Theme& t = Theme::current();
    QRectF area = rect();

    const QString label = textVisible_ ? displayText() : QString();
    if (!label.isEmpty()) {
        const QFontMetrics fm = fontMetrics();
        const int textWidth = std::max(fm.horizontalAdvance(label),
                                       fm.horizontalAdvance(QStringLiteral("100%")));
        const QRectF textRect(area.right() - textWidth, area.top(), textWidth, area.height());
        painter.setPen(t.textMuted);
        painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, label);
        area.setRight(textRect.left() - t.spacing);
    }

    const qreal h = t.progressBarHeight;
    const qreal r = h / 2.0;
    const QRectF track(area.left(), area.center().y() - r, area.width(), h);

    painter.setPen(Qt::NoPen);
    painter.setBrush(t.surfaceAlt);
    painter.drawRoundedRect(track, r, r);

    QPainterPath clip;
    clip.addRoundedRect(track, r, r);
    painter.setClipPath(clip);
    painter.setBrush(t.accent);

    if (indeterminate_) {
        static const QEasingCurve curve(QEasingCurve::InOutSine);
        const qreal segment = track.width() * 0.35;
        const qreal travel = track.width() + segment;
        const qreal x = track.left() - segment + travel * curve.valueForProgress(phase_);
        painter.drawRoundedRect(QRectF(x, track.top(), segment, h), r, r);
    } else if (shown_ > 0.0) {
        painter.drawRoundedRect(QRectF(track.left(), track.top(), track.width() * shown_, h), r, r);
    }
}

void ProgressIndicator::paintSpinner(QPainter& painter) {
    const Theme& t = Theme::current();
    const qreal stroke = t.spinnerStroke;
    const qreal side = std::min(width(), height());
    QRectF box((width() - side) / 2.0, (height() - side) / 2.0, side, side);
    box.adjust(stroke / 2.0, stroke / 2.0, -stroke / 2.0, -stroke / 2.0);

    QPen pen(t.surfaceAlt, stroke, Qt::SolidLine, Qt::RoundCap);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(pen);
    painter.drawEllipse(box);

    pen.setColor(t.accent);
    painter.setPen(pen);
    if (indeterminate_) {
        constexpr double twoPi = 2.0 * std::numbers::pi;
        const double rotation = phase_ * 360.0;
        const double sweep = 40.0 + 200.0 * (0.5 - 0.5 * std::cos(phase_ * twoPi));
        painter.drawArc(box, static_cast<int>((90.0 - rotation) * 16.0),
                        static_cast<int>(-sweep * 16.0));
    } else if (shown_ > 0.0) {
        painter.drawArc(box, 90 * 16, static_cast<int>(-shown_ * 360.0 * 16.0));
    }

    const QString label = textVisible_ ? displayText() : QString();
    if (!label.isEmpty()) {
        painter.setPen(t.textMuted);
        painter.drawText(box, Qt::AlignCenter, label);
    }
}

}  // namespace ui
