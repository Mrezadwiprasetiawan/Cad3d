#pragma once

#include <QString>

#include <functional>
#include <vector>

#include <ui/View.h>

#include <cad/blocks.h>

class QToolButton;

namespace app {

class BlockCard : public ui::View {
    Q_OBJECT

public:
    BlockCard(const cad::BlockType& type, const cad::Block& block, int number, QWidget* parent = nullptr);

    bool isCollapsed() const { return collapsed_; }

signals:
    void valueEdited(int param, double value);
    void nameEdited(const QString& name);
    void removeRequested();
    void collapseToggled(bool collapsed);
    void childRequested(const QString& typeId);
    void modifierAddRequested(const QString& typeId);
    void modifierRemoveRequested(int index);
    void modifierValueEdited(int modifier, int param, double value);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void setCollapsed(bool collapsed);
    using EditFn = std::function<void(int, double)>;
    void addParams(ui::View* body, const std::vector<cad::ParamDesc>& params, const std::vector<double>& values,
                   bool showGroups, const EditFn& onEdit);
    void addRow(ui::View* body, const std::vector<cad::ParamDesc>& params, const std::vector<double>& values,
                int begin, int end, const EditFn& onEdit);
    void addModifiers(ui::View* body, const cad::Block& block);

    ui::View* body_ = nullptr;
    QToolButton* toggle_ = nullptr;
    bool collapsed_ = false;
};

}  // namespace app
