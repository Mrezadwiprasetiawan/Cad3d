#include <app/BlockCard.h>
#include <app/Language.h>

#include <ui/ChoiceField.h>
#include <ui/NumberField.h>
#include <ui/FontStyle.h>
#include <ui/Theme.h>

#include <QCheckBox>
#include <QEvent>
#include <QLabel>
#include <QAction>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QToolButton>
#include <QSignalBlocker>

#include <algorithm>
#include <cmath>

namespace app {

namespace {

QString idPrefix(const std::string& id) {
    const std::size_t dot = id.find('.');
    return QString::fromStdString(dot == std::string::npos ? id : id.substr(0, dot));
}

QString groupKey(const std::string& group) {
    QString key = QString::fromStdString(group).toLower();
    key.replace(QLatin1Char(' '), QLatin1Char('_'));
    return QStringLiteral("group.") + key;
}

}  // namespace

namespace {

constexpr int kRowLabelWidth = 110;
constexpr double kReferenceFontPoints = 9.0;

int rowLabelWidth(const QWidget* widget) {
    const double points = widget->font().pointSizeF();
    return points > 0.0 ? qRound(kRowLabelWidth * points / kReferenceFontPoints) : kRowLabelWidth;
}

void mute(QWidget* widget) {
    QPalette palette = widget->palette();
    palette.setColor(QPalette::WindowText, ui::Theme::current().textMuted);
    widget->setPalette(palette);
}

}  // namespace

BlockCard::BlockCard(const cad::BlockType& type, const cad::Block& block, int number,
                     const std::vector<cad::LibraryMesh>& library, const std::vector<MergeTarget>& targets,
                     const cad::Animation* animation, QWidget* parent)
    : ui::View(Orientation::Vertical, parent), collapsed_(block.collapsed) {
    setSpacing(6);

    auto* header = emplace<ui::View>(Orientation::Horizontal);
    header->setPadding(0);
    header->setSpacing(4);

    toggle_ = new QToolButton;
    toggle_->setObjectName(QStringLiteral("toggle"));
    toggle_->setAutoRaise(true);
    toggle_->setCursor(Qt::PointingHandCursor);
    header->add(toggle_);
    connect(toggle_, &QToolButton::clicked, this, [this] {
        setCollapsed(!collapsed_);
        emit collapseToggled(collapsed_);
    });

    QString titleText = QStringLiteral("%1 \u00B7 %2").arg(number).arg(translateOr(QStringLiteral("block.") + QString::fromStdString(type.id), QString::fromStdString(type.label)));
    if (!block.children.empty())
        titleText += QStringLiteral(" ") + translate("card.children", {QString::number(block.children.size())});
    auto* title = header->emplace<QLabel>(titleText);
    ui::applyFontStyle(title, {1.0, true});

    auto* name = new QLineEdit;
    name->setPlaceholderText(translate("card.name.placeholder"));
    name->setText(QString::fromStdString(block.name));
    header->add(name, 1);
    connect(name, &QLineEdit::textEdited, this, &BlockCard::nameEdited);

    auto* addChild = new QToolButton;
    addChild->setObjectName(QStringLiteral("addChild"));
    addChild->setText(QStringLiteral("+"));
    addChild->setToolTip(translate("card.child.add"));
    addChild->setAutoRaise(true);
    addChild->setCursor(Qt::PointingHandCursor);
    addChild->setPopupMode(QToolButton::InstantPopup);
    addChild->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
    auto* menu = new QMenu(addChild);
    for (const cad::BlockCategory category :
         {cad::BlockCategory::Basic, cad::BlockCategory::Advanced, cad::BlockCategory::High}) {
        bool any = false;
        for (const cad::BlockType& candidate : cad::blockTypes()) {
            if (candidate.category != category)
                continue;
            if (!any) {
                const std::string_view label = cad::categoryLabel(category);
                menu->addSection(QString::fromUtf8(label.data(), static_cast<qsizetype>(label.size())));
                any = true;
            }
            const QString id = QString::fromStdString(candidate.id);
            QAction* action = menu->addAction(QString::fromStdString(candidate.label));
            connect(action, &QAction::triggered, this, [this, id] { emit childRequested(id); });
        }
    }
    if (!library.empty()) {
        menu->addSection(translate("card.library"));
        for (std::size_t i = 0; i < library.size(); ++i) {
            const QString id = QStringLiteral("lib:%1").arg(i);
            QAction* action = menu->addAction(QString::fromStdString(library[i].name));
            connect(action, &QAction::triggered, this, [this, id] { emit childRequested(id); });
        }
    }
    addChild->setMenu(menu);
    header->add(addChild);

    auto* bake = new QToolButton;
    bake->setObjectName(QStringLiteral("bake"));
    bake->setText(QStringLiteral("\u2B12"));
    bake->setToolTip(translate("card.bake.tooltip"));
    bake->setAutoRaise(true);
    bake->setCursor(Qt::PointingHandCursor);
    header->add(bake);
    connect(bake, &QToolButton::clicked, this, &BlockCard::bakeRequested);

    auto* duplicate = new QToolButton;
    duplicate->setObjectName(QStringLiteral("duplicate"));
    duplicate->setText(QStringLiteral("\u2750"));
    duplicate->setToolTip(translate("card.duplicate.tooltip"));
    duplicate->setAutoRaise(true);
    duplicate->setCursor(Qt::PointingHandCursor);
    header->add(duplicate);
    connect(duplicate, &QToolButton::clicked, this, &BlockCard::duplicateRequested);

    auto* merge = new QToolButton;
    merge->setObjectName(QStringLiteral("addMerge"));
    merge->setText(QStringLiteral("\u228E"));
    merge->setToolTip(translate("card.merge.add.tooltip"));
    merge->setAutoRaise(true);
    merge->setCursor(Qt::PointingHandCursor);
    header->add(merge);
    connect(merge, &QToolButton::clicked, this, &BlockCard::mergeAddRequested);

    auto* remove = new QToolButton;
    remove->setObjectName(QStringLiteral("remove"));
    remove->setText(QStringLiteral("\u00D7"));
    remove->setToolTip(translate("card.remove.tooltip"));
    remove->setAutoRaise(true);
    remove->setCursor(Qt::PointingHandCursor);
    header->add(remove);
    connect(remove, &QToolButton::clicked, this, &BlockCard::removeRequested);

    body_ = emplace<ui::View>(Orientation::Vertical);
    body_->setPadding(0);
    body_->setSpacing(6);

    if (block.mesh) {
        auto* info = body_->emplace<QLabel>(translate(
            "card.mesh.info",
            {QString::number(block.mesh->positions.size() / 3),
             QString::number(block.mesh->faceSizes.empty() ? block.mesh->indices.size() / 3
                                                            : block.mesh->faceSizes.size()),
             QString::number(block.mesh->indices.size() / 3)}));
        mute(info);
    }
    scope_ = QStringLiteral("block");
    addParams(body_, type.params, block.values, true, [this](int k, double v) { emit valueEdited(k, v); });
    addBindingStatus(body_, block, animation);
    addModifiers(body_, block);
    addMerges(body_, block, targets);

    setCollapsed(collapsed_);
}

void BlockCard::setCollapsed(bool collapsed) {
    collapsed_ = collapsed;
    body_->setVisible(!collapsed);
    toggle_->setText(collapsed ? QStringLiteral("\u25B8") : QStringLiteral("\u25BE"));
    toggle_->setToolTip(collapsed ? translate("card.expand") : translate("card.collapse"));
}

void BlockCard::addParams(ui::View* body, const std::vector<cad::ParamDesc>& params,
                          const std::vector<double>& values, bool showGroups, const EditFn& onEdit) {
    const int count = static_cast<int>(params.size());
    int i = 0;
    while (i < count) {
        const std::string group = params[static_cast<std::size_t>(i)].group;
        if (showGroups) {
            auto* caption = body->emplace<QLabel>(translateOr(groupKey(group), QString::fromStdString(group)));
            ui::applyFontStyle(caption, {0.9});
            mute(caption);
        }

        while (i < count && params[static_cast<std::size_t>(i)].group == group) {
            int j = i + 1;
            while (j < count && params[static_cast<std::size_t>(j)].group == group &&
                   params[static_cast<std::size_t>(j)].row == params[static_cast<std::size_t>(i)].row)
                ++j;
            addRow(body, params, values, i, j, onEdit);
            i = j;
        }
    }
}

void BlockCard::setSelectionInfo(int modifier, const QStringList& texts, const QString& message, bool error) {
    if (modifier < 0 || modifier >= static_cast<int>(selectionTexts_.size()))
        return;
    selectionTexts_[static_cast<std::size_t>(modifier)] = texts;
    fillSelectionRows(modifier);
    if (static_cast<std::size_t>(modifier) < selectionNotes_.size() && selectionNotes_[static_cast<std::size_t>(modifier)]) {
        QLabel* note = selectionNotes_[static_cast<std::size_t>(modifier)];
        note->setText(message);
        note->setProperty("error", error);
        note->setStyleSheet(error ? QStringLiteral("color: %1;").arg(ui::Theme::current().danger.name())
                                  : QStringLiteral("color: %1;").arg(ui::Theme::current().textMuted.name()));
        note->setVisible(!message.isEmpty());
    }
}

void BlockCard::fillSelectionRows(int modifier) {
    const auto m = static_cast<std::size_t>(modifier);
    if (m >= selectionLists_.size() || !selectionLists_[m])
        return;
    const QList<QLabel*> labels = selectionLists_[m]->findChildren<QLabel*>(QStringLiteral("selectionInfo"));
    for (QLabel* label : labels) {
        const int element = label->property("element").toInt();
        label->setText(element >= 0 && element < selectionTexts_[m].size() ? selectionTexts_[m][element]
                                                                          : QStringLiteral("..."));
    }
}

void BlockCard::addSelectionEditor(ui::View* entry, int modifier, const cad::ModifierType& type,
                                   const cad::Selection& selection) {
    auto* caption = entry->emplace<QLabel>(translate("card.selection"));
    ui::applyFontStyle(caption, {0.9});
    mute(caption);

    auto* kindRow = entry->emplace<ui::View>(Orientation::Horizontal);
    kindRow->setPadding(0);
    kindRow->setSpacing(4);
    auto* kindLabel = kindRow->emplace<QLabel>(translate("card.selection.kind"));
    kindLabel->setMinimumWidth(rowLabelWidth(kindLabel));
    auto* kind = new ui::ChoiceField;
    kind->setObjectName(QStringLiteral("selectionKind"));
    std::vector<int> kinds;
    QStringList labels;
    const char* names[] = {"card.selection.vertex", "card.selection.edge", "card.selection.face"};
    for (int k = 0; k < 3; ++k) {
        if (type.selectionKinds & (1u << k)) {
            kinds.push_back(k);
            labels << translate(names[k]);
        }
    }
    kind->setChoices(labels);
    const auto at = std::find(kinds.begin(), kinds.end(), static_cast<int>(selection.kind));
    kind->setIndex(at == kinds.end() ? 0 : static_cast<int>(at - kinds.begin()));
    kindRow->add(kind, 1);
    connect(kind, &ui::ChoiceField::indexChanged, this, [this, modifier, kinds](int i) {
        if (i >= 0 && i < static_cast<int>(kinds.size()))
            emit modifierKindChanged(modifier, kinds[static_cast<std::size_t>(i)]);
    });

    auto* list = entry->emplace<ui::View>(Orientation::Vertical);
    list->setPadding(0);
    list->setSpacing(2);
    selectionLists_[static_cast<std::size_t>(modifier)] = list;

    auto* note = entry->emplace<QLabel>(QString());
    note->setObjectName(QStringLiteral("selectionNote"));
    note->setWordWrap(true);
    note->setTextInteractionFlags(Qt::TextSelectableByMouse);
    note->setVisible(false);
    selectionNotes_[static_cast<std::size_t>(modifier)] = note;

    constexpr std::size_t kMaxRows = 30;
    const std::size_t shownRows = std::min(selection.indices.size(), kMaxRows);
    if (selection.indices.size() > shownRows) {
        auto* more = list->emplace<QLabel>(
            translate("card.selection.more", {QString::number(selection.indices.size() - shownRows)}));
        more->setObjectName(QStringLiteral("selectionMore"));
        more->setWordWrap(true);
        mute(more);
    }
    for (std::size_t e = 0; e < shownRows; ++e) {
        const int element = static_cast<int>(e);
        auto* row = list->emplace<ui::View>(Orientation::Horizontal);
        row->setPadding(0);
        row->setSpacing(4);
        auto* previous = new QToolButton;
        previous->setObjectName(QStringLiteral("selectionPrevious"));
        previous->setText(QStringLiteral("\u25C0"));
        previous->setToolTip(translate("card.selection.previous"));
        previous->setCursor(Qt::PointingHandCursor);
        row->add(previous);
        auto* info = new QLabel(QStringLiteral("..."));
        info->setObjectName(QStringLiteral("selectionInfo"));
        info->setProperty("element", element);
        info->setWordWrap(true);
        info->setTextInteractionFlags(Qt::TextSelectableByMouse);
        info->setToolTip(translate("card.selection.info.tooltip"));
        row->add(info, 1);
        auto* next = new QToolButton;
        next->setObjectName(QStringLiteral("selectionNext"));
        next->setText(QStringLiteral("\u25B6"));
        next->setToolTip(translate("card.selection.next"));
        next->setCursor(Qt::PointingHandCursor);
        row->add(next);
        auto* remove = new QToolButton;
        remove->setObjectName(QStringLiteral("removeElement"));
        remove->setText(QStringLiteral("\u00D7"));
        remove->setToolTip(translate("card.selection.remove"));
        remove->setAutoRaise(true);
        remove->setCursor(Qt::PointingHandCursor);
        row->add(remove);
        connect(previous, &QToolButton::clicked, this,
                [this, modifier, element] { emit modifierElementStepped(modifier, element, -1); });
        connect(next, &QToolButton::clicked, this,
                [this, modifier, element] { emit modifierElementStepped(modifier, element, 1); });
        connect(remove, &QToolButton::clicked, this,
                [this, modifier, element] { emit modifierElementRemoved(modifier, element); });
    }

    auto* addRow = entry->emplace<ui::View>(Orientation::Horizontal);
    addRow->setPadding(0);
    addRow->setSpacing(4);
    auto* add = new QToolButton;
    add->setObjectName(QStringLiteral("addElement"));
    add->setText(translate("card.selection.add"));
    add->setToolTip(translate("card.selection.add.tooltip"));
    add->setCursor(Qt::PointingHandCursor);
    addRow->add(add);
    auto* pick = new QToolButton;
    pick->setObjectName(QStringLiteral("pickToggle"));
    pick->setText(translate("card.selection.pick"));
    pick->setToolTip(translate("card.selection.pick.tooltip"));
    pick->setCheckable(true);
    pick->setCursor(Qt::PointingHandCursor);
    addRow->add(pick);
    pickButtons_[static_cast<std::size_t>(modifier)] = pick;
    auto* clear = new QToolButton;
    clear->setObjectName(QStringLiteral("clearSelection"));
    clear->setText(translate("card.selection.clear"));
    clear->setToolTip(translate("card.selection.clear.tooltip"));
    clear->setCursor(Qt::PointingHandCursor);
    addRow->add(clear);
    connect(clear, &QToolButton::clicked, this, [this, modifier] { emit modifierSelectionCleared(modifier); });
    addRow->addStretch();
    connect(add, &QToolButton::clicked, this, [this, modifier] { emit modifierElementAdded(modifier); });
    connect(pick, &QToolButton::toggled, this,
            [this, modifier](bool on) { emit modifierPickToggled(modifier, on); });
}

void BlockCard::addModifiers(ui::View* body, const cad::Block& block) {
    auto* caption = body->emplace<QLabel>(translate("card.modifier"));
    ui::applyFontStyle(caption, {0.9});
    mute(caption);

    auto* row = body->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);
    auto* rowLabel = row->emplace<QLabel>(translate("card.modifier"));
    rowLabel->setMinimumWidth(rowLabelWidth(rowLabel));

