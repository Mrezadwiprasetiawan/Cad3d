#pragma once

#include <QComboBox>
#include <QStringList>

namespace ui {

class ChoiceField : public QComboBox {
    Q_OBJECT

public:
    explicit ChoiceField(QWidget* parent = nullptr);

    void setChoices(const QStringList& choices);
    int index() const { return currentIndex(); }
    void setIndex(int index);

signals:
    void indexChanged(int index);

protected:
    void wheelEvent(QWheelEvent* event) override;
    bool event(QEvent* event) override;

private:
    void applyTheme();
};

}  // namespace ui
