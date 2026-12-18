#include <app/SceneView.h>

#include <app/FontSettings.h>
#include <app/GeometryView.h>
#include <app/Language.h>

#include <ui/ChoiceField.h>
#include <ui/NumberField.h>
#include <ui/Theme.h>

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>

#include <algorithm>

namespace app {

namespace {

QString key(const char* prefix, int id, int a = 0) {
    return QStringLiteral("scene:%1:%2:%3").arg(QLatin1String(prefix)).arg(id).arg(a);
}

void muted(QWidget* widget) {
    QPalette palette = widget->palette();
    palette.setColor(QPalette::WindowText, ui::Theme::current().textMuted);
    widget->setPalette(palette);
}

QToolButton* flatButton(const QString& text, const QString& objectName, const QString& tooltip = {}) {
    auto* button = new QToolButton;
    button->setObjectName(objectName);
    button->setText(text);
    button->setToolTip(tooltip);
    button->setAutoRaise(true);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

}  // namespace

SceneView::SceneView(GeometryView* source, QWidget* parent) : ui::View(Orientation::Vertical, parent), source_(source) {
    setPadding(0);
    caption_ = emplace<QLabel>();

    auto* toolRow = emplace<ui::View>(Orientation::Horizontal);
    toolRow->setPadding(0);
    toolRow->setSpacing(4);
    addCamera_ = new QToolButton;
    addCamera_->setObjectName(QStringLiteral("addCamera"));
    addLight_ = new QToolButton;
    addLight_->setObjectName(QStringLiteral("addLight"));
    addLight_->setPopupMode(QToolButton::InstantPopup);
    addLight_->setMenu(new QMenu(addLight_));
    for (QToolButton* button : {addCamera_, addLight_}) {
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setCursor(Qt::PointingHandCursor);
        toolRow->add(button);
    }
    toolRow->addStretch();

    scroll_ = new QScrollArea;
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    add(scroll_, 1);

    status_ = emplace<QLabel>();
    status_->setWordWrap(true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    connect(addCamera_, &QToolButton::clicked, this, [this] { addCamera(); });
    connect(source_, &GeometryView::stageChanged, this, [this] {
        if (!selfEdit_)
            refresh();
    });
    connect(&Language::instance(), &Language::changed, this, [this] {
        retranslate();
        rebuild();
    });
    connect(&FontSettings::instance(), &FontSettings::changed, this, [this] { rebuild(); });

    retranslate();
    applyTheme();
    rebuild();
}

const cad::Stage& SceneView::stage() const {
    return source_->stage();
}

void SceneView::retranslate() {
    caption_->setText(translate("scene.caption"));
    addCamera_->setText(translate("scene.addCamera"));
    addLight_->setText(translate("scene.addLight"));
    QMenu* menu = addLight_->menu();
    menu->clear();
    const std::pair<cad::LightType, const char*> kinds[] = {{cad::LightType::Point, "scene.light.point"},
                                                            {cad::LightType::Directional, "scene.light.directional"},
                                                            {cad::LightType::Spot, "scene.light.spot"}};
    for (const auto& [type, label] : kinds) {
        QAction* action = menu->addAction(translate(label));
        action->setObjectName(QStringLiteral("addLight%1").arg(static_cast<int>(type)));
        connect(action, &QAction::triggered, this, [this, type] { addLight(type); });
    }
}

void SceneView::applyTheme() {
    const ui::Theme& theme = ui::Theme::current();
    muted(caption_);
    QPalette palette = status_->palette();
    palette.setColor(QPalette::WindowText, statusError_ ? theme.danger : theme.textMuted);
    status_->setPalette(palette);
}

bool SceneView::event(QEvent* event) {
    if (event->type() == ui::Theme::changedEventType())
        applyTheme();
    return ui::View::event(event);
}

void SceneView::setStatus(const QString& text, bool error) {
    statusError_ = error;
    status_->setText(text);
    applyTheme();
}

void SceneView::edit(const std::function<void(cad::Stage&)>& change, const QString& coalesceKey) {
    cad::Stage copy = stage();
    change(copy);
    selfEdit_ = true;
    source_->setStage(std::move(copy), coalesceKey);
    selfEdit_ = false;
}

void SceneView::refresh() {
    const cad::Stage& s = stage();
    if (selected_ != 0 && !cad::findCamera(s, selected_) && !cad::findLight(s, selected_))
        selected_ = 0;
    rebuild();
    emit selectionChanged();
}

void SceneView::scheduleRebuild() {
    if (rebuildPending_)
        return;
    rebuildPending_ = true;
    QTimer::singleShot(0, this, [this] {
        rebuildPending_ = false;
        rebuild();
    });
}

void SceneView::selectObject(int id) {
    if (id != 0 && !cad::findCamera(stage(), id) && !cad::findLight(stage(), id))
        return;
    if (id == selected_)
        return;
    selected_ = id;
    scheduleRebuild();
    emit selectionChanged();
}

int SceneView::addCamera() {
    int created = 0;
    edit([&](cad::Stage& s) { created = cad::addCamera(s); }, {});
    if (created == 0) {
        setStatus(translate("scene.status.full"), true);
        return 0;
    }
    selected_ = created;
    scheduleRebuild();
    emit selectionChanged();
    setStatus(translate("scene.status.added", {objectLabel(created, true)}), false);
    return created;
}

int SceneView::addLight(cad::LightType type) {
    int created = 0;
    edit([&](cad::Stage& s) { created = cad::addLight(s, type); }, {});
    if (created == 0) {
        setStatus(translate("scene.status.full"), true);
        return 0;
    }
    selected_ = created;
    scheduleRebuild();
    emit selectionChanged();
    setStatus(translate("scene.status.added", {objectLabel(created, false)}), false);
    return created;
}

bool SceneView::removeSelected() {
    const int id = selected_;
    if (id == 0) {
        setStatus(translate("scene.status.noSelection"), true);
        return false;
    }
    edit([id](cad::Stage& s) {
        if (!cad::removeCamera(s, id))
            cad::removeLight(s, id);
    }, {});
    selected_ = 0;
    scheduleRebuild();
    emit selectionChanged();
    return true;
}

void SceneView::viewThrough(int cameraId) {
    if (!cad::findCamera(stage(), cameraId))
        return;
    if (stage().activeCamera != cameraId)
        edit([cameraId](cad::Stage& s) { s.activeCamera = cameraId; }, {});
    scheduleRebuild();
    emit viewRequested(cameraId);
}

QString SceneView::objectLabel(int id, bool camera) const {
    if (camera) {
        const cad::CameraObject* c = cad::findCamera(stage(), id);
        if (c && !c->name.empty())
            return QString::fromStdString(c->name);
        return translate("scene.camera.default", {QString::number(id)});
    }
    const cad::Light* l = cad::findLight(stage(), id);
    if (l && !l->name.empty())
        return QString::fromStdString(l->name);
    const char* keyName = "scene.light.default.point";
    if (l && l->type == cad::LightType::Directional)
        keyName = "scene.light.default.directional";
    else if (l && l->type == cad::LightType::Spot)
        keyName = "scene.light.default.spot";
    return translate(keyName, {QString::number(id)});
}

ui::NumberField* SceneView::addNumber(ui::View* parent, const QString& label, double value, double min, double max,
                                      bool integer, const std::function<void(double)>& onEdit,
                                      const QString& objectName) {
    auto* row = parent->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);
    auto* text = row->emplace<QLabel>(label);
    text->setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 9);
    auto* field = new ui::NumberField(integer ? ui::NumberField::Kind::Int : ui::NumberField::Kind::Float);
    field->setObjectName(objectName);
    field->setRange(min, max);
    field->setValue(value);
    row->add(field, 1);
    connect(field, &ui::NumberField::valueChanged, this, [onEdit](double v) { onEdit(v); });
    return field;
}

void SceneView::addTriple(ui::View* parent, const QString& label, const std::array<double, 3>& values, double min,
                          double max, const std::function<void(int, double)>& onEdit, const QString& objectPrefix) {
    auto* row = parent->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);
    auto* text = row->emplace<QLabel>(label);
    text->setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 9);
    for (int axis = 0; axis < 3; ++axis) {
        auto* field = new ui::NumberField(ui::NumberField::Kind::Float);
        field->setObjectName(objectPrefix + QString::number(axis));
        field->setRange(min, max);
        field->setValue(values[static_cast<std::size_t>(axis)]);
        row->add(field, 1);
        connect(field, &ui::NumberField::valueChanged, this, [onEdit, axis](double v) { onEdit(axis, v); });
    }
}

