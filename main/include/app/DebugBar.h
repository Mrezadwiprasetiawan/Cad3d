#pragma once

#include <app/Viewport.h>

#include <ui/View.h>

class QCheckBox;

namespace app {

class DebugBar : public ui::View {
    Q_OBJECT

public:
    explicit DebugBar(const ViewportOptions& initial = {}, QWidget* parent = nullptr);

    ViewportOptions options() const;
    void setThroughCamera(bool on);

signals:
    void optionsChanged(const app::ViewportOptions& options);

private:
    void retranslate();

    QCheckBox* axis_;
    QCheckBox* scale_;
    QCheckBox* xray_;
    QCheckBox* vertices_;
    QCheckBox* edges_;
    QCheckBox* origin_;
    QCheckBox* throughCamera_;
};

}  // namespace app
