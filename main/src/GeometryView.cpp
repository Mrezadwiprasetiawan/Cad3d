#include <array>
#include <app/GeometryView.h>
#include <app/FontSettings.h>
#include <app/HistorySettings.h>
#include <app/Language.h>

#include <app/BlockCard.h>

#include <ui/Theme.h>

#include <cad/blocks.h>

#include <algorithm>
#include <cad/skin.h>
#include <set>
#include <cmath>
#include <functional>

#include <QApplication>
#include <QDateTime>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>

namespace app {

namespace {

int preorderOf(const std::vector<cad::Block>& blocks, const std::vector<int>& path, std::size_t depth, int& counter) {
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const int here = counter++;
        if (static_cast<int>(i) == path[depth]) {
            if (depth + 1 == path.size())
                return here;
            return preorderOf(blocks[i].children, path, depth + 1, counter);
        }
        int skip = 0;
        std::vector<const cad::Block*> stack{&blocks[i]};
        while (!stack.empty()) {
            const cad::Block* b = stack.back();
            stack.pop_back();
            for (const cad::Block& child : b->children) {
                ++skip;
                stack.push_back(&child);
            }
        }
        counter += skip;
    }
    return -1;
}

cad::Block* byPreorder(std::vector<cad::Block>& blocks, int target, int& counter) {
    for (cad::Block& block : blocks) {
        if (counter++ == target)
            return &block;
        if (cad::Block* found = byPreorder(block.children, target, counter))
            return found;
    }
    return nullptr;
}

}  // namespace

GeometryView::GeometryView(QWidget* parent) : ui::View(Orientation::Vertical, parent) {
    setPadding(0);

    caption_ = emplace<QLabel>(translate("tab.geometry"));

    scroll_ = new QScrollArea;
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    add(scroll_, 1);

    status_ = emplace<QLabel>();
    status_->setWordWrap(true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    applyTheme();
    rebuildCards();

    connect(&Language::instance(), &Language::changed, this, [this] {
        caption_->setText(translate("tab.geometry"));
        rebuildCards();
    });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
        if (rebuilding_ || !now)
            return;
        for (std::size_t c = 0; c < cardOrder_.size(); ++c)
            if (cardOrder_[c] && (cardOrder_[c] == now || cardOrder_[c]->isAncestorOf(now))) {
                setFocusTarget(static_cast<int>(c), cardOrder_[c]->modifierOf(now));
                return;
            }
    });
    connect(&HistorySettings::instance(), &HistorySettings::changed, this, [this] { trimHistory(); });
    connect(&FontSettings::instance(), &FontSettings::changed, this, [this] {
        updateMinimumWidth();
        rebuildCards();
    });
    updateMinimumWidth();
}

void GeometryView::updateMinimumWidth() {
    constexpr int kColumns = 14;
    setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * kColumns);
}

void GeometryView::setDocument(cad::Document document) {
    std::vector<cad::LibraryMesh> library = std::move(document_.library);
    std::vector<cad::LibraryMesh> legacy = std::move(document.library);
    document_ = std::move(document);
    document_.library = std::move(library);
    const bool merged = mergeLibrary(legacy);
    cad::ensureBlockIds(document_);
    undo_.clear();
    redo_.clear();
    committed_ = document_;
    lastKey_.clear();
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    rebuildCards();
    emit libraryChanged();
    if (merged)
        emit libraryModified();
    emit animationChanged();
    emit stageChanged();
    emit changed();
}

void GeometryView::replaceDocument(cad::Document document) {
    document_ = std::move(document);
    cad::ensureBlockIds(document_);
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    rebuildCards();
    emit libraryChanged();
    commit();
}

void GeometryView::trimHistory() {
    const auto limit = static_cast<std::size_t>(HistorySettings::instance().length());
    while (undo_.size() > limit)
        undo_.pop_front();
    while (redo_.size() > limit)
        redo_.pop_front();
}

void GeometryView::commit(const QString& coalesceKey, bool geometry, bool stage) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool merge = !coalesceKey.isEmpty() && coalesceKey == lastKey_ && now - lastCommitMs_ < 1000 && !undo_.empty();
    if (!merge && HistorySettings::instance().length() > 0) {
        undo_.push_back(std::move(committed_));
    }
    committed_ = document_;
    redo_.clear();
    trimHistory();
    lastKey_ = coalesceKey;
    lastCommitMs_ = now;
    if (geometry)
        emit changed();
    else if (stage)
        emit stageChanged();
    else
        emit animationChanged();
}

QString GeometryView::boneSignature() const {
    QString signature;
    for (const cad::Bone& bone : document_.animation.bones)
        signature += QStringLiteral("%1:%2:%3;").arg(bone.id).arg(bone.armature).arg(QString::fromStdString(bone.name));
    for (const cad::Armature& armature : document_.animation.armatures)
        signature += QStringLiteral("a%1:%2;").arg(armature.id).arg(QString::fromStdString(armature.name));
    return signature;
}

