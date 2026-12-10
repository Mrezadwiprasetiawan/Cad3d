#include <app/GeometryView.h>
#include <app/Language.h>

#include <app/BlockCard.h>

#include <ui/Theme.h>

#include <cad/blocks.h>

#include <QLabel>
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

}  // namespace

GeometryView::GeometryView(QWidget* parent) : ui::View(Orientation::Vertical, parent) {
    setPadding(0);

    caption_ = emplace<QLabel>(translate("tab.geometry"));

    scroll_ = new QScrollArea;
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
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
}

void GeometryView::setDocument(cad::Document document) {
    document_ = std::move(document);
    rebuildCards();
    emit libraryChanged();
    emit changed();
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

void GeometryView::addToLibrary(const QString& name, std::shared_ptr<const cad::Mesh> mesh) {
    document_.library.push_back({uniqueLibraryName(name, -1).toStdString(), std::move(mesh)});
    rebuildCards();
    emit libraryChanged();
    emit changed();
}

bool GeometryView::renameLibrary(int index, const QString& name) {
    if (index < 0 || index >= static_cast<int>(document_.library.size()))
        return false;
    document_.library[static_cast<std::size_t>(index)].name = uniqueLibraryName(name, index).toStdString();
    rebuildCards();
    emit libraryChanged();
    emit changed();
    return true;
}

bool GeometryView::removeFromLibrary(int index) {
    if (index < 0 || index >= static_cast<int>(document_.library.size()))
        return false;
    document_.library.erase(document_.library.begin() + index);
    rebuildCards();
    emit libraryChanged();
    emit changed();
    return true;
}

void GeometryView::addBlock(const QString& typeId) {
    cad::Block block = blockFromId(typeId);
    if (block.type.empty())
        return;
    document_.blocks.push_back(std::move(block));
    rebuildCards();

    QTimer::singleShot(30, scroll_, [scroll = scroll_] {
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
    });
    emit changed();
}

void GeometryView::addChild(const std::vector<int>& path, const QString& typeId) {
    cad::Block* parent = blockAt(path);
    if (!parent)
        return;
    cad::Block block = blockFromId(typeId);
    if (block.type.empty())
        return;
    parent->children.push_back(std::move(block));
    parent->collapsed = false;
    rebuildCards();
    emit changed();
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
    level->erase(level->begin() + index);
    rebuildCards();
    emit changed();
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

        auto* card = new BlockCard(*type, block, ++number, document_.library);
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
            b->values[static_cast<std::size_t>(param)] = value;
            emit changed();
        });
        connect(card, &BlockCard::nameEdited, this, [this, here](const QString& name) {
            if (cad::Block* b = blockAt(here)) {
                b->name = name.toStdString();
                emit changed();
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
        connect(card, &BlockCard::childRequested, this,
                [this, here](const QString& id) { addChild(here, id); });
        connect(card, &BlockCard::modifierAddRequested, this, [this, here](const QString& id) {
            cad::Block* b = blockAt(here);
            cad::Modifier modifier = cad::makeModifier(id.toStdString());
            if (!b || modifier.type.empty())
                return;
            b->modifiers.push_back(std::move(modifier));
            rebuildCards();
            emit changed();
        });
        connect(card, &BlockCard::modifierRemoveRequested, this, [this, here](int index) {
            QTimer::singleShot(0, this, [this, here, index] {
                cad::Block* b = blockAt(here);
                if (!b || index < 0 || index >= static_cast<int>(b->modifiers.size()))
                    return;
                b->modifiers.erase(b->modifiers.begin() + index);
                rebuildCards();
                emit changed();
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
            emit changed();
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
                s.indices = {0};
                selectionInfos_.clear();
                rebuildCards();
                emit changed();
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
            emit changed();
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
                emit changed();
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

void GeometryView::applySelectionInfos() {
    for (std::size_t c = 0; c < cardOrder_.size(); ++c) {
        if (!cardOrder_[c])
            continue;
        for (auto it = selectionInfos_.lower_bound({static_cast<int>(c), 0});
             it != selectionInfos_.end() && it->first.first == static_cast<int>(c); ++it) {
            QStringList texts;
            for (const std::string& text : it->second.texts)
                texts << QString::fromStdString(text);
            cardOrder_[c]->setSelectionInfo(it->second.modifier, texts);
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
    emit changed();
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