    auto* add = new QToolButton;
    add->setObjectName(QStringLiteral("addModifier"));
    add->setText(translate("card.modifier.add"));
    add->setToolTip(translate("card.modifier.add.tooltip"));
    add->setCursor(Qt::PointingHandCursor);
    add->setPopupMode(QToolButton::InstantPopup);
    add->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
    auto* menu = new QMenu(add);
    for (const cad::ModifierType& type : cad::modifierTypes()) {
        const QString id = QString::fromStdString(type.id);
        QAction* action = menu->addAction(translateOr(QStringLiteral("modifier.") + id, QString::fromStdString(type.label)));
        connect(action, &QAction::triggered, this, [this, id] { emit modifierAddRequested(id); });
    }
    if (cad::modifierTypes().empty())
        menu->addAction(translate("menu.empty"))->setEnabled(false);
    add->setMenu(menu);
    row->add(add);
    row->addStretch();

    entries_.assign(block.modifiers.size(), nullptr);
    pickButtons_.assign(block.modifiers.size(), nullptr);
    selectionLists_.assign(block.modifiers.size(), nullptr);
    selectionNotes_.assign(block.modifiers.size(), nullptr);
    selectionTexts_.assign(block.modifiers.size(), QStringList{});
    for (std::size_t m = 0; m < block.modifiers.size(); ++m) {
        const cad::Modifier& modifier = block.modifiers[m];
        const cad::ModifierType* type = cad::findModifierType(modifier.type);
        if (!type)
            continue;
        const int index = static_cast<int>(m);

        auto* indent = body->emplace<ui::View>(Orientation::Horizontal);
        indent->setPadding(0);
        indent->setSpacing(0);
        indent->addSpacing(12);
        auto* entry = new ui::View(Orientation::Vertical);
        entry->setPadding(0);
        entry->setSpacing(4);
        indent->add(entry, 1);
        entries_[m] = entry;

        auto* header = entry->emplace<ui::View>(Orientation::Horizontal);
        header->setPadding(0);
        auto* title = header->emplace<QLabel>(translateOr(QStringLiteral("modifier.") + QString::fromStdString(type->id), QString::fromStdString(type->label)));
        ui::applyFontStyle(title, {1.0, true});
        header->addStretch();
        auto* apply = new QToolButton;
        apply->setObjectName(QStringLiteral("applyModifier"));
        apply->setText(translate("card.modifier.apply"));
        apply->setToolTip(translate("card.modifier.apply.tooltip"));
        apply->setAutoRaise(true);
        apply->setCursor(Qt::PointingHandCursor);
        header->add(apply);
        connect(apply, &QToolButton::clicked, this, [this, index] { emit modifierApplyRequested(index); });
        auto* remove = new QToolButton;
        remove->setObjectName(QStringLiteral("removeModifier"));
        remove->setText(QStringLiteral("\u00D7"));
        remove->setToolTip(translate("card.modifier.remove.tooltip"));
        remove->setAutoRaise(true);
        remove->setCursor(Qt::PointingHandCursor);
        header->add(remove);
        connect(remove, &QToolButton::clicked, this, [this, index] { emit modifierRemoveRequested(index); });

        if (type->usesSelection)
            addSelectionEditor(entry, index, *type, modifier.selection);
        scope_ = QStringLiteral("modifier.") + QString::fromStdString(type->id);
        addParams(entry, type->params, modifier.values, false,
                  [this, index](int k, double v) { emit modifierValueEdited(index, k, v); });

        entry->installEventFilter(this);
        for (QWidget* child : entry->findChildren<QWidget*>())
            child->installEventFilter(this);
    }
}

