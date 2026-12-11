#include <ui/FontStyle.h>

#include <QApplication>
#include <QFont>
#include <QVariant>
#include <QWidget>

namespace ui {

namespace {

constexpr const char* kScale = "uiFontScale";
constexpr const char* kBold = "uiFontBold";
constexpr const char* kItalic = "uiFontItalic";
constexpr const char* kSpacing = "uiFontSpacing";

void update(QWidget* widget, const FontStyle& style) {
    QFont font = QApplication::font();
    if (font.pointSizeF() > 0.0)
        font.setPointSizeF(font.pointSizeF() * style.scale);
    else if (font.pixelSize() > 0)
        font.setPixelSize(qMax(1, qRound(font.pixelSize() * style.scale)));
    font.setBold(style.bold);
    font.setItalic(style.italic);
    if (style.letterSpacing != 100)
        font.setLetterSpacing(QFont::PercentageSpacing, style.letterSpacing);
    widget->setFont(font);
}

}  // namespace

void applyFontStyle(QWidget* widget, const FontStyle& style) {
    widget->setProperty(kScale, style.scale);
    widget->setProperty(kBold, style.bold);
    widget->setProperty(kItalic, style.italic);
    widget->setProperty(kSpacing, style.letterSpacing);
    update(widget, style);
}

void refreshFontStyles() {
    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget* widget : widgets) {
        const QVariant scale = widget->property(kScale);
        if (!scale.isValid())
            continue;
        FontStyle style;
        style.scale = scale.toDouble();
        style.bold = widget->property(kBold).toBool();
        style.italic = widget->property(kItalic).toBool();
        style.letterSpacing = widget->property(kSpacing).toInt();
        update(widget, style);
    }
}

}  // namespace ui
