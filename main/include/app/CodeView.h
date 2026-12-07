#pragma once

#include <QString>

#include <ui/View.h>

class QLabel;
class QPlainTextEdit;

namespace app {

class CodeView : public ui::View {
    Q_OBJECT

public:
    explicit CodeView(QWidget* parent = nullptr);

    QString text() const;
    void setText(const QString& text);
    QPlainTextEdit* editor() const { return editor_; }

    void setStatus(const QString& text, bool error);

signals:
    void textChanged();

protected:
    bool event(QEvent* event) override;

private:
    void applyTheme();

    QLabel* caption_;
    QPlainTextEdit* editor_;
    QLabel* status_;
    bool statusError_ = false;
};

}  // namespace app
