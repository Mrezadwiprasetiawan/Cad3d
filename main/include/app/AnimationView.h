#pragma once

#include <ui/View.h>

#include <QElapsedTimer>
#include <QString>

#include <array>
#include <functional>
#include <map>
#include <set>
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
    void showStatus(const QString& text, bool error) { setStatus(text, error); }
    void selectBone(int id);
    int selectedIndex() const;

    double currentFrame() const { return frame_; }
    void setFrame(double frame);
    double frame() const { return frame_; }
    bool isPlaying() const { return playing_; }
    void play();
    void pause();
    void togglePlay();

    // Tambah armature baru (dengan satu bone akar yang terpilih). Mengembalikan id armature atau 0.
    int addArmature();
    bool removeArmature(int id);
    // Tambah bone di bawah bone terpilih (asChild) atau sebagai akar armature bone terpilih (atau armature pertama).
    // Mengembalikan id baru atau 0.
    int addBone(bool asChild);
    bool removeSelectedBone();
    bool addKey();
    bool removeKey();
    void jumpKey(int direction);

    // Pengikatan block (indeks preorder) ke bone (kaku) atau armature (skin); 0 melepas.
    bool bindRigid(int order, int bone);
    bool bindSkin(int order, int armature);

    // Penyuntingan weight vertex: block skin yang sedang disunting (indeks preorder, -1 = tidak ada) dan seleksi vertex.
    int weightBlock() const { return weightBlock_; }
    void setWeightBlock(int order);
    const std::set<int>& weightSelection() const { return weightSelection_; }
    void toggleWeightVertex(int vertex);
    void applyWeightSelection(const std::vector<int>& vertices, bool subtract);
    void clearWeightSelection();
    bool showWeights() const { return showWeights_; }
    void setWeightInfo(const QString& text);

    const std::vector<cad::PoseBone>& pose() const { return pose_; }
    // Pemindahan istirahat -> pose per bone, sejajar dengan `pose()`.
    const std::vector<std::array<double, 16>>& deltas() const { return deltas_; }
    void setStatus(const QString& text, bool error);

signals:
    void poseChanged();
    // Block/seleksi/bone terpilih/opsi tampilan penyuntingan weight berubah.
    void weightViewChanged();
    void weightAssignRequested(int order, const std::vector<int>& vertices, int bone, double weight);
    void weightResetRequested(int order, const std::vector<int>& vertices);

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
    void addArmatureCard(ui::View* parent, const cad::Armature& armature);
    void addBindingSection(ui::View* parent);
    void addWeightSection(ui::View* parent);
    void updateWeightLabels();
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
    QToolButton* addArmature_;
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
    int weightBlock_ = -1;
    std::set<int> weightSelection_;
    double weightValue_ = 1.0;
    bool showWeights_ = true;
    QLabel* weightCount_ = nullptr;
    QLabel* weightInfo_ = nullptr;
    QString weightInfoText_;
    QToolButton* weightSet_ = nullptr;
    QToolButton* weightReset_ = nullptr;
};

}  // namespace app