void GeometryView::setAnimation(cad::Animation animation, const QString& coalesceKey) {
    document_.animation = std::move(animation);
    const bool blocksChanged = cad::dropMissingBones(document_);
    const bool stageBones = cad::dropMissingStageBones(document_.stage, document_.animation);
    const QString signature = boneSignature();
    const bool listChanged = signature != boneSignature_;
    boneSignature_ = signature;
    commit(coalesceKey, blocksChanged);
    if (blocksChanged)
        emit animationChanged();
    if (stageBones)
        emit stageChanged();
    if (listChanged)
        QTimer::singleShot(0, this, [this] { rebuildCards(); });
}

void GeometryView::setStage(cad::Stage stage, const QString& coalesceKey) {
    document_.stage = std::move(stage);
    commit(coalesceKey, false, true);
}

void GeometryView::restore(cad::Document document) {
    std::vector<cad::LibraryMesh> library = std::move(document_.library);
    document_ = std::move(document);
    document_.library = std::move(library);
    committed_ = document_;
    lastKey_.clear();
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    selectionInfos_.clear();
    rebuildCards();
    emit libraryChanged();
    emit animationChanged();
    emit stageChanged();
    emit changed();
}

bool GeometryView::undo() {
    if (undo_.empty())
        return false;
    redo_.push_back(std::move(committed_));
    cad::Document previous = std::move(undo_.back());
    undo_.pop_back();
    trimHistory();
    restore(std::move(previous));
    return true;
}

bool GeometryView::redo() {
    if (redo_.empty())
        return false;
    undo_.push_back(std::move(committed_));
    cad::Document next = std::move(redo_.back());
    redo_.pop_back();
    trimHistory();
    restore(std::move(next));
    return true;
}

cad::Block GeometryView::blockFromId(const QString& id) const {
    if (id.startsWith(QLatin1String("lib:"))) {
        bool ok = false;
        const int index = id.mid(4).toInt(&ok);
        if (!ok || index < 0 || index >= static_cast<int>(document_.library.size()))
            return {};
        const cad::LibraryMesh& entry = document_.library[static_cast<std::size_t>(index)];
        cad::Block block = cad::makeBlock("mesh");
        block.name = entry.name;
        block.mesh = entry.mesh;
        return block;
    }
    return cad::makeBlock(id.toStdString());
}

QString GeometryView::uniqueLibraryName(const QString& wanted, int ignore) const {
    const QString base = wanted.trimmed().isEmpty() ? translate("library.defaultName") : wanted.trimmed();
    const auto taken = [&](const QString& candidate) {
        for (std::size_t i = 0; i < document_.library.size(); ++i)
            if (static_cast<int>(i) != ignore && QString::fromStdString(document_.library[i].name) == candidate)
                return true;
        return false;
    };
    QString unique = base;
    for (int n = 2; taken(unique); ++n)
        unique = QStringLiteral("%1 %2").arg(base).arg(n);
    return unique;
}

void GeometryView::setLibrary(std::vector<cad::LibraryMesh> library) {
    document_.library = std::move(library);
    committed_.library = document_.library;
    rebuildCards();
    emit libraryChanged();
}

bool GeometryView::mergeLibrary(const std::vector<cad::LibraryMesh>& entries) {
    bool added = false;
    for (const cad::LibraryMesh& entry : entries) {
        if (!entry.mesh)
            continue;
        bool known = false;
        for (const cad::LibraryMesh& have : document_.library)
            if (have.mesh == entry.mesh ||
                (have.name == entry.name && have.mesh && have.mesh->positions == entry.mesh->positions &&
                 have.mesh->indices == entry.mesh->indices && have.mesh->faceSizes == entry.mesh->faceSizes &&
                 have.mesh->faceIndices == entry.mesh->faceIndices))
                known = true;
        if (known)
            continue;
        document_.library.push_back({uniqueLibraryName(QString::fromStdString(entry.name), -1).toStdString(), entry.mesh});
        added = true;
    }
    return added;
}

void GeometryView::addToLibrary(const QString& name, std::shared_ptr<const cad::Mesh> mesh) {
    document_.library.push_back({uniqueLibraryName(name, -1).toStdString(), std::move(mesh)});
    rebuildCards();
    emit libraryChanged();
    emit libraryModified();
}

bool GeometryView::renameLibrary(int index, const QString& name) {
    if (index < 0 || index >= static_cast<int>(document_.library.size()))
        return false;
    document_.library[static_cast<std::size_t>(index)].name = uniqueLibraryName(name, index).toStdString();
    rebuildCards();
    emit libraryChanged();
    emit libraryModified();
    return true;
}

bool GeometryView::removeFromLibrary(int index) {
    if (index < 0 || index >= static_cast<int>(document_.library.size()))
        return false;
    document_.library.erase(document_.library.begin() + index);
    rebuildCards();
    emit libraryChanged();
    emit libraryModified();
    return true;
}

