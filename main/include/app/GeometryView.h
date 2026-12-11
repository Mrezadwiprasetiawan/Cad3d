#pragma once

#include <QList>
#include <QPointer>
#include <QString>

#include <memory>
#include <vector>

#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <cad/geometry_api.h>

#include <map>

class QLabel;
class QScrollArea;

namespace app {

class BlockCard;

class GeometryView : public ui::View {
    Q_OBJECT

public:
    explicit GeometryView(QWidget* parent = nullptr);

    const cad::Document& document() const { return document_; }
    void setDocument(cad::Document document);
    void addBlock(const QString& typeId);
    void addChild(const std::vector<int>& path, const QString& typeId);
    cad::Block* blockAt(const std::vector<int>& path);

    void setStatus(const QString& text, bool error);
    void setSelectionInfos(const std::vector<cad::SelectionInfo>& infos);
    void stepElement(const std::vector<int>& path, int modifier, int element, int delta);

    int focusBlock() const { return focusBlock_; }
    int focusModifier() const { return focusModifier_; }
    bool pickTarget(int& block, int& modifier, cad::SelectionKind& kind) const;
    bool togglePickedElement(int element);

    void addToLibrary(const QString& name, std::shared_ptr<const cad::Mesh> mesh);
    bool renameLibrary(int index, const QString& name);
    bool removeFromLibrary(int index);
    static QString manageLibraryId() { return QStringLiteral("library:manage"); }
    const std::vector<cad::LibraryMesh>& library() const { return document_.library; }
    static QList<ui::TabMenuBar::Group> menuGroups(const std::vector<cad::LibraryMesh>& library = {});

signals:
    void changed();
    void focusChanged(int block, int modifier);
    void pickModeChanged(bool active);
    void bakeRequested(int block);
    void libraryChanged();

protected:
    bool event(QEvent* event) override;

private:
    void rebuildCards();
    void buildLevel(ui::View* container, std::vector<cad::Block>& blocks, std::vector<int>& path, int& number);
    void removeBlock(const std::vector<int>& path);
    cad::Block blockFromId(const QString& id) const;
    QString uniqueLibraryName(const QString& wanted, int ignore) const;
    void applySelectionInfos();
    static QString describeElement(const cad::ElementInfo& element);
    int infoCount(const std::vector<int>& path, int modifier) const;
    void applyTheme();
    void updateMinimumWidth();
    void setFocusTarget(int block, int modifier);
    void setPickTarget(int block, int modifier);
    cad::Block* blockByPreorder(int target);
    int preorderOfPath(const std::vector<int>& path) const;

    cad::Document document_;
    QLabel* caption_;
    QScrollArea* scroll_;
    ui::View* cards_ = nullptr;
    QLabel* status_;
    bool statusError_ = false;
    std::vector<QPointer<BlockCard>> cardOrder_;
    std::map<std::pair<int, int>, cad::SelectionInfo> selectionInfos_;
    int focusBlock_ = -1;
    int focusModifier_ = -1;
    int pickBlock_ = -1;
    int pickModifier_ = -1;
    bool rebuilding_ = false;
};

}  // namespace app
