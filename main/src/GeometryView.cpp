#include <app/GeometryView.h>

#include <app/BlockCard.h>

#include <ui/Theme.h>

#include <cad/blocks.h>

#include <QLabel>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>

namespace app {

GeometryView::GeometryView(QWidget* parent) : ui::View(Orientation::Vertical, parent) {
    setPadding(0);

    caption_ = emplace<QLabel>(QStringLiteral("Geometri"));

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
}

void GeometryView::setDocument(cad::Document document) {
    document_ = std::move(document);
    rebuildCards();
    emit changed();
}

void GeometryView::addBlock(const QString& typeId) {
    cad::Block block = cad::makeBlock(typeId.toStdString());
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
    cad::Block block = cad::makeBlock(typeId.toStdString());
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

QList<ui::TabMenuBar::Group> GeometryView::menuGroups() {
    QList<ui::TabMenuBar::Group> groups;
    for (const cad::BlockCategory category :
         {cad::BlockCategory::Basic, cad::BlockCategory::Advanced, cad::BlockCategory::High}) {
        ui::TabMenuBar::Group group;
        const std::string_view label = cad::categoryLabel(category);
        group.label = QString::fromUtf8(label.data(), static_cast<qsizetype>(label.size()));
        for (const cad::BlockType& type : cad::blockTypes())
            if (type.category == category)
                group.items.push_back({QString::fromStdString(type.id), QString::fromStdString(type.label)});
        if (group.items.isEmpty())
            group.emptyText = QStringLiteral("Belum ada");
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

        auto* card = new BlockCard(*type, block, ++number);
        node->add(card);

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
        connect(card, &BlockCard::removeRequested, this,
                [this, here] { QTimer::singleShot(0, this, [this, here] { removeBlock(here); }); });

        path.pop_back();
    }
}

void GeometryView::rebuildCards() {
    const int scrollValue = scroll_->verticalScrollBar()->value();

    auto* fresh = new ui::View(Orientation::Vertical);
    fresh->setPadding(0);

    std::vector<int> path;
    int number = 0;
    buildLevel(fresh, document_.blocks, path, number);

    if (document_.blocks.empty()) {
        auto* hint = fresh->emplace<QLabel>(
            QStringLiteral("Belum ada block. Buka tab Geometri di atas, lalu pilih bentuk untuk menambahkannya."));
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