void SceneView::rebuild() {
    const int scrollValue = scroll_->verticalScrollBar()->value();
    auto* fresh = new ui::View(Orientation::Vertical);
    fresh->setPadding(0);
    fresh->setSpacing(6);

    const cad::Stage& s = stage();

    auto* ambient = fresh->emplace<ui::View>(Orientation::Vertical);
    ambient->setPadding(0);
    ambient->setSpacing(4);
    auto* title = ambient->emplace<QLabel>(translate("scene.ambient"));
    title->setObjectName(QStringLiteral("ambientTitle"));
    QFont font = title->font();
    font.setBold(true);
    title->setFont(font);
    addTriple(ambient, translate("scene.color"), s.ambientColor, 0.0, 1.0,
              [this](int axis, double v) {
                  edit([axis, v](cad::Stage& st) { st.ambientColor[static_cast<std::size_t>(axis)] = v; },
                       key("ambientColor", 0, axis));
              },
              QStringLiteral("ambientColor"));
    addNumber(ambient, translate("scene.intensity"), s.ambient, 0.0, 10.0, false,
              [this](double v) { edit([v](cad::Stage& st) { st.ambient = v; }, key("ambient", 0)); },
              QStringLiteral("ambient"));

    if (s.cameras.empty() && s.lights.empty()) {
        auto* hint = fresh->emplace<QLabel>(translate("scene.hint"));
        hint->setWordWrap(true);
        muted(hint);
    }
    for (const cad::CameraObject& c : s.cameras)
        addObjectCard(fresh, c.id, true);
    for (const cad::Light& l : s.lights)
        addObjectCard(fresh, l.id, false);
    fresh->addStretch();

    QWidget* old = scroll_->takeWidget();
    scroll_->setWidget(fresh);
    if (old) {
        old->hide();
        old->deleteLater();
    }
    QTimer::singleShot(0, scroll_, [scroll = scroll_, scrollValue] { scroll->verticalScrollBar()->setValue(scrollValue); });
}

