#pragma once

#include <QOpenGLBuffer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPointF>
#include <QVector3D>

#include <memory>
#include <vector>

#include <app/Camera.h>
#include <cad/geometry_api.h>

namespace app {

struct ViewportOptions {
    bool axisIndicator = true;
    bool cameraScale = false;
    bool xray = false;
    bool vertices = false;
    bool edges = false;

    bool operator==(const ViewportOptions&) const = default;
};

class Viewport : public QOpenGLWidget {
    Q_OBJECT

public:
    explicit Viewport(QWidget* parent = nullptr);
    ~Viewport() override;

    void setScene(const cad::Scene& scene);
    void frameScene();

    void setHighlightFocus(int block, int modifier);
    void setPickMode(bool on);
    bool pickMode() const { return pickMode_; }
    const QMatrix4x4& viewProjection() const { return viewProjection_; }

    void setOptions(const ViewportOptions& options);
    const ViewportOptions& options() const { return options_; }

    Camera& camera() { return camera_; }
    const Camera& camera() const { return camera_; }

signals:
    void cameraChanged();
    void clicked(const QPointF& position);

protected:
    bool event(QEvent* event) override;
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct GpuPart;
    class Overlay;

    void uploadScene();
    void releaseParts();
    void drawGrid(const QMatrix4x4& view, const QMatrix4x4& projection);
    float aspect() const;
    void paintOverlay(QPainter& painter);
    void drawAxisIndicator(QPainter& painter);
    void drawCameraScale(QPainter& painter);
    void drawSelections(QPainter& painter);

    ViewportOptions options_;
    Overlay* overlay_ = nullptr;
    Camera camera_;
    cad::Scene scene_;
    QVector3D boundsMin_;
    QVector3D boundsMax_;
    bool hasBounds_ = false;
    bool sceneDirty_ = false;
    bool framePending_ = false;
    bool framed_ = false;
    bool glFailed_ = false;
    QPointF lastPos_;
    QPointF pressPos_;
    bool dragged_ = false;
    bool pickMode_ = false;
    int focusBlock_ = -1;
    int focusModifier_ = -1;
    QMatrix4x4 viewProjection_;

    QOpenGLFunctions_3_3_Core gl_;
    QOpenGLShaderProgram meshProgram_;
    QOpenGLShaderProgram lineProgram_;
    QOpenGLShaderProgram edgeProgram_;
    QOpenGLShaderProgram pointProgram_;
    std::vector<std::unique_ptr<GpuPart>> parts_;

    QOpenGLShaderProgram gridProgram_;
    std::unique_ptr<QOpenGLVertexArrayObject> emptyVao_;
    std::unique_ptr<QOpenGLVertexArrayObject> axisVao_;
    QOpenGLBuffer axisBuffer_{QOpenGLBuffer::VertexBuffer};
};

}  // namespace app