void GeometryView::addBlock(const QString& typeId) {
    cad::Block block = blockFromId(typeId);
    if (block.type.empty())
        return;
    cad::assignFreshIds(block, document_);
    document_.blocks.push_back(std::move(block));
    rebuildCards();

    QTimer::singleShot(30, scroll_, [scroll = scroll_] {
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
    });
    commit();
}

void GeometryView::addChild(const std::vector<int>& path, const QString& typeId) {
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    cad::Block* parent = blockAt(path);
    if (!parent)
        return;
    cad::Block block = blockFromId(typeId);
    if (block.type.empty())
        return;
    cad::assignFreshIds(block, document_);
    parent->children.push_back(std::move(block));
    parent->collapsed = false;
    rebuildCards();
    commit();
}

cad::Block* GeometryView::blockAt(const std::vector<int>& path) {
    std::vector<cad::Block>* level = &document_.blocks;
    cad::Block* block = nullptr;
    for (const int i : path) {
        if (i < 0 || i >= static_cast<int>(level->size()))
            return nullptr;
        block = &(*level)[static_cast<std::size_t>(i)];
        level = &block->children;
    }
    return block;
}

void GeometryView::removeBlock(const std::vector<int>& path) {
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    if (path.empty())
        return;
    std::vector<cad::Block>* level = &document_.blocks;
    if (path.size() > 1) {
        cad::Block* parent = blockAt(std::vector<int>(path.begin(), path.end() - 1));
        if (!parent)
            return;
        level = &parent->children;
    }
    const int index = path.back();
    if (index < 0 || index >= static_cast<int>(level->size()))
        return;
    const cad::Block removed = (*level)[static_cast<std::size_t>(index)];
    level->erase(level->begin() + index);
    cad::removeMergeTargets(document_, removed);
    rebuildCards();
    commit();
}

bool GeometryView::duplicateBlock(const std::vector<int>& path, bool withChildren) {
    if (path.empty())
        return false;
    std::vector<cad::Block>* level = &document_.blocks;
    if (path.size() > 1) {
        cad::Block* parent = blockAt(std::vector<int>(path.begin(), path.end() - 1));
        if (!parent)
            return false;
        level = &parent->children;
    }
    const int index = path.back();
    if (index < 0 || index >= static_cast<int>(level->size()))
        return false;
    cad::Block copy = (*level)[static_cast<std::size_t>(index)];
    if (!withChildren)
        copy.children.clear();
    cad::assignFreshIds(copy, document_);
    level->insert(level->begin() + index + 1, std::move(copy));
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    rebuildCards();
    commit();
    return true;
}

bool GeometryView::applyModifier(const std::vector<int>& path, int modifier) {
    cad::Block* block = blockAt(path);
    if (!block || modifier < 0 || modifier >= static_cast<int>(block->modifiers.size()))
        return false;
    cad::Block applied = *block;
    const std::string problem = cad::applyModifiers(applied, static_cast<std::size_t>(modifier) + 1);
    if (!problem.empty()) {
        setStatus(translate("status.apply.failed", {QString::fromStdString(problem)}), true);
        return false;
    }
    *block = std::move(applied);
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    selectionInfos_.clear();
    rebuildCards();
    commit();
    return true;
}

bool GeometryView::applyMerge(const std::vector<int>& path, int merge) {
    cad::Block* block = blockAt(path);
    if (!block || merge < 0 || merge >= static_cast<int>(block->merges.size()))
        return false;

    cad::Document trial = document_;
    cad::Block* trialBlock = nullptr;
    {
        std::vector<cad::Block>* level = &trial.blocks;
        for (const int i : path) {
            trialBlock = &(*level)[static_cast<std::size_t>(i)];
            level = &trialBlock->children;
        }
    }
    trialBlock->merges.resize(static_cast<std::size_t>(merge) + 1);
    const cad::EvalResult result = cad::build(trial);
    const int order = preorderOfPath(path);
    const cad::Part* part = nullptr;
    for (const cad::Part& candidate : result.scene.parts)
        if (candidate.block == order)
            part = &candidate;
    if (!result.ok() || !part) {
        QString reason = translate("status.apply.noResult");
        for (const cad::Diagnostic& d : result.diagnostics)
            if (d.severity == cad::Severity::Error) {
                reason = QString::fromStdString(d.message);
                break;
            }
        setStatus(translate("status.apply.failed", {reason}), true);
        return false;
    }

    cad::Block applied = *block;
    const std::array<double, 3> keptPivot{part->pivot[0], part->pivot[1], part->pivot[2]};
    if (!cad::replaceBlockMesh(applied, part->mesh))
        return false;
    cad::freezePivot(applied, keptPivot);
    applied.modifiers.clear();
    applied.merges.erase(applied.merges.begin(), applied.merges.begin() + merge + 1);
    *block = std::move(applied);
    setPickTarget(-1, -1);
    setFocusTarget(-1, -1);
    selectionInfos_.clear();
    rebuildCards();
    commit();
    return true;
}