void SceneView::addObjectCard(ui::View* parent, int id, bool camera) {
    const bool selected = id == selected_;
    const bool active = camera && stage().activeCamera == id;
    auto* card = parent->emplace<ui::View>(Orientation::Vertical);
    card->setPadding(0);
    card->setSpacing(4);

    auto* header = card->emplace<ui::View>(Orientation::Horizontal);
    header->setPadding(0);
    header->setSpacing(4);
    const QString prefix = camera ? (active ? QStringLiteral("● ") : QStringLiteral("○ ")) : QStringLiteral("☀ ");
    auto* select = new QPushButton(prefix + objectLabel(id, camera));
    select->setObjectName(QStringLiteral("objectSelect"));
    select->setFlat(true);
    select->setCursor(Qt::PointingHandCursor);
    select->setStyleSheet(QStringLiteral("QPushButton { text-align: left; padding: 3px 6px; }"));
    QFont font = select->font();
    font.setBold(selected);
    select->setFont(font);
    if (selected) {
        QPalette palette = select->palette();
        palette.setColor(QPalette::ButtonText, ui::Theme::current().selection);
        select->setPalette(palette);
    }
    header->add(select, 1);
    connect(select, &QPushButton::clicked, this, [this, id] { selectObject(id); });
    if (camera) {
        auto* view = flatButton(translate("scene.camera.view"), QStringLiteral("viewThrough"),
                                translate("scene.camera.view.tooltip"));
        header->add(view);
        connect(view, &QToolButton::clicked, this, [this, id] { viewThrough(id); });
    }
    auto* remove = flatButton(QStringLiteral("×"), QStringLiteral("objectRemove"), translate("scene.remove"));
    header->add(remove);
    connect(remove, &QToolButton::clicked, this, [this, id] {
        selectObject(id);
        removeSelected();
    });
    if (!selected)
        return;

    auto* wrap = card->emplace<ui::View>(Orientation::Horizontal);
    wrap->setPadding(0);
    wrap->setSpacing(0);
    wrap->addSpacing(8);
    auto* body = new ui::View(Orientation::Vertical);
    body->setPadding(0);
    body->setSpacing(4);
    wrap->add(body, 1);

    const std::string name = camera ? cad::findCamera(stage(), id)->name : cad::findLight(stage(), id)->name;
    auto* nameRow = body->emplace<ui::View>(Orientation::Horizontal);
    nameRow->setPadding(0);
    nameRow->setSpacing(4);
    nameRow->emplace<QLabel>(translate("scene.name"))->setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 9);
    auto* nameEdit = new QLineEdit(QString::fromStdString(name));
    nameEdit->setObjectName(QStringLiteral("objectName"));
    nameRow->add(nameEdit, 1);
    connect(nameEdit, &QLineEdit::textEdited, this, [this, id, camera, select](const QString& text) {
        edit([id, camera, text](cad::Stage& s) {
            if (camera) {
                if (cad::CameraObject* c = cad::findCamera(s, id))
                    c->name = text.toStdString();
            } else if (cad::Light* l = cad::findLight(s, id)) {
                l->name = text.toStdString();
            }
        }, key("name", id));
        const QString prefixText = select->text().left(2);
        select->setText(prefixText + (text.isEmpty() ? objectLabel(id, camera) : text));
    });

    if (camera)
        addCameraFields(body, *cad::findCamera(stage(), id));
    else
        addLightFields(body, *cad::findLight(stage(), id));
}

