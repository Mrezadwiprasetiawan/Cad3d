#pragma once

#include <ui/View.h>

#include <QString>

#include <array>
#include <functional>

#include <cad/stage.h>

class QLabel;
class QScrollArea;
class QToolButton;

namespace ui {
class NumberField;
}

namespace app {

class GeometryView;

// Panel mode Scene: daftar kamera dan cahaya, nilai objek terpilih, cahaya sekitar. Data tinggal di
// `GeometryView::document().stage`; semua perubahan lewat `GeometryView::setStage` (satu riwayat undo).
class SceneView : public ui::View {
    Q_OBJECT

public:
    explicit SceneView(GeometryView* source, QWidget* parent = nullptr);

    // Id objek terpilih (kamera atau cahaya), 0 = tidak ada.
    int selectedId() const { return selected_; }
    void selectObject(int id);

    int addCamera();
    int addLight(cad::LightType type);
    bool removeSelected();
    // Menjadikan kamera aktif dan meminta tampilan lewat kamera itu.
    void viewThrough(int cameraId);

    void setStatus(const QString& text, bool error);

signals:
    void selectionChanged();
    void viewRequested(int cameraId);

protected:
    bool event(QEvent* event) override;

private:
    const cad::Stage& stage() const;
    void edit(const std::function<void(cad::Stage&)>& change, const QString& coalesceKey);
    void refresh();
    void scheduleRebuild();
    void rebuild();
    void retranslate();
    void applyTheme();
    void addObjectCard(ui::View* parent, int id, bool camera);
    void addCameraFields(ui::View* body, const cad::CameraObject& camera);
    void addLightFields(ui::View* body, const cad::Light& light);
    void addPlacement(ui::View* body, int id, bool aim, const std::array<double, 3>& position,
                      const std::array<double, 3>& rotation, const std::array<double, 3>& target, int bone,
                      bool camera);
    ui::NumberField* addNumber(ui::View* parent, const QString& label, double value, double min, double max, bool integer,
                               const std::function<void(double)>& onEdit, const QString& objectName);
    void addTriple(ui::View* parent, const QString& label, const std::array<double, 3>& values, double min, double max,
                   const std::function<void(int, double)>& onEdit, const QString& objectPrefix);
    QString objectLabel(int id, bool camera) const;

    GeometryView* source_;
    QLabel* caption_;
    QToolButton* addCamera_;
    QToolButton* addLight_;
    QScrollArea* scroll_;
    QLabel* status_;
    bool statusError_ = false;
    int selected_ = 0;
    bool selfEdit_ = false;
    bool rebuildPending_ = false;
};

}  // namespace app