void BlockCard::addBindingStatus(ui::View* body, const cad::Block& block, const cad::Animation* animation) {
    if (!animation || (block.bone == 0 && block.skin.armature == 0))
        return;
    const auto armatureName = [&](int id) {
        const cad::Armature* armature = cad::findArmature(*animation, id);
        return armature ? QString::fromStdString(armature->name) : translate("card.binding.missing");
    };
    QStringList lines;
    if (block.skin.armature != 0) {
        QStringList names;
        for (const cad::Bone& bone : animation->bones)
            if (bone.armature == block.skin.armature)
                names << QString::fromStdString(bone.name);
        const int count = static_cast<int>(names.size());
        if (count > 6)
            names = names.mid(0, 6) << QStringLiteral("...");
        lines << translate("card.binding.skin", {armatureName(block.skin.armature), QString::number(count),
                                                 names.join(QStringLiteral(", "))});
        if (!block.skin.overrides.empty())
            lines << translate("card.binding.overrides", {QString::number(block.skin.overrides.size())});
    } else {
        const cad::Bone* bone = cad::findBone(*animation, block.bone);
        lines << translate("card.binding.rigid", {bone ? armatureName(bone->armature) : translate("card.binding.missing"),
                                                  bone ? QString::fromStdString(bone->name) : translate("card.binding.missing")});
    }
    auto* caption = body->emplace<QLabel>(translate("card.binding"));
    ui::applyFontStyle(caption, {0.9});
    mute(caption);
    auto* info = body->emplace<QLabel>(lines.join(QLatin1Char('\n')));
    info->setObjectName(QStringLiteral("bindingStatus"));
    info->setWordWrap(true);
    info->setToolTip(translate("card.binding.tooltip"));
    info->setTextInteractionFlags(Qt::TextSelectableByMouse);
}