void GeometryView::requestDuplicate(const std::vector<int>& path) {
    const cad::Block* block = blockAt(path);
    if (!block)
        return;
    bool withChildren = true;
    if (!block->children.empty()) {
        QMessageBox box(QMessageBox::Question, QStringLiteral("CAD3D"),
                        translate("dialog.duplicate.text", {QString::number(block->children.size())}),
                        QMessageBox::NoButton, window());
        QPushButton* with = box.addButton(translate("dialog.duplicate.with"), QMessageBox::AcceptRole);
        QPushButton* without = box.addButton(translate("dialog.duplicate.without"), QMessageBox::DestructiveRole);
        box.addButton(translate("dialog.confirm.cancel"), QMessageBox::RejectRole);
        box.setDefaultButton(with);
        box.exec();
        if (box.clickedButton() == with)
            withChildren = true;
        else if (box.clickedButton() == without)
            withChildren = false;
        else
            return;
    }
    duplicateBlock(path, withChildren);
}

std::vector<std::pair<int, QString>> GeometryView::mergeTargets(int exceptId) const {
    std::vector<std::pair<int, QString>> targets;
    int number = 0;
    std::function<void(const std::vector<cad::Block>&)> walk = [&](const std::vector<cad::Block>& blocks) {
        for (const cad::Block& block : blocks) {
            ++number;
            const cad::BlockType* type = cad::findBlockType(block.type);
            if (block.id != exceptId && block.id > 0 && type) {
                QString label = QStringLiteral("%1 \u00B7 %2").arg(number).arg(
                    translateOr(QStringLiteral("block.") + QString::fromStdString(type->id),
                                QString::fromStdString(type->label)));
                if (!block.name.empty())
                    label += QStringLiteral(" (%1)").arg(QString::fromStdString(block.name));
                targets.emplace_back(block.id, label);
            }
            walk(block.children);
        }
    };
    walk(document_.blocks);
    return targets;
}

void GeometryView::setStatus(const QString& text, bool error) {
    statusError_ = error;
    status_->setText(text);
    applyTheme();
}

QList<ui::TabMenuBar::Group> GeometryView::menuGroups(const std::vector<cad::LibraryMesh>& library) {
    QList<ui::TabMenuBar::Group> groups;
    for (const cad::BlockCategory category :
         {cad::BlockCategory::Basic, cad::BlockCategory::Advanced, cad::BlockCategory::High}) {
        ui::TabMenuBar::Group group;
        const std::string_view label = cad::categoryLabel(category);
        const char* categoryKey = category == cad::BlockCategory::Basic      ? "category.basic"
                                  : category == cad::BlockCategory::Advanced ? "category.advanced"
                                                                             : "category.high";
        group.label = translateOr(QString::fromLatin1(categoryKey), QString::fromUtf8(label.data(), static_cast<qsizetype>(label.size())));
        for (const cad::BlockType& type : cad::blockTypes())
            if (type.category == category)
                group.items.push_back({QString::fromStdString(type.id),
                                       translateOr(QStringLiteral("block.") + QString::fromStdString(type.id),
                                                   QString::fromStdString(type.label))});
        if (category == cad::BlockCategory::High)
            for (std::size_t i = 0; i < library.size(); ++i)
                group.items.push_back({QStringLiteral("lib:%1").arg(i), QString::fromStdString(library[i].name)});
        if (category == cad::BlockCategory::High && !library.empty())
            group.items.push_back({manageLibraryId(), translate("menu.library.manage")});
        if (group.items.isEmpty())
            group.emptyText = translate("menu.empty");
        groups.push_back(group);
    }
    return groups;
}

bool GeometryView::event(QEvent* event) {
    if (event->type() == ui::Theme::changedEventType())
        applyTheme();
    return ui::View::event(event);
}

