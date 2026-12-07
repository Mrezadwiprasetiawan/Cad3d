#include <ui/NumberField.h>

#include <QKeyEvent>
#include <QRegularExpression>
#include <QRegularExpressionValidator>

#include <algorithm>
#include <cmath>

namespace ui {

NumberField::NumberField(Kind kind, QWidget* parent) : QLineEdit(parent), kind_(kind) {
    setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    updateValidator();
    setText(format(value_, kind_));

    connect(this, &QLineEdit::textEdited, this, &NumberField::onTextEdited);
    connect(this, &QLineEdit::editingFinished, this, &NumberField::commit);
}

QString NumberField::format(double value, Kind kind) {
    if (kind == Kind::Int)
        return QString::number(static_cast<long long>(std::llround(value)));

    QString text = QString::number(value, 'f', 9);
    if (text.contains(QLatin1Char('.'))) {
        while (text.endsWith(QLatin1Char('0')))
            text.chop(1);
        if (text.endsWith(QLatin1Char('.')))
            text.chop(1);
    }
    if (text == QLatin1String("-0"))
        text = QStringLiteral("0");
    return text;
}

void NumberField::setRange(double min, double max) {
    min_ = min;
    max_ = max;
    updateValidator();
    setValue(value_);
}

void NumberField::setValue(double value) {
    value_ = std::clamp(value, min_, max_);
    if (kind_ == Kind::Int)
        value_ = std::round(value_);
    setText(format(value_, kind_));
}

void NumberField::updateValidator() {
    const bool negative = min_ < 0.0;
    QString pattern;
    if (kind_ == Kind::Int)
        pattern = negative ? QStringLiteral("-?\\d*") : QStringLiteral("\\d*");
    else
        pattern = negative ? QStringLiteral("-?\\d*\\.?\\d*") : QStringLiteral("\\d*\\.?\\d*");
    setValidator(new QRegularExpressionValidator(QRegularExpression(pattern), this));
}

bool NumberField::parse(const QString& text, double* out) const {
    bool ok = false;
    const double parsed = text.toDouble(&ok);
    if (!ok || !std::isfinite(parsed))
        return false;
    *out = kind_ == Kind::Int ? std::round(parsed) : parsed;
    return true;
}

void NumberField::keyPressEvent(QKeyEvent* event) {
    if (kind_ == Kind::Float && event->text() == QLatin1String(",")) {
        QKeyEvent mapped(event->type(), Qt::Key_Period, event->modifiers(), QStringLiteral("."));
        QLineEdit::keyPressEvent(&mapped);
        return;
    }
    QLineEdit::keyPressEvent(event);
}

void NumberField::onTextEdited(const QString& text) {
    double parsed = 0.0;
    if (!parse(text, &parsed) || parsed < min_ || parsed > max_)
        return;
    if (parsed == value_)
        return;
    value_ = parsed;
    emit valueChanged(value_);
}

void NumberField::commit() {
    double parsed = 0.0;
    if (!parse(text(), &parsed)) {
        setText(format(value_, kind_));
        return;
    }
    parsed = std::clamp(parsed, min_, max_);
    setText(format(parsed, kind_));
    if (parsed != value_) {
        value_ = parsed;
        emit valueChanged(value_);
    }
}

}  // namespace ui