void BlockCard::addMerges(ui::View* body, const cad::Block& block, const std::vector<MergeTarget>& targets) {
    if (block.merges.empty())
        return;
    auto* caption = body->emplace<QLabel>(translate("card.merge"));
    ui::applyFontStyle(caption, {0.9});
    mute(caption);

    for (std::size_t m = 0; m < block.merges.size(); ++m) {
        const cad::MergeRef& ref = block.merges[m];
        const int index = static_cast<int>(m);
        auto* row = body->emplace<ui::View>(Orientation::Horizontal);
        row->setPadding(0);
        row->setSpacing(4);
        auto* label = row->emplace<QLabel>(translate("card.merge.target"));
        label->setMinimumWidth(rowLabelWidth(label));

        auto* choice = new ui::ChoiceField;
        choice->setObjectName(QStringLiteral("mergeTarget"));
        QStringList names;
        std::vector<int> ids;
        int current = -1;
        for (const MergeTarget& target : targets) {
            if (target.id == ref.target)
                current = static_cast<int>(ids.size());
            ids.push_back(target.id);
            names << target.label;
        }
        if (current < 0) {
            current = static_cast<int>(ids.size());
            ids.push_back(ref.target);
            names << translate("card.merge.missing");
        }
        choice->setChoices(names);
        choice->setIndex(current);
        row->add(choice, 1);
        connect(choice, &ui::ChoiceField::indexChanged, this, [this, index, ids](int i) {
            if (i >= 0 && i < static_cast<int>(ids.size()))
                emit mergeTargetChanged(index, ids[static_cast<std::size_t>(i)]);
        });

        auto* mode = new ui::ChoiceField;
        mode->setObjectName(QStringLiteral("mergeMode"));
        mode->setToolTip(translate("card.merge.mode.tooltip"));
        mode->setChoices({translate("card.merge.mode.union"), translate("card.merge.mode.subtract"),
                          translate("card.merge.mode.subtractReverse")});
        mode->setIndex(std::clamp(ref.mode, 0, 2));
        row->add(mode);
        connect(mode, &ui::ChoiceField::indexChanged, this, [this, index](int i) { emit mergeModeChanged(index, i); });

        auto* force = new QCheckBox(translate("card.merge.force"));
        force->setObjectName(QStringLiteral("mergeForce"));
        force->setToolTip(translate("card.merge.force.tooltip"));
        force->setChecked(ref.removeHidden);
        row->add(force);
        connect(force, &QCheckBox::toggled, this, [this, index](bool on) { emit mergeForceChanged(index, on); });

        auto* apply = new QToolButton;
        apply->setObjectName(QStringLiteral("applyMerge"));
        apply->setText(translate("card.merge.apply"));
        apply->setToolTip(translate("card.merge.apply.tooltip"));
        apply->setAutoRaise(true);
        apply->setCursor(Qt::PointingHandCursor);
        row->add(apply);
        connect(apply, &QToolButton::clicked, this, [this, index] { emit mergeApplyRequested(index); });

        auto* remove = new QToolButton;
        remove->setObjectName(QStringLiteral("removeMerge"));
        remove->setText(QStringLiteral("\u00D7"));
        remove->setToolTip(translate("card.merge.remove.tooltip"));
        remove->setAutoRaise(true);
        remove->setCursor(Qt::PointingHandCursor);
        row->add(remove);
        connect(remove, &QToolButton::clicked, this, [this, index] { emit mergeRemoveRequested(index); });
    }
}