void GeometryView::buildLevel(ui::View* container, std::vector<cad::Block>& blocks, std::vector<int>& path,
                              int& number) {
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        cad::Block& block = blocks[i];
        const cad::BlockType* type = cad::findBlockType(block.type);
        if (!type)
            continue;

        path.push_back(static_cast<int>(i));
        const std::vector<int> here = path;

        auto* node = new ui::View(Orientation::Vertical);
        node->setPadding(0);
        node->setSpacing(6);
        container->add(node);

        std::vector<BlockCard::MergeTarget> targets;
        for (const auto& [id, label] : mergeTargets(block.id))
            targets.push_back({id, label});
        auto* card = new BlockCard(*type, block, ++number, document_.library, targets, &document_.animation);
        node->add(card);
        cardOrder_.push_back(card);

        QPointer<QWidget> childArea;
        if (!block.children.empty()) {
            auto* row = new ui::View(Orientation::Horizontal);
            row->setPadding(0);
            row->setSpacing(0);
            row->addSpacing(18);
            auto* kids = new ui::View(Orientation::Vertical);
            kids->setPadding(0);
            kids->setSpacing(6);
            row->add(kids, 1);
            node->add(row);
            row->setVisible(!block.collapsed);
            childArea = row;
            buildLevel(kids, block.children, path, number);
        }

        connect(card, &BlockCard::valueEdited, this, [this, here](int param, double value) {
            cad::Block* b = blockAt(here);
            if (!b || param < 0 || param >= static_cast<int>(b->values.size()))
                return;
            const bool moved = cad::setValueKeepingMesh(*b, param, value);
            commit(QStringLiteral("v:%1:%2").arg(b->id).arg(param));
            if (moved)
                QTimer::singleShot(0, this, [this] { rebuildCards(); });
        });
        connect(card, &BlockCard::nameEdited, this, [this, here](const QString& name) {
            if (cad::Block* b = blockAt(here)) {
                b->name = name.toStdString();
                commit(QStringLiteral("n:%1").arg(b->id));
            }
        });
        connect(card, &BlockCard::collapseToggled, this, [this, here, childArea](bool collapsed) {
            if (cad::Block* b = blockAt(here))
                b->collapsed = collapsed;
            if (childArea)
                childArea->setVisible(!collapsed);
        });
        connect(card, &BlockCard::bakeRequested, this, [this, here] {
            int counter = 0;
            emit bakeRequested(preorderOf(document_.blocks, here, 0, counter));
        });
        connect(card, &BlockCard::duplicateRequested, this,
                [this, here] { QTimer::singleShot(0, this, [this, here] { requestDuplicate(here); }); });
        connect(card, &BlockCard::mergeAddRequested, this, [this, here] {
            cad::Block* b = blockAt(here);
            if (!b)
                return;
            const auto targets = mergeTargets(b->id);
            if (targets.empty())
                return;
            b->merges.push_back({targets.back().first, false});
            b->collapsed = false;
            rebuildCards();
            commit();
        });
        connect(card, &BlockCard::mergeRemoveRequested, this, [this, here](int index) {
            QTimer::singleShot(0, this, [this, here, index] {
                cad::Block* b = blockAt(here);
                if (!b || index < 0 || index >= static_cast<int>(b->merges.size()))
                    return;
                b->merges.erase(b->merges.begin() + index);
                rebuildCards();
                commit();
            });
        });
        connect(card, &BlockCard::mergeApplyRequested, this,
                [this, here](int index) { QTimer::singleShot(0, this, [this, here, index] { applyMerge(here, index); }); });
        connect(card, &BlockCard::mergeTargetChanged, this, [this, here](int index, int targetId) {
            cad::Block* b = blockAt(here);
            if (!b || index < 0 || index >= static_cast<int>(b->merges.size()))
                return;
            b->merges[static_cast<std::size_t>(index)].target = targetId;
            commit();
        });
        connect(card, &BlockCard::mergeModeChanged, this, [this, here](int index, int mode) {
            cad::Block* b = blockAt(here);
            if (!b || index < 0 || index >= static_cast<int>(b->merges.size()) || mode < 0 || mode > 2)
                return;
            b->merges[static_cast<std::size_t>(index)].mode = mode;
            commit();
        });
        connect(card, &BlockCard::mergeForceChanged, this, [this, here](int index, bool force) {
            cad::Block* b = blockAt(here);
            if (!b || index < 0 || index >= static_cast<int>(b->merges.size()))
                return;
            b->merges[static_cast<std::size_t>(index)].removeHidden = force;
            commit();
        });
        connect(card, &BlockCard::childRequested, this,
                [this, here](const QString& id) { addChild(here, id); });
        connect(card, &BlockCard::modifierFocused, this,
                [this, here](int modifier) { setFocusTarget(preorderOfPath(here), modifier); });
        connect(card, &BlockCard::modifierApplyRequested, this,
                [this, here](int modifier) { QTimer::singleShot(0, this, [this, here, modifier] { applyModifier(here, modifier); }); });
        connect(card, &BlockCard::modifierPickToggled, this, [this, here](int modifier, bool active) {
            if (active) {
                const int order = preorderOfPath(here);
                setFocusTarget(order, modifier);
                setPickTarget(order, modifier);
            } else {
                setPickTarget(-1, -1);
            }
        });
        connect(card, &BlockCard::modifierAddRequested, this, [this, here](const QString& id) {
            cad::Block* b = blockAt(here);
            cad::Modifier modifier = cad::makeModifier(id.toStdString());
            if (!b || modifier.type.empty())
                return;
            b->modifiers.push_back(std::move(modifier));
            const int order = preorderOfPath(here);
            const int added = static_cast<int>(b->modifiers.size()) - 1;
            rebuildCards();
            setFocusTarget(order, added);
            commit();
        });
        connect(card, &BlockCard::modifierRemoveRequested, this, [this, here](int index) {
            QTimer::singleShot(0, this, [this, here, index] {
                cad::Block* b = blockAt(here);
                if (!b || index < 0 || index >= static_cast<int>(b->modifiers.size()))
                    return;
                b->modifiers.erase(b->modifiers.begin() + index);
                const int order = preorderOfPath(here);
                if (focusBlock_ == order) {
                    if (focusModifier_ == index)
                        setFocusTarget(-1, -1);
                    else if (focusModifier_ > index)
                        setFocusTarget(order, focusModifier_ - 1);
                }
                if (pickBlock_ == order) {
                    if (pickModifier_ == index)
                        setPickTarget(-1, -1);
                    else if (pickModifier_ > index)
                        pickModifier_ -= 1;
                }
                rebuildCards();
                commit();
            });
        });
        connect(card, &BlockCard::modifierValueEdited, this, [this, here](int modifier, int param, double value) {
            cad::Block* b = blockAt(here);
            if (!b || modifier < 0 || modifier >= static_cast<int>(b->modifiers.size()))
                return;
            auto& values = b->modifiers[static_cast<std::size_t>(modifier)].values;
            if (param < 0 || param >= static_cast<int>(values.size()))
                return;
            values[static_cast<std::size_t>(param)] = value;
            commit(QStringLiteral("m:%1:%2:%3").arg(b->id).arg(modifier).arg(param));
        });
        connect(card, &BlockCard::modifierKindChanged, this, [this, here](int modifier, int kind) {
            QTimer::singleShot(0, this, [this, here, modifier, kind] {
                cad::Block* b = blockAt(here);
                if (!b || modifier < 0 || modifier >= static_cast<int>(b->modifiers.size()) || kind < 0 || kind > 2)
                    return;
                cad::Selection& s = b->modifiers[static_cast<std::size_t>(modifier)].selection;
                if (static_cast<int>(s.kind) == kind)
                    return;
                s.kind = static_cast<cad::SelectionKind>(kind);
                s.indices.clear();
                selectionInfos_.clear();
                rebuildCards();
                commit();
            });
        });
        connect(card, &BlockCard::modifierElementAdded, this, [this, here](int modifier) {
            cad::Block* b = blockAt(here);
            if (!b || modifier < 0 || modifier >= static_cast<int>(b->modifiers.size()))
                return;
            cad::Selection& s = b->modifiers[static_cast<std::size_t>(modifier)].selection;
            const int count = infoCount(here, modifier);
            int next = s.indices.empty() ? 0 : s.indices.back() + 1;
            if (count > 0)
                next %= count;
            s.indices.push_back(next);
            rebuildCards();
            commit();
        });
        connect(card, &BlockCard::modifierElementRemoved, this, [this, here](int modifier, int element) {
            QTimer::singleShot(0, this, [this, here, modifier, element] {
                cad::Block* b = blockAt(here);
                if (!b || modifier < 0 || modifier >= static_cast<int>(b->modifiers.size()))
                    return;
                auto& indices = b->modifiers[static_cast<std::size_t>(modifier)].selection.indices;
                if (element < 0 || element >= static_cast<int>(indices.size()))
                    return;
                indices.erase(indices.begin() + element);
                rebuildCards();
                commit();
            });
        });
        connect(card, &BlockCard::modifierSelectionCleared, this, [this, here](int modifier) {
            QTimer::singleShot(0, this, [this, here, modifier] {
                cad::Block* b = blockAt(here);
                if (!b || modifier < 0 || modifier >= static_cast<int>(b->modifiers.size()))
                    return;
                auto& indices = b->modifiers[static_cast<std::size_t>(modifier)].selection.indices;
                if (indices.empty())
                    return;
                indices.clear();
                rebuildCards();
                commit();
            });
        });
        connect(card, &BlockCard::modifierElementStepped, this,
                [this, here](int modifier, int element, int delta) { stepElement(here, modifier, element, delta); });
        connect(card, &BlockCard::removeRequested, this,
                [this, here] { QTimer::singleShot(0, this, [this, here] { removeBlock(here); }); });

        path.pop_back();
    }
}

