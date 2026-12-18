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
    vertices_ = emplace<QCheckBox>(QString());
    vertices_->setObjectName(QStringLiteral("vertices"));
    edges_ = emplace<QCheckBox>(QString());
    edges_->setObjectName(QStringLiteral("edges"));
    origin_ = emplace<QCheckBox>(QString());
    origin_->setObjectName(QStringLiteral("origin"));
    throughCamera_ = emplace<QCheckBox>(QString());
    throughCamera_->setObjectName(QStringLiteral("throughCamera"));
    addStretch();

    axis_->setChecked(initial.axisIndicator);
    scale_->setChecked(initial.cameraScale);
    xray_->setChecked(initial.xray);
    vertices_->setChecked(initial.vertices);
    edges_->setChecked(initial.edges);
    origin_->setChecked(initial.origin);
    throughCamera_->setChecked(initial.throughCamera);

    retranslate();
    connect(&Language::instance(), &Language::changed, this, &DebugBar::retranslate);

    for (QCheckBox* box : {axis_, scale_, xray_, vertices_, edges_, origin_, throughCamera_})
        connect(box, &QCheckBox::toggled, this, [this] { emit optionsChanged(options()); });
}

void DebugBar::retranslate() {
    axis_->setText(translate("debug.axis"));
    scale_->setText(translate("debug.scale"));
    xray_->setText(translate("debug.xray"));
    vertices_->setText(translate("debug.vertices"));
    edges_->setText(translate("debug.edges"));
    origin_->setText(translate("debug.origin"));
    throughCamera_->setText(translate("debug.throughCamera"));
}

void DebugBar::setThroughCamera(bool on) {
    throughCamera_->setChecked(on);
}

ViewportOptions DebugBar::options() const {
    ViewportOptions options;
    options.axisIndicator = axis_->isChecked();
    options.cameraScale = scale_->isChecked();
    options.xray = xray_->isChecked();
    options.vertices = vertices_->isChecked();
    options.edges = edges_->isChecked();
    options.origin = origin_->isChecked();
    options.throughCamera = throughCamera_->isChecked();
    return options;
}

}  // namespace app
