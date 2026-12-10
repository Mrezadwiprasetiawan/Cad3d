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

    void addToLibrary(const QString& name, std::shared_ptr<const cad::Mesh> mesh);
    bool renameLibrary(int index, const QString& name);
    bool removeFromLibrary(int index);
    static QString manageLibraryId() { return QStringLiteral("library:manage"); }
    const std::vector<cad::LibraryMesh>& library() const { return document_.library; }
    static QList<ui::TabMenuBar::Group> menuGroups(const std::vector<cad::LibraryMesh>& library = {});

signals:
    void changed();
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
    int infoCount(const std::vector<int>& path, int modifier) const;
    void applyTheme();

    cad::Document document_;
    QLabel* caption_;
    QScrollArea* scroll_;
    ui::View* cards_ = nullptr;
    QLabel* status_;
    bool statusError_ = false;
    std::vector<QPointer<BlockCard>> cardOrder_;
    std::map<std::pair<int, int>, cad::SelectionInfo> selectionInfos_;
};

}  // namespace app