void SceneView::addPlacement(ui::View* body, int id, bool aim, const std::array<double, 3>& position,
                             const std::array<double, 3>& rotation, const std::array<double, 3>& target, int bone,
                             bool camera) {
    const auto change = [this, id, camera](const std::function<void(std::array<double, 3>&, std::array<double, 3>&,
                                                                    std::array<double, 3>&, bool&, int&)>& fn,
                                           const QString& coalesce) {
        edit([id, camera, fn](cad::Stage& s) {
            if (camera) {
                if (cad::CameraObject* c = cad::findCamera(s, id))
                    fn(c->position, c->rotation, c->target, c->aim, c->bone);
            } else if (cad::Light* l = cad::findLight(s, id)) {
                fn(l->position, l->rotation, l->target, l->aim, l->bone);
            }
        }, coalesce);
    };

    addTriple(body, translate("scene.position"), position, -1e6, 1e6,
              [change, id](int axis, double v) {
                  change([axis, v](auto& p, auto&, auto&, bool&, int&) { p[static_cast<std::size_t>(axis)] = v; },
                         key("position", id, axis));
              },
              QStringLiteral("position"));

    auto* aimRow = body->emplace<ui::View>(Orientation::Horizontal);
    aimRow->setPadding(0);
    aimRow->setSpacing(4);
    auto* aimCheck = new QCheckBox(translate("scene.aim"));
    aimCheck->setObjectName(QStringLiteral("aim"));
    aimCheck->setToolTip(translate("scene.aim.tooltip"));
    aimCheck->setChecked(aim);
    aimRow->add(aimCheck);
    aimRow->addStretch();
    connect(aimCheck, &QCheckBox::toggled, this, [this, change](bool on) {
        change([on](auto&, auto&, auto&, bool& a, int&) { a = on; }, {});
        scheduleRebuild();
    });

    if (aim)
        addTriple(body, translate("scene.target"), target, -1e6, 1e6,
                  [change, id](int axis, double v) {
                      change([axis, v](auto&, auto&, auto& t, bool&, int&) { t[static_cast<std::size_t>(axis)] = v; },
                             key("target", id, axis));
                  },
                  QStringLiteral("target"));
    else
        addTriple(body, translate("scene.rotation"), rotation, -36000, 36000,
                  [change, id](int axis, double v) {
                      change([axis, v](auto&, auto& r, auto&, bool&, int&) { r[static_cast<std::size_t>(axis)] = v; },
                             key("rotation", id, axis));
                  },
                  QStringLiteral("rotation"));

    auto* row = body->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);
    row->emplace<QLabel>(translate("scene.follow"))->setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 9);
    auto* choice = new ui::ChoiceField;
    choice->setObjectName(QStringLiteral("follow"));
    QStringList names{translate("card.bone.none")};
    std::vector<int> ids{0};
    int current = 0;
    for (const cad::Bone& b : source_->animation().bones) {
        if (b.id == bone)
            current = static_cast<int>(ids.size());
        ids.push_back(b.id);
        names << QString::fromStdString(b.name);
    }
    if (bone != 0 && current == 0) {
        current = static_cast<int>(ids.size());
        ids.push_back(bone);
        names << translate("card.bone.missing");
    }
    choice->setChoices(names);
    choice->setIndex(current);
    row->add(choice, 1);
    connect(choice, &ui::ChoiceField::indexChanged, this, [change, ids](int i) {
        if (i >= 0 && i < static_cast<int>(ids.size())) {
            const int value = ids[static_cast<std::size_t>(i)];
            change([value](auto&, auto&, auto&, bool&, int& b) { b = value; }, {});
        }
    });
}

