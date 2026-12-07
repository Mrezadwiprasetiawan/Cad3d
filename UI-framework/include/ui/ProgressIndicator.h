#pragma once

#include <QString>
#include <QWidget>

class QVariantAnimation;

namespace ui {

class ProgressIndicator : public QWidget {
    Q_OBJECT
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(bool indeterminate READ isIndeterminate WRITE setIndeterminate)
    Q_PROPERTY(bool textVisible READ isTextVisible WRITE setTextVisible)
    Q_PROPERTY(QString text READ text WRITE setText)

public:
    enum class Style { Bar, Spinner };

    explicit ProgressIndicator(Style style = Style::Bar, QWidget* parent = nullptr);

    Style style() const { return style_; }
    double value() const { return target_; }
    bool isIndeterminate() const { return indeterminate_; }
    bool isTextVisible() const { return textVisible_; }
    QString text() const { return text_; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

public slots:
    void setStyle(Style style);
    void setValue(double value);
    void setIndeterminate(bool on);
    void setTextVisible(bool on);
    void setText(const QString& text);

signals:
    void valueChanged(double value);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void applyTheme();
    void applySizePolicy();
    void updateAnimations();
    QString displayText() const;
    void paintBar(QPainter& painter);
    void paintSpinner(QPainter& painter);

    Style style_;
    double target_ = 0.0;
    double shown_ = 0.0;
    double phase_ = 0.0;
    bool indeterminate_ = false;
    bool textVisible_ = false;
    QString text_;
    QVariantAnimation* spin_;
    QVariantAnimation* ease_;
};

}  // namespace ui