void GeometryView::rebuildCards() {
    boneSignature_ = boneSignature();
    rebuilding_ = true;
    QTimer::singleShot(0, this, [this] { rebuilding_ = false; });
    cardOrder_.clear();
    const int scrollValue = scroll_->verticalScrollBar()->value();

    auto* fresh = new ui::View(Orientation::Vertical);
    fresh->setPadding(0);

    std::vector<int> path;
    int number = 0;
    buildLevel(fresh, document_.blocks, path, number);

    if (document_.blocks.empty()) {
        auto* hint = fresh->emplace<QLabel>(
            translate("geometry.hint"));
        hint->setWordWrap(true);
        QPalette palette = hint->palette();
        palette.setColor(QPalette::WindowText, ui::Theme::current().textMuted);
        hint->setPalette(palette);
    }
    fresh->addStretch();

    QWidget* old = scroll_->takeWidget();
    scroll_->setWidget(fresh);
    cards_ = fresh;
    if (old) {
        old->hide();
        old->deleteLater();
    }

    QTimer::singleShot(0, scroll_, [scroll = scroll_, scrollValue] {
        scroll->verticalScrollBar()->setValue(scrollValue);
    });
    applySelectionInfos();
    if (pickBlock_ >= 0 && pickBlock_ < static_cast<int>(cardOrder_.size()) && cardOrder_[static_cast<std::size_t>(pickBlock_)])
        cardOrder_[static_cast<std::size_t>(pickBlock_)]->setPickActive(pickModifier_, true);
}

