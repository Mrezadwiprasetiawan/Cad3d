#pragma once

#include <QList>
#include <QString>
#include <QWidget>

namespace ui {

// Baris tab mode: tepat satu tab aktif (terfokus) pada satu waktu; klik tab memilihnya.
class ModeTabBar : public QWidget {
    Q_OBJECT

public:
    explicit ModeTabBar(QWidget* parent = nullptr);

    int addTab(const QString& label);
    void setTabLabel(int tab, const QString& label);
    int tabCount() const { return labels_.size(); }
    QString tabLabel(int tab) const;

    int current() const { return current_; }
    // Mengganti tab aktif tanpa memancarkan sinyal.
    void setCurrent(int tab);

    QRect tabRect(int tab) const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void currentChanged(int tab);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    int tabAt(const QPoint& position) const;
    int tabWidth(int tab) const;

    QList<QString> labels_;
    int current_ = 0;
    int hover_ = -1;
};

}  // namespace ui
