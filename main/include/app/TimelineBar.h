#pragma once

#include <QWidget>

#include <vector>

namespace app {

// Penggaris frame dengan kepala putar dan penanda kunci; klik atau seret meminta frame baru.
class TimelineBar : public QWidget {
    Q_OBJECT

public:
    explicit TimelineBar(QWidget* parent = nullptr);

    void setFrames(int frames);
    int frames() const { return frames_; }
    void setCurrent(double frame);
    double current() const { return current_; }
    // `selected`: kunci bone terpilih (terang); `others`: kunci bone lain (redup).
    void setKeys(std::vector<double> selected, std::vector<double> others);

    int frameAt(double x) const;
    double xOf(double frame) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void frameRequested(int frame);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    int frames_ = 60;
    double current_ = 0.0;
    std::vector<double> selected_;
    std::vector<double> others_;
};

}  // namespace app
