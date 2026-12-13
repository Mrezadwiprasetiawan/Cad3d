#pragma once

#include <QSplitter>

namespace ui {

class Splitter : public QSplitter {
    Q_OBJECT

public:
    explicit Splitter(Qt::Orientation orientation = Qt::Horizontal, QWidget* parent = nullptr);

    void add(QWidget* widget, int stretch = 0);

    // Mengatur lebar awal panel menurut perbandingan bobot (mis. {1, 2}).
    void setRatio(const QList<int>& weights);

protected:
    QSplitterHandle* createHandle() override;
};

}  // namespace ui
