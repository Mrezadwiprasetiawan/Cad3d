#include <app/BlockCard.h>

#include <ui/NumberField.h>
#include <ui/Theme.h>

#include <QLabel>
#include <QAction>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QToolButton>

namespace app {

namespace {

constexpr int kRowLabelWidth = 110;

void mute(QWidget* widget) {
    QPalette palette = widget->palette();
    palette.setColor(QPalette::WindowText, ui::Theme::current().textMuted);
    widget->setPalette(palette);
}

}  // namespace

BlockCard::BlockCard(const cad::BlockType& type, const cad::Block& block, int number, QWidget* parent)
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

    QString titleText = QStringLiteral("%1 \u00B7 %2").arg(number).arg(QString::fromStdString(type.label));
    if (!block.children.empty())
        titleText += QStringLiteral(" (%1 anak)").arg(block.children.size());
    auto* title = header->emplace<QLabel>(titleText);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto* name = new QLineEdit;
    name->setPlaceholderText(QStringLiteral("Nama (opsional)"));
    name->setText(QString::fromStdString(block.name));
    header->add(name, 1);
    connect(name, &QLineEdit::textEdited, this, &BlockCard::nameEdited);

    auto* addChild = new QToolButton;
    addChild->setObjectName(QStringLiteral("addChild"));
    addChild->setText(QStringLiteral("+"));
    addChild->setToolTip(QStringLiteral("Tambah anak"));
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
    addChild->setMenu(menu);
    header->add(addChild);

    auto* remove = new QToolButton;
    remove->setObjectName(QStringLiteral("remove"));
    remove->setText(QStringLiteral("\u00D7"));
    remove->setToolTip(QStringLiteral("Hapus block (beserta anaknya)"));
    remove->setAutoRaise(true);
    remove->setCursor(Qt::PointingHandCursor);
    header->add(remove);
    connect(remove, &QToolButton::clicked, this, &BlockCard::removeRequested);

    body_ = emplace<ui::View>(Orientation::Vertical);
    body_->setPadding(0);
    body_->setSpacing(6);

    if (block.mesh) {
        auto* info = body_->emplace<QLabel>(QStringLiteral("Mesh: %1 titik, %2 segitiga")
                                                .arg(block.mesh->positions.size() / 3)
                                                .arg(block.mesh->indices.size() / 3));
        mute(info);
    }
    addParams(body_, type.params, block.values, true, [this](int k, double v) { emit valueEdited(k, v); });
    addModifiers(body_, block);

    setCollapsed(collapsed_);
}

void BlockCard::setCollapsed(bool collapsed) {
    collapsed_ = collapsed;
    body_->setVisible(!collapsed);
    toggle_->setText(collapsed ? QStringLiteral("\u25B8") : QStringLiteral("\u25BE"));
    toggle_->setToolTip(collapsed ? QStringLiteral("Buka") : QStringLiteral("Ciutkan"));
}

void BlockCard::addParams(ui::View* body, const std::vector<cad::ParamDesc>& params,
                          const std::vector<double>& values, bool showGroups, const EditFn& onEdit) {
    const int count = static_cast<int>(params.size());
    int i = 0;
    while (i < count) {
        const std::string group = params[static_cast<std::size_t>(i)].group;
        if (showGroups) {
            auto* caption = body->emplace<QLabel>(QString::fromStdString(group));
            QFont font = caption->font();
            font.setPointSizeF(font.pointSizeF() * 0.9);
            caption->setFont(font);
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

void BlockCard::addModifiers(ui::View* body, const cad::Block& block) {
    auto* caption = body->emplace<QLabel>(QStringLiteral("Modifier"));
    QFont font = caption->font();
    font.setPointSizeF(font.pointSizeF() * 0.9);
    caption->setFont(font);
    mute(caption);

    auto* row = body->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);
    auto* rowLabel = row->emplace<QLabel>(QStringLiteral("Modifier"));
    rowLabel->setMinimumWidth(kRowLabelWidth);

    auto* add = new QToolButton;
    add->setObjectName(QStringLiteral("addModifier"));
    add->setText(QStringLiteral("+ Tambah"));
    add->setToolTip(QStringLiteral("Tambah modifier"));
    add->setCursor(Qt::PointingHandCursor);
    add->setPopupMode(QToolButton::InstantPopup);
    add->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
    auto* menu = new QMenu(add);
    for (const cad::ModifierType& type : cad::modifierTypes()) {
        const QString id = QString::fromStdString(type.id);
        QAction* action = menu->addAction(QString::fromStdString(type.label));
        connect(action, &QAction::triggered, this, [this, id] { emit modifierAddRequested(id); });
    }
    if (cad::modifierTypes().empty())
        menu->addAction(QStringLiteral("Belum ada"))->setEnabled(false);
    add->setMenu(menu);
    row->add(add);
    row->addStretch();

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

        auto* header = entry->emplace<ui::View>(Orientation::Horizontal);
        header->setPadding(0);
        auto* title = header->emplace<QLabel>(QString::fromStdString(type->label));
        QFont titleFont = title->font();
        titleFont.setBold(true);
        title->setFont(titleFont);
        header->addStretch();
        auto* remove = new QToolButton;
        remove->setObjectName(QStringLiteral("removeModifier"));
        remove->setText(QStringLiteral("\u00D7"));
        remove->setToolTip(QStringLiteral("Hapus modifier"));
        remove->setAutoRaise(true);
        remove->setCursor(Qt::PointingHandCursor);
        header->add(remove);
        connect(remove, &QToolButton::clicked, this, [this, index] { emit modifierRemoveRequested(index); });

        addParams(entry, type->params, modifier.values, false,
                  [this, index](int k, double v) { emit modifierValueEdited(index, k, v); });
    }
}

void BlockCard::addRow(ui::View* body, const std::vector<cad::ParamDesc>& params, const std::vector<double>& values,
                       int begin, int end, const EditFn& onEdit) {
    auto* row = body->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);

    auto* rowLabel = row->emplace<QLabel>(QString::fromStdString(params[static_cast<std::size_t>(begin)].row));
    rowLabel->setMinimumWidth(kRowLabelWidth);

    const bool multiple = end - begin > 1;
    for (int k = begin; k < end; ++k) {
        const cad::ParamDesc& param = params[static_cast<std::size_t>(k)];

        if (multiple) {
            auto* axis = row->emplace<QLabel>(QString::fromStdString(param.label));
            mute(axis);
        }

        auto* field = new ui::NumberField(param.kind == cad::ParamKind::Int ? ui::NumberField::Kind::Int
                                                                            : ui::NumberField::Kind::Float);
        field->setRange(param.min, param.max);
        if (static_cast<std::size_t>(k) < values.size())
            field->setValue(values[static_cast<std::size_t>(k)]);
        field->setToolTip(QStringLiteral("%1 (%2 sampai %3)")
                              .arg(QString::fromStdString(param.label),
                                   ui::NumberField::format(param.min, field->kind()),
                                   ui::NumberField::format(param.max, field->kind())));
        row->add(field, 1);
        connect(field, &ui::NumberField::valueChanged, this, [onEdit, k](double v) { onEdit(k, v); });
    }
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