int BlockCard::modifierOf(const QWidget* widget) const {
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i] && (entries_[i] == widget || entries_[i]->isAncestorOf(widget)))
            return static_cast<int>(i);
    return -1;
}

void BlockCard::setPickActive(int modifier, bool active) {
    const auto m = static_cast<std::size_t>(modifier);
    if (modifier < 0 || m >= pickButtons_.size() || !pickButtons_[m])
        return;
    const QSignalBlocker blocker(pickButtons_[m]);
    pickButtons_[m]->setChecked(active);
}

bool BlockCard::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn) {
        if (const auto* widget = qobject_cast<QWidget*>(watched)) {
            const int modifier = modifierOf(widget);
            if (modifier >= 0)
                emit modifierFocused(modifier);
        }
    }
    return ui::View::eventFilter(watched, event);
}

void BlockCard::addRow(ui::View* body, const std::vector<cad::ParamDesc>& params, const std::vector<double>& values,
                       int begin, int end, const EditFn& onEdit) {
    auto* row = body->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);

    auto* rowLabel = row->emplace<QLabel>(translateOr(scope_ + QStringLiteral(".param.") + idPrefix(params[static_cast<std::size_t>(begin)].id),
                                                           QString::fromStdString(params[static_cast<std::size_t>(begin)].row)));
    rowLabel->setMinimumWidth(rowLabelWidth(rowLabel));

    const bool multiple = end - begin > 1;
    const QString prefix = idPrefix(params[static_cast<std::size_t>(begin)].id);
    bool uniform = end - begin == 3 && (prefix == QStringLiteral("scale") || prefix == QStringLiteral("pos") ||
                                        (prefix == QStringLiteral("d") && scope_ == QStringLiteral("modifier.move")));
    for (int k = begin; uniform && k < end; ++k)
        uniform = params[static_cast<std::size_t>(k)].kind == cad::ParamKind::Float;
    std::vector<ui::NumberField*> axes;
    for (int k = begin; k < end; ++k) {
        const cad::ParamDesc& param = params[static_cast<std::size_t>(k)];

        if (multiple) {
            auto* axis = row->emplace<QLabel>(QString::fromStdString(param.label));
            mute(axis);
        }

        if (param.kind == cad::ParamKind::Choice) {
            auto* choice = new ui::ChoiceField;
            QStringList items;
            for (std::size_t o = 0; o < param.options.size(); ++o)
                items << translateOr(scope_ + QStringLiteral(".option.") + QString::fromStdString(param.id) + QLatin1Char('.') + QString::number(o),
                                     QString::fromStdString(param.options[o]));
            choice->setChoices(items);
            const int current = static_cast<std::size_t>(k) < values.size() ? static_cast<int>(std::lround(values[static_cast<std::size_t>(k)])) : 0;
            choice->setIndex(current);
            row->add(choice, 1);
            connect(choice, &ui::ChoiceField::indexChanged, this, [onEdit, k](int i) { onEdit(k, i); });
            continue;
        }
        if (param.kind == cad::ParamKind::Bool) {
            auto* check = new QCheckBox;
            check->setChecked(static_cast<std::size_t>(k) < values.size() && values[static_cast<std::size_t>(k)] > 0.5);
            row->add(check);
            row->addStretch();
            connect(check, &QCheckBox::toggled, this, [onEdit, k](bool on) { onEdit(k, on ? 1.0 : 0.0); });
            continue;
        }
        auto* field = new ui::NumberField(param.kind == cad::ParamKind::Int ? ui::NumberField::Kind::Int
                                                                            : ui::NumberField::Kind::Float);
        field->setRange(param.min, param.max);
        if (static_cast<std::size_t>(k) < values.size())
            field->setValue(values[static_cast<std::size_t>(k)]);
        field->setToolTip(translate("card.param.range", {translateOr(scope_ + QStringLiteral(".param.") + idPrefix(param.id), QString::fromStdString(param.row)) + (multiple ? QStringLiteral(" ") + QString::fromStdString(param.label) : QString()),
                                                           ui::NumberField::format(param.min, field->kind()),
                                                           ui::NumberField::format(param.max, field->kind())}));
        row->add(field, 1);
        axes.push_back(field);
        connect(field, &ui::NumberField::valueChanged, this, [onEdit, k](double v) { onEdit(k, v); });
    }
    if (!uniform || axes.size() != 3)
        return;

    auto* toggle = new QCheckBox;
    toggle->setObjectName(QStringLiteral("uniformToggle"));
    toggle->setToolTip(translate("card.uniform.tooltip"));
    row->add(toggle);
    auto* allLabel = row->emplace<QLabel>(translate("card.uniform"));
    mute(allLabel);
    const cad::ParamDesc& first = params[static_cast<std::size_t>(begin)];
    auto* all = new ui::NumberField(ui::NumberField::Kind::Float);
    all->setObjectName(QStringLiteral("uniformField"));
    all->setRange(first.min, first.max);
    all->setValue(axes[0]->value());
    all->setEnabled(false);
    row->add(all, 1);

    connect(toggle, &QCheckBox::toggled, this, [axes, all](bool on) {
        for (ui::NumberField* axis : axes)
            axis->setEnabled(!on);
        all->setEnabled(on);
        if (on)
            all->setValue(axes[0]->value());
    });
    connect(all, &ui::NumberField::valueChanged, this, [axes, onEdit, begin](double v) {
        for (std::size_t a = 0; a < axes.size(); ++a) {
            axes[a]->setValue(v);
            onEdit(begin + static_cast<int>(a), v);
        }
    });
}

void BlockCard::paintEvent(QPaintEvent*) {
    const ui::Theme& t = ui::Theme::current();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(t.border, 1));
    painter.setBrush(t.surfaceAlt);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t.radius, t.radius);
}

}  // namespace app
