#pragma once

#include <ui/Session.h>

#include <cad/geometry_api.h>
#include <cad/skin.h>

#include <QPointF>
#include <QPolygonF>
#include <QVector3D>
#include <QString>

#include <functional>

class QStackedWidget;

namespace ui {
class ModeTabBar;
class TabMenuBar;
}

namespace app {

class AnimationView;
class DebugBar;
class Evaluator;
class ProjectController;
class SceneView;
class GeometryView;
class Viewport;

class MainSession : public ui::Session {
    Q_OBJECT

public:
    enum class FileChoice { Open, Save, ImportObj, ExportObj };
    enum class Decision { Save, Discard, Cancel };
    using FileChooser = std::function<QString(FileChoice, const QString& suggestion)>;
    using Confirmer = std::function<Decision(const QString& name)>;
    using Namer = std::function<QString(const QString& suggestion)>;

    explicit MainSession(QObject* parent = nullptr);

    ui::TabMenuBar* tabs() const { return tabs_; }
    GeometryView* geometryView() const { return geometry_; }
    DebugBar* debugBar() const { return debugBar_; }
    Viewport* viewport() const { return viewport_; }
    Evaluator* evaluator() const { return evaluator_; }
    ProjectController* project() const { return project_; }
    int fileTab() const { return fileTab_; }
    int geometryTab() const { return geometryTab_; }
    ui::ModeTabBar* modeTabs() const { return modes_; }
    int settingsTab() const { return settingsTab_; }
    AnimationView* animationView() const { return animation_; }
    bool animationMode() const { return animationMode_; }
    void setAnimationMode(bool on);
    SceneView* sceneView() const { return scene_; }
    bool sceneMode() const { return sceneMode_; }
    void setSceneMode(bool on);

    void fileAction(const QString& id);
    void setFileChooser(FileChooser chooser) { chooser_ = std::move(chooser); }
    void setConfirmer(Confirmer confirmer) { confirmer_ = std::move(confirmer); }
    void setNamer(Namer namer) { namer_ = std::move(namer); }

    bool canClose() override;

protected:
    void onEnter() override;
    void onLeave() override;

private:
    void showResult();
    void updateBones();
    void updateStage();
    void applyMode();
    void pickAt(const QPointF& position);
    void pickArea(const QPolygonF& region, bool subtract);
    void pickWeightVertices(const QPolygonF& region, bool subtract, const QPointF* click);
    void pushScene();
    void updatePickMode();
    void updateWeightView();
    void assignWeights(int order, const std::vector<int>& vertices, int bone, double weight);
    void resetWeights(int order, const std::vector<int>& vertices);
    int weightPartIndex() const;
    const std::vector<cad::VertexInfluences>& influencesFor(std::size_t part);
    void navigateCamera(int kind, double dx, double dy);
    void dragStageObject(int id, const QVector3D& delta);
    void retranslate();
    void bakeBlock(int block);
    void updateTitle();
    void report(const QString& text, bool error);
    bool confirmDiscard();
    bool saveCurrent();
    bool saveAsFlow();
    QString choose(FileChoice choice, const QString& suggestion);
    Decision confirm(const QString& name);
    QString askLibraryName(const QString& suggestion);
    void manageLibrary();

    ui::TabMenuBar* tabs_;
    ui::ModeTabBar* modes_;
    GeometryView* geometry_;
    AnimationView* animation_;
    QStackedWidget* leftStack_;
    struct SkinCacheEntry {
        std::size_t signature = 0;
        bool valid = false;
        std::vector<cad::VertexInfluences> influences;
    };
    cad::Scene baseScene_;
    bool haveBase_ = false;
    bool baseDirty_ = false;
    bool shownDeformed_ = false;
    std::vector<SkinCacheEntry> skinCache_;
    bool animationMode_ = false;
    SceneView* scene_;
    bool sceneMode_ = false;
    DebugBar* debugBar_;
    Viewport* viewport_;
    Evaluator* evaluator_;
    ProjectController* project_;
    int fileTab_ = 0;
    int geometryTab_ = 1;
    int settingsTab_ = 2;
    QString lastDir_;
    FileChooser chooser_;
    Confirmer confirmer_;
    Namer namer_;
};

}  // namespace app
