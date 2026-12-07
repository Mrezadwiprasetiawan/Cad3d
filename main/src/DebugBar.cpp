#include <app/DebugBar.h>

#include <QCheckBox>

namespace app {

DebugBar::DebugBar(const ViewportOptions& initial, QWidget* parent)
    : ui::View(Orientation::Horizontal, parent) {
    setPadding(0);

    axis_ = emplace<QCheckBox>(QStringLiteral("Indikator sumbu"));
    axis_->setObjectName(QStringLiteral("axis"));
    scale_ = emplace<QCheckBox>(QStringLiteral("Skala kamera"));
    scale_->setObjectName(QStringLiteral("scale"));
    xray_ = emplace<QCheckBox>(QStringLiteral("X-ray"));
    xray_->setObjectName(QStringLiteral("xray"));
    addStretch();

    axis_->setChecked(initial.axisIndicator);
    scale_->setChecked(initial.cameraScale);
    xray_->setChecked(initial.xray);

    for (QCheckBox* box : {axis_, scale_, xray_})
        connect(box, &QCheckBox::toggled, this, [this] { emit optionsChanged(options()); });
}

ViewportOptions DebugBar::options() const {
    ViewportOptions options;
    options.axisIndicator = axis_->isChecked();
    options.cameraScale = scale_->isChecked();
    options.xray = xray_->isChecked();
    return options;
}

}  // namespace app
