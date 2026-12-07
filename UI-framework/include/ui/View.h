#pragma once

#include <QEvent>
#include <QWidget>

#include <optional>
#include <type_traits>
#include <utility>

class QBoxLayout;

namespace ui {

class BusyOverlay;
class ProgressIndicator;

class View : public QWidget {
    Q_OBJECT
    Q_PROPERTY(bool busy READ isBusy WRITE setBusy)

public:
    enum class Orientation { Vertical, Horizontal };

    explicit View(Orientation orientation = Orientation::Vertical, QWidget* parent = nullptr);

    Orientation orientation() const;
    void setOrientation(Orientation orientation);

    void setPadding(int pixels);
    void setSpacing(int pixels);

    void add(QWidget* widget, int stretch = 0);
    void addStretch(int stretch = 1);
    void addSpacing(int pixels);
    void clear();

    template <class W, class... Args>
    W* emplace(Args&&... args) {
        static_assert(std::is_base_of_v<QWidget, W>, "W must derive from QWidget");
        auto* widget = new W(std::forward<Args>(args)...);
        add(widget);
        return widget;
    }

    bool isBusy() const { return busy_; }
    ProgressIndicator* busyIndicator() const;

public slots:
    void setBusy(bool busy);

protected:
    bool event(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void applyMetrics();

    QWidget* content_;
    QBoxLayout* layout_;
    BusyOverlay* overlay_ = nullptr;
    std::optional<int> padding_;
    std::optional<int> spacing_;
    bool busy_ = false;
};

}  // namespace ui