int GeometryView::preorderOfPath(const std::vector<int>& path) const {
    int counter = 0;
    return path.empty() ? -1 : preorderOf(document_.blocks, path, 0, counter);
}

cad::Block* GeometryView::blockByPreorder(int target) {
    int counter = 0;
    return byPreorder(document_.blocks, target, counter);
}

void GeometryView::setFocusTarget(int block, int modifier) {
    if (modifier < 0)
        block = -1;
    if (block == focusBlock_ && modifier == focusModifier_)
        return;
    focusBlock_ = block;
    focusModifier_ = modifier;
    if (pickBlock_ >= 0 && (pickBlock_ != block || pickModifier_ != modifier))
        setPickTarget(-1, -1);
    emit focusChanged(focusBlock_, focusModifier_);
}

void GeometryView::setPickTarget(int block, int modifier) {
    const bool wasActive = pickBlock_ >= 0;
    if (!wasActive && block < 0)
        return;
    if (wasActive && pickBlock_ < static_cast<int>(cardOrder_.size()) && cardOrder_[static_cast<std::size_t>(pickBlock_)])
        cardOrder_[static_cast<std::size_t>(pickBlock_)]->setPickActive(pickModifier_, false);
    pickBlock_ = block;
    pickModifier_ = block < 0 ? -1 : modifier;
    if (pickBlock_ >= 0 && pickBlock_ < static_cast<int>(cardOrder_.size()) && cardOrder_[static_cast<std::size_t>(pickBlock_)])
        cardOrder_[static_cast<std::size_t>(pickBlock_)]->setPickActive(pickModifier_, true);
    if (wasActive != (pickBlock_ >= 0))
        emit pickModeChanged(pickBlock_ >= 0);
}

bool GeometryView::pickTarget(int& block, int& modifier, cad::SelectionKind& kind) const {
    if (pickBlock_ < 0)
        return false;
    int counter = 0;
    const cad::Block* b = byPreorder(const_cast<std::vector<cad::Block>&>(document_.blocks), pickBlock_, counter);
    if (!b || pickModifier_ < 0 || pickModifier_ >= static_cast<int>(b->modifiers.size()))
        return false;
    block = pickBlock_;
    modifier = pickModifier_;
    kind = b->modifiers[static_cast<std::size_t>(pickModifier_)].selection.kind;
    return true;
}

bool GeometryView::togglePickedElement(int element) {
    int block = 0, modifier = 0;
    cad::SelectionKind kind;
    if (element < 0 || !pickTarget(block, modifier, kind))
        return false;
    cad::Block* b = blockByPreorder(block);
    if (!b)
        return false;
    auto& indices = b->modifiers[static_cast<std::size_t>(modifier)].selection.indices;
    const auto found = std::find(indices.begin(), indices.end(), element);
    if (found == indices.end())
        indices.push_back(element);
    else
        indices.erase(found);
    rebuildCards();
    commit();
    return true;
}

bool GeometryView::setBlockRigid(int order, int bone) {
    cad::Block* b = blockByPreorder(order);
    if (!b || (bone != 0 && !cad::findBone(document_.animation, bone)))
        return false;
    if (b->bone == bone && b->skin.armature == 0)
        return false;
    b->bone = bone;
    b->skin = cad::Skin{};
    rebuildCards();
    commit();
    emit bindingsChanged();
    return true;
}

bool GeometryView::setBlockSkin(int order, int armature) {
    cad::Block* b = blockByPreorder(order);
    if (!b || (armature != 0 && !cad::findArmature(document_.animation, armature)))
        return false;
    if (b->skin.armature == armature && b->bone == 0)
        return false;
    b->bone = 0;
    if (b->skin.armature != armature)
        b->skin = cad::Skin{};
    b->skin.armature = armature;
    rebuildCards();
    commit();
    emit bindingsChanged();
    return true;
}

bool GeometryView::setSkinSharpness(int order, double sharpness) {
    cad::Block* b = blockByPreorder(order);
    if (!b || b->skin.armature == 0 || !std::isfinite(sharpness))
        return false;
    b->skin.sharpness = std::clamp(sharpness, cad::kMinSharpness, cad::kMaxSharpness);
    commit(QStringLiteral("sharp:%1").arg(b->id));
    return true;
}

bool GeometryView::setSkinOverrides(int order, int vertexCount, const std::map<int, std::vector<cad::Influence>>& changes) {
    cad::Block* b = blockByPreorder(order);
    if (!b || b->skin.armature == 0 || changes.empty())
        return false;
    for (const auto& [vertex, weights] : changes)
        cad::setSkinOverride(b->skin, vertexCount, vertex, weights);
    rebuildCards();
    commit();
    emit bindingsChanged();
    return true;
}

bool GeometryView::clearSkinOverrides(int order) {
    cad::Block* b = blockByPreorder(order);
    if (!b || b->skin.overrides.empty())
        return false;
    b->skin.overrides.clear();
    rebuildCards();
    commit();
    emit bindingsChanged();
    return true;
}

