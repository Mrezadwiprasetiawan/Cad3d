#pragma once

#include <ui/Session.h>

#include <QPointF>
#include <QString>

#include <functional>

namespace ui {
class TabMenuBar;
}

namespace app {

class DebugBar;
class Evaluator;
class ProjectController;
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
    int settingsTab() const { return settingsTab_; }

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
    void pickAt(const QPointF& position);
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
    GeometryView* geometry_;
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