void SceneView::addCameraFields(ui::View* body, const cad::CameraObject& camera) {
    const int id = camera.id;
    addPlacement(body, id, camera.aim, camera.position, camera.rotation, camera.target, camera.bone, true);
    const auto set = [this, id](const std::function<void(cad::CameraObject&)>& fn, const QString& coalesce) {
        edit([id, fn](cad::Stage& s) {
            if (cad::CameraObject* c = cad::findCamera(s, id))
                fn(*c);
        }, coalesce);
    };
    addNumber(body, translate("scene.fov"), camera.fov, 1.0, 179.0, false,
              [set, id](double v) { set([v](cad::CameraObject& c) { c.fov = v; }, key("fov", id)); },
              QStringLiteral("fov"));
    addNumber(body, translate("scene.near"), camera.nearClip, 1e-6, 1e6, false,
              [set, id](double v) { set([v](cad::CameraObject& c) { c.nearClip = v; }, key("near", id)); },
              QStringLiteral("near"));
    addNumber(body, translate("scene.far"), camera.farClip, 1e-3, 1e9, false,
              [set, id](double v) { set([v](cad::CameraObject& c) { c.farClip = v; }, key("far", id)); },
              QStringLiteral("far"));
    addNumber(body, translate("scene.width"), camera.width, 1, 16384, true,
              [set, id](double v) { set([v](cad::CameraObject& c) { c.width = static_cast<int>(v); }, key("width", id)); },
              QStringLiteral("width"));
    addNumber(body, translate("scene.height"), camera.height, 1, 16384, true,
              [set, id](double v) { set([v](cad::CameraObject& c) { c.height = static_cast<int>(v); }, key("height", id)); },
              QStringLiteral("height"));
}

void SceneView::addLightFields(ui::View* body, const cad::Light& light) {
    const int id = light.id;
    const auto set = [this, id](const std::function<void(cad::Light&)>& fn, const QString& coalesce) {
        edit([id, fn](cad::Stage& s) {
            if (cad::Light* l = cad::findLight(s, id))
                fn(*l);
        }, coalesce);
    };

    auto* typeRow = body->emplace<ui::View>(Orientation::Horizontal);
    typeRow->setPadding(0);
    typeRow->setSpacing(4);
    typeRow->emplace<QLabel>(translate("scene.type"))->setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 9);
    auto* type = new ui::ChoiceField;
    type->setObjectName(QStringLiteral("lightType"));
    type->setChoices({translate("scene.light.point"), translate("scene.light.directional"), translate("scene.light.spot")});
    type->setIndex(static_cast<int>(light.type));
    typeRow->add(type, 1);
    auto* enabled = new QCheckBox(translate("scene.enabled"));
    enabled->setObjectName(QStringLiteral("enabled"));
    enabled->setChecked(light.enabled);
    typeRow->add(enabled);
    connect(type, &ui::ChoiceField::indexChanged, this, [this, set](int i) {
        if (i < 0 || i > 2)
            return;
        set([i](cad::Light& l) { l.type = static_cast<cad::LightType>(i); }, {});
        scheduleRebuild();
    });
    connect(enabled, &QCheckBox::toggled, this, [set](bool on) { set([on](cad::Light& l) { l.enabled = on; }, {}); });

    addPlacement(body, id, light.aim, light.position, light.rotation, light.target, light.bone, false);

    addTriple(body, translate("scene.color"), light.color, 0.0, 1.0,
              [set, id](int axis, double v) {
                  set([axis, v](cad::Light& l) { l.color[static_cast<std::size_t>(axis)] = v; }, key("color", id, axis));
              },
              QStringLiteral("color"));
    addNumber(body, translate("scene.intensity"), light.intensity, 0.0, 1000.0, false,
              [set, id](double v) { set([v](cad::Light& l) { l.intensity = v; }, key("intensity", id)); },
              QStringLiteral("intensity"));
    if (light.type != cad::LightType::Directional)
        addNumber(body, translate("scene.range"), light.range, 0.0, 1e9, false,
                  [set, id](double v) { set([v](cad::Light& l) { l.range = v; }, key("range", id)); },
                  QStringLiteral("range"));
    if (light.type == cad::LightType::Spot) {
        addNumber(body, translate("scene.spotAngle"), light.spotAngle, 1.0, 180.0, false,
                  [set, id](double v) { set([v](cad::Light& l) { l.spotAngle = v; }, key("spotAngle", id)); },
                  QStringLiteral("spotAngle"));
        addNumber(body, translate("scene.spotBlend"), light.spotBlend, 0.0, 1.0, false,
                  [set, id](double v) { set([v](cad::Light& l) { l.spotBlend = v; }, key("spotBlend", id)); },
                  QStringLiteral("spotBlend"));
    }
}

}  // namespace app
