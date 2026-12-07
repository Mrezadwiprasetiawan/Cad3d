#pragma once

#include <QList>
#include <QString>

#include <vector>

#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <cad/geometry_api.h>

class QLabel;
class QScrollArea;

namespace app {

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

    static QList<ui::TabMenuBar::Group> menuGroups();

signals:
    void changed();

protected:
    bool event(QEvent* event) override;

private:
    void rebuildCards();
    void buildLevel(ui::View* container, std::vector<cad::Block>& blocks, std::vector<int>& path, int& number);
    void removeBlock(const std::vector<int>& path);
    void applyTheme();

    cad::Document document_;
    QLabel* caption_;
    QScrollArea* scroll_;
    ui::View* cards_ = nullptr;
    QLabel* status_;
    bool statusError_ = false;
};

}  // namespace app
