#include <app/DebugBar.h>

#include <app/Language.h>

#include <QCheckBox>

namespace app {

DebugBar::DebugBar(const ViewportOptions& initial, QWidget* parent)
    : ui::View(Orientation::Horizontal, parent) {
    setPadding(0);

    axis_ = emplace<QCheckBox>(QString());
    axis_->setObjectName(QStringLiteral("axis"));
    scale_ = emplace<QCheckBox>(QString());
    scale_->setObjectName(QStringLiteral("scale"));
    xray_ = emplace<QCheckBox>(QString());
    xray_->setObjectName(QStringLiteral("xray"));
    addStretch();

    axis_->setChecked(initial.axisIndicator);
    scale_->setChecked(initial.cameraScale);
    xray_->setChecked(initial.xray);

    retranslate();
    connect(&Language::instance(), &Language::changed, this, &DebugBar::retranslate);

    for (QCheckBox* box : {axis_, scale_, xray_})
        connect(box, &QCheckBox::toggled, this, [this] { emit optionsChanged(options()); });
}

void DebugBar::retranslate() {
    axis_->setText(translate("debug.axis"));
    scale_->setText(translate("debug.scale"));
    xray_->setText(translate("debug.xray"));
}

ViewportOptions DebugBar::options() const {
    ViewportOptions options;
    options.axisIndicator = axis_->isChecked();
    options.cameraScale = scale_->isChecked();
    options.xray = xray_->isChecked();
    return options;
}

}  // namespace app
