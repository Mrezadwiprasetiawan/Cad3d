#pragma once

#include <QString>
#include <QStringList>

#include <QPointer>

#include <functional>
#include <vector>

#include <ui/View.h>

#include <cad/animation.h>
#include <cad/blocks.h>

class QLabel;
class QToolButton;

namespace ui {
class ChoiceField;
}

namespace app {

class BlockCard : public ui::View {
    Q_OBJECT

public:
    struct MergeTarget {
        int id = 0;
        QString label;
    };

    BlockCard(const cad::BlockType& type, const cad::Block& block, int number,
              const std::vector<cad::LibraryMesh>& library = {}, const std::vector<MergeTarget>& targets = {},
              const cad::Animation* animation = nullptr, QWidget* parent = nullptr);

    bool isCollapsed() const { return collapsed_; }
    void setSelectionInfo(int modifier, const QStringList& texts, const QString& message = {}, bool error = false);
    int modifierOf(const QWidget* widget) const;
    void setPickActive(int modifier, bool active);

signals:
    void valueEdited(int param, double value);
    void nameEdited(const QString& name);
    void removeRequested();
    void collapseToggled(bool collapsed);
    void childRequested(const QString& typeId);
    void bakeRequested();
    void duplicateRequested();
    void mergeAddRequested();
    void mergeRemoveRequested(int index);
    void mergeApplyRequested(int index);
    void mergeTargetChanged(int index, int targetId);
    void mergeForceChanged(int index, bool force);
    void mergeModeChanged(int index, int mode);
    void modifierAddRequested(const QString& typeId);
    void modifierRemoveRequested(int index);
    void modifierApplyRequested(int index);
    void modifierValueEdited(int modifier, int param, double value);
    void modifierKindChanged(int modifier, int kind);
    void modifierElementAdded(int modifier);
    void modifierElementRemoved(int modifier, int element);
    void modifierSelectionCleared(int modifier);
    void modifierElementStepped(int modifier, int element, int delta);
    void modifierFocused(int modifier);
    void modifierPickToggled(int modifier, bool active);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setCollapsed(bool collapsed);
    using EditFn = std::function<void(int, double)>;
    void addParams(ui::View* body, const std::vector<cad::ParamDesc>& params, const std::vector<double>& values,
                   bool showGroups, const EditFn& onEdit);
    void addRow(ui::View* body, const std::vector<cad::ParamDesc>& params, const std::vector<double>& values,
                int begin, int end, const EditFn& onEdit);
    void addModifiers(ui::View* body, const cad::Block& block);
    void addBindingStatus(ui::View* body, const cad::Block& block, const cad::Animation* animation);
    void addMerges(ui::View* body, const cad::Block& block, const std::vector<MergeTarget>& targets);
    void addSelectionEditor(ui::View* entry, int modifier, const cad::ModifierType& type,
                            const cad::Selection& selection);
    void fillSelectionRows(int modifier);

    ui::View* body_ = nullptr;
    QToolButton* toggle_ = nullptr;
    bool collapsed_ = false;
    QString scope_;
    std::vector<QPointer<QWidget>> entries_;
    std::vector<QPointer<QToolButton>> pickButtons_;
    std::vector<ui::View*> selectionLists_;
    std::vector<QLabel*> selectionNotes_;
    std::vector<int> selectionSizes_;
    std::vector<QStringList> selectionTexts_;
};

}  // namespace app
