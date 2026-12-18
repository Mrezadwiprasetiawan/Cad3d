#pragma once

#include <QOpenGLBuffer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPointF>
#include <QPolygonF>
#include <QVector3D>

#include <array>
#include <map>
#include <memory>
#include <vector>

#include <app/Camera.h>
#include <cad/geometry_api.h>
#include <cad/stage.h>

class QToolButton;

namespace app {

struct ViewportOptions {
    bool axisIndicator = true;
    bool cameraScale = false;
    bool xray = false;
    bool vertices = false;
    bool edges = false;
    bool origin = false;
    bool throughCamera = false;

    bool operator==(const ViewportOptions&) const = default;
};

class Viewport : public QOpenGLWidget {
    Q_OBJECT

public:
    enum class AreaTool { Click, Box, Lasso };
    enum class Navigation { Orbit, Pan, Zoom };

    explicit Viewport(QWidget* parent = nullptr);
    ~Viewport() override;

    void setScene(const cad::Scene& scene);
    void frameScene();

    void setHighlightFocus(int block, int modifier);
    // Bone yang digambar di atas scene (kosong = tidak ada); `selected` adalah indeks di `bones` atau -1.
    void setPose(std::vector<cad::PoseBone> bones, int selected);
    // Pemindahan pose per id bone (matriks column-major, istirahat -> pose) untuk part yang terikat bone.
    void setBoneTransforms(std::map<int, std::array<double, 16>> transforms);
    // Kamera dan cahaya scene: dipakai untuk shading ("Cahaya scene"), gizmo, dan tampilan lewat kamera aktif.
    void setStage(cad::StagePose pose, int activeCamera, int selectedObject, bool gizmos);
    // True bila opsi "Lewat kamera" menyala dan kamera aktif ada; orbit/pan/zoom dimatikan saat itu.
    bool viewingThroughCamera() const;
    // Persegi bingkai render (piksel widget) saat melihat lewat kamera.
    QRectF cameraFrame() const;
    const cad::Scene& scene() const { return scene_; }
    void setPickMode(bool on);
    bool pickMode() const { return pickMode_; }
    // Penyuntingan weight: titik tiap vertex part `part` berwarna menurut `weights` (per vertex, <0 = tidak digambar) dan
    // vertex `selected` diberi cincin.
    void setWeightOverlay(int part, std::vector<float> weights, std::vector<int> selected);
    void clearWeightOverlay() { setWeightOverlay(-1, {}, {}); }
    // Pencahayaan: true = pakai cahaya scene (ambient + cahaya kamera/lampu scene), false = cahaya editor.
    void setSceneLighting(bool on);
    bool sceneLighting() const { return sceneLighting_; }
    void setAreaTool(AreaTool tool);
    AreaTool areaTool() const { return areaTool_; }
    const QMatrix4x4& viewProjection() const { return viewProjection_; }
    QMatrix4x4 currentView() const;
    QMatrix4x4 currentProjection() const;

    void setOptions(const ViewportOptions& options);
    const ViewportOptions& options() const { return options_; }

    Camera& camera() { return camera_; }
    const Camera& camera() const { return camera_; }

signals:
    void cameraChanged();
    void clicked(const QPointF& position);
    // Seret area di mode pilih (Kotak/Lasso): `region` dalam piksel widget, `subtract` bila Ctrl ditekan.
    void areaSelected(const QPolygonF& region, bool subtract);
    // Saat melihat lewat kamera: gerakan mouse/roda menggerakkan kamera scene (dx, dy dalam piksel; Zoom: dx = langkah roda).
    void cameraViewNavigated(app::Viewport::Navigation kind, double dx, double dy);
    // Seret gizmo objek scene: `delta` dalam satuan dunia.
    void stageObjectDragged(int id, const QVector3D& delta);
    void exitCameraViewRequested();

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
    void drawGrid(const QMatrix4x4& view, const QMatrix4x4& projection, const QVector3D& eye, float distance);
    void setLightUniforms(const QMatrix4x4& view);
    const cad::CameraPose* activeCameraPose() const;
    void drawStageGizmos(QPainter& painter);
    void drawLightGizmos(const QMatrix4x4& view, const QMatrix4x4& projection);
    void drawCameraFrame(QPainter& painter);
    float aspect() const;
    void paintOverlay(QPainter& painter);
    void drawAxisIndicator(QPainter& painter);
    void drawCameraScale(QPainter& painter);
    void drawSelections(QPainter& painter);
    void drawOrigins(QPainter& painter);
    void drawBones(QPainter& painter);
    void applyBoneTransforms();
    void drawAreaSelection(QPainter& painter);
    void drawWeights(QPainter& painter);
    void updateBars();
    void retranslate();
    QPolygonF areaRegion() const;
    int stageObjectAt(const QPointF& pixel) const;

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
    AreaTool areaTool_ = AreaTool::Click;
    bool sceneLighting_ = false;
    bool selecting_ = false;
    int weightPart_ = -1;
    std::vector<float> weightValues_;
    std::vector<int> weightSelected_;
    std::vector<QPointF> areaPoints_;
    int dragObject_ = 0;
    QWidget* toolBar_ = nullptr;
    QToolButton* toolButtons_[3] = {nullptr, nullptr, nullptr};
    QToolButton* exitCamera_ = nullptr;
    int focusBlock_ = -1;
    int focusModifier_ = -1;
    QMatrix4x4 viewProjection_;
    cad::StagePose stage_;
    int activeCamera_ = 0;
    int selectedObject_ = 0;
    bool gizmos_ = false;
    std::vector<cad::PoseBone> bones_;
    int selectedBone_ = -1;
    std::map<int, QMatrix4x4> boneDeltas_;
    std::vector<std::array<float, 16>> restTransforms_;

    QOpenGLFunctions_3_3_Core gl_;
    QOpenGLShaderProgram meshProgram_;
    QOpenGLShaderProgram lineProgram_;
    QOpenGLShaderProgram edgeProgram_;
    QOpenGLShaderProgram pointProgram_;
    QOpenGLShaderProgram billboardProgram_;
    std::vector<std::unique_ptr<GpuPart>> parts_;

    QOpenGLShaderProgram gridProgram_;
    std::unique_ptr<QOpenGLVertexArrayObject> emptyVao_;
    std::unique_ptr<QOpenGLVertexArrayObject> axisVao_;
    QOpenGLBuffer axisBuffer_{QOpenGLBuffer::VertexBuffer};
    std::unique_ptr<QOpenGLVertexArrayObject> gizmoVao_;
    QOpenGLBuffer gizmoBuffer_{QOpenGLBuffer::VertexBuffer};
};

}  // namespace app
