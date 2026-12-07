#include <app/CodeView.h>

#include <ui/Theme.h>

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QLabel>
#include <QPlainTextEdit>

namespace app {

CodeView::CodeView(QWidget* parent) : ui::View(Orientation::Vertical, parent) {
    setPadding(0);

    caption_ = emplace<QLabel>(QStringLiteral("Kode"));

    editor_ = new QPlainTextEdit;
    editor_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    editor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    editor_->setTabStopDistance(4 * QFontMetricsF(editor_->font()).horizontalAdvance(QLatin1Char(' ')));
    editor_->setPlaceholderText(QStringLiteral("Tulis kode di sini"));
    add(editor_, 1);

    status_ = emplace<QLabel>();
    status_->setWordWrap(true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    connect(editor_, &QPlainTextEdit::textChanged, this, &CodeView::textChanged);
    applyTheme();
}

QString CodeView::text() const {
    return editor_->toPlainText();
}

void CodeView::setText(const QString& text) {
    editor_->setPlainText(text);
}

void CodeView::setStatus(const QString& text, bool error) {
    statusError_ = error;
    status_->setText(text);
    applyTheme();
}

bool CodeView::event(QEvent* event) {
    if (event->type() == ui::Theme::changedEventType())
        applyTheme();
    return ui::View::event(event);
}

void CodeView::applyTheme() {
    const ui::Theme& theme = ui::Theme::current();

    QPalette palette = caption_->palette();
    palette.setColor(QPalette::WindowText, theme.textMuted);
    caption_->setPalette(palette);

    palette.setColor(QPalette::WindowText, statusError_ ? theme.danger : theme.textMuted);
    status_->setPalette(palette);
}

}  // namespace app