bool GeometryView::applyPickedElements(const std::vector<int>& elements, bool subtract) {
    int block = 0, modifier = 0;
    cad::SelectionKind kind;
    if (elements.empty() || !pickTarget(block, modifier, kind))
        return false;
    cad::Block* b = blockByPreorder(block);
    if (!b)
        return false;
    auto& indices = b->modifiers[static_cast<std::size_t>(modifier)].selection.indices;
    bool changed = false;
    if (subtract) {
        const std::set<int> drop(elements.begin(), elements.end());
        const auto end = std::remove_if(indices.begin(), indices.end(), [&](int e) { return drop.count(e) > 0; });
        changed = end != indices.end();
        indices.erase(end, indices.end());
    } else {
        std::set<int> have(indices.begin(), indices.end());
        for (int element : elements) {
            if (element >= 0 && have.insert(element).second) {
                indices.push_back(element);
                changed = true;
            }
        }
    }
    if (!changed)
        return false;
    rebuildCards();
    commit();
    return true;
}

int GeometryView::infoCount(const std::vector<int>& path, int modifier) const {
    int counter = 0;
    const int order = path.empty() ? -1 : preorderOf(document_.blocks, path, 0, counter);
    const auto it = selectionInfos_.find({order, modifier});
    return it == selectionInfos_.end() ? 0 : it->second.count;
}

void GeometryView::setSelectionInfos(const std::vector<cad::SelectionInfo>& infos) {
    selectionInfos_.clear();
    for (const cad::SelectionInfo& info : infos)
        selectionInfos_[{info.block, info.modifier}] = info;
    applySelectionInfos();
}

namespace {

QString formatNumber(double v) {
    if (std::abs(v) < 5e-7)
        v = 0.0;
    return QString::number(v, 'g', 4);
}

QString formatVector(const double (&v)[3]) {
    return QStringLiteral("(%1, %2, %3)").arg(formatNumber(v[0]), formatNumber(v[1]), formatNumber(v[2]));
}

}  // namespace

QString GeometryView::describeElement(const cad::ElementInfo& element) {
    const char* kindKey = element.kind == cad::SelectionKind::Vertex ? "card.selection.vertex"
                          : element.kind == cad::SelectionKind::Edge ? "card.selection.edge"
                                                                     : "card.selection.face";
    const QString separator = QStringLiteral(" \u00B7 ");
    const QString head = QStringLiteral("%1 %2 / %3").arg(translate(kindKey)).arg(element.index + 1).arg(element.count);
    if (!element.valid)
        return head + separator + translate("selection.info.outOfRange");
    switch (element.kind) {
    case cad::SelectionKind::Vertex:
        return head + separator + translate("selection.info.position", {formatVector(element.center)});
    case cad::SelectionKind::Edge:
        return head + separator + translate("selection.info.middle", {formatVector(element.center)}) + separator +
               translate("selection.info.length", {formatNumber(element.length)});
    case cad::SelectionKind::Face:
        return head + separator + translate("selection.info.points", {QString::number(element.vertexCount)}) +
               separator + translate("selection.info.center", {formatVector(element.center)}) + separator +
               translate("selection.info.normal", {formatVector(element.normal)});
    }
    return head;
}

void GeometryView::applySelectionInfos() {
    for (std::size_t c = 0; c < cardOrder_.size(); ++c) {
        if (!cardOrder_[c])
            continue;
        for (auto it = selectionInfos_.lower_bound({static_cast<int>(c), 0});
             it != selectionInfos_.end() && it->first.first == static_cast<int>(c); ++it) {
            QStringList texts;
            if (it->second.elements.empty())
                for (const std::string& text : it->second.texts)
                    texts << QString::fromStdString(text);
            else
                for (const cad::ElementInfo& element : it->second.elements)
                    texts << describeElement(element);
            cardOrder_[c]->setSelectionInfo(it->second.modifier, texts, QString::fromStdString(it->second.message),
                                            it->second.error);
        }
    }
}

void GeometryView::stepElement(const std::vector<int>& path, int modifier, int element, int delta) {
    cad::Block* b = blockAt(path);
    if (!b || modifier < 0 || modifier >= static_cast<int>(b->modifiers.size()))
        return;
    auto& indices = b->modifiers[static_cast<std::size_t>(modifier)].selection.indices;
    if (element < 0 || element >= static_cast<int>(indices.size()))
        return;
    const int count = infoCount(path, modifier);
    int& value = indices[static_cast<std::size_t>(element)];
    value = count > 0 ? ((value + delta) % count + count) % count : std::max(0, value + delta);
    commit(QStringLiteral("s:%1:%2:%3").arg(b->id).arg(modifier).arg(element));
}

void GeometryView::applyTheme() {
    const ui::Theme& theme = ui::Theme::current();

    QPalette palette = caption_->palette();
    palette.setColor(QPalette::WindowText, theme.textMuted);
    caption_->setPalette(palette);

    palette.setColor(QPalette::WindowText, statusError_ ? theme.danger : theme.textMuted);
    status_->setPalette(palette);
}

}  // namespace app
