#pragma once

#include <ui/View.h>

#include <QElapsedTimer>
#include <QString>

#include <array>
#include <functional>
#include <map>
#include <vector>

#include <cad/animation.h>

class QCheckBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;
class QToolButton;

namespace ui {
class NumberField;
}

namespace app {

class GeometryView;
class TimelineBar;

// Panel mode Animasi: daftar bone, pose dan kunci bone terpilih, kontrol waktu. Data animasi tinggal di
// `GeometryView::document().animation`; semua perubahan lewat `GeometryView::setAnimation` (satu riwayat undo).
class AnimationView : public ui::View {
    Q_OBJECT

public:
    explicit AnimationView(GeometryView* source, QWidget* parent = nullptr);

    int selectedBone() const { return selected_; }
    void selectBone(int id);
    int selectedIndex() const;

    double currentFrame() const { return frame_; }
    void setFrame(double frame);
    bool isPlaying() const { return playing_; }
    void play();
    void pause();
    void togglePlay();

    // Tambah bone di bawah bone terpilih (asChild) atau sebagai akar. Mengembalikan id baru atau 0.
    int addBone(bool asChild);
    bool removeSelectedBone();
    bool addKey();
    bool removeKey();
    void jumpKey(int direction);

    const std::vector<cad::PoseBone>& pose() const { return pose_; }
    // Pemindahan istirahat -> pose per bone, sejajar dengan `pose()`.
    const std::vector<std::array<double, 16>>& deltas() const { return deltas_; }
    void setStatus(const QString& text, bool error);

signals:
    void poseChanged();

protected:
    bool event(QEvent* event) override;

private:
    const cad::Animation& animation() const;
    void edit(const std::function<void(cad::Animation&)>& change, const QString& coalesceKey);
    void refresh();
    void scheduleRebuild();
    void rebuild();
    void rebuildKeys();
    void addBoneCard(ui::View* parent, const cad::Bone& bone, int depth);
    void refreshPoseFields();
    void updateTimeline();
    void updatePose();
    void applyTheme();
    void retranslate();
    void tick();
    int roundedFrame() const;
    std::array<ui::NumberField*, 3> addTriple(ui::View* parent, const QString& label, const std::array<double, 3>& values,
                                              double min, double max, const std::function<void(int, double)>& onEdit,
                                              const QString& objectPrefix);

    GeometryView* source_;
    QLabel* caption_;
    QToolButton* firstButton_;
    QToolButton* prevKeyButton_;
    QToolButton* playButton_;
    QToolButton* nextKeyButton_;
    ui::NumberField* frameField_;
    ui::NumberField* framesField_;
    ui::NumberField* fpsField_;
    QCheckBox* loopCheck_;
    TimelineBar* timeline_;
    QToolButton* addRoot_;
    QToolButton* addChild_;
    QScrollArea* scroll_;
    ui::View* cards_ = nullptr;
    ui::View* keysBox_ = nullptr;
    QLabel* status_;
    bool statusError_ = false;
    QTimer* timer_;
    QElapsedTimer clock_;
    double playStart_ = 0.0;

    int selected_ = 0;
    double frame_ = 0.0;
    bool playing_ = false;
    bool selfEdit_ = false;
    bool rebuildPending_ = false;
    std::vector<cad::PoseBone> pose_;
    std::vector<std::array<double, 16>> deltas_;
    std::array<std::array<ui::NumberField*, 3>, 3> poseFields_{};
    QLabel* poseTitle_ = nullptr;
    std::map<int, QPushButton*> selectButtons_;
};

}  // namespace app
