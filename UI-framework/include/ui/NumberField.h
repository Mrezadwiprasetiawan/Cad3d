#pragma once

#include <QLineEdit>

namespace ui {

class NumberField : public QLineEdit {
    Q_OBJECT

public:
    enum class Kind { Float, Int };

    explicit NumberField(Kind kind = Kind::Float, QWidget* parent = nullptr);

    Kind kind() const { return kind_; }
    double minimum() const { return min_; }
    double maximum() const { return max_; }
    void setRange(double min, double max);

    double value() const { return value_; }
    void setValue(double value);

    static QString format(double value, Kind kind);

signals:
    void valueChanged(double value);

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    void updateValidator();
    bool parse(const QString& text, double* out) const;
    void onTextEdited(const QString& text);
    void commit();

    Kind kind_;
    double min_ = -1e9;
    double max_ = 1e9;
    double value_ = 0.0;
};

}  // namespace ui
