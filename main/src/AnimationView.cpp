#include <app/AnimationView.h>

#include <app/FontSettings.h>
#include <app/GeometryView.h>
#include <app/Language.h>
#include <app/TimelineBar.h>

#include <ui/ChoiceField.h>
#include <ui/FontStyle.h>
#include <ui/NumberField.h>
#include <ui/Theme.h>

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <cmath>

namespace app {

namespace {

QString key(const char* prefix, int id, int a = 0, int b = 0) {
    return QStringLiteral("%1:%2:%3:%4").arg(QLatin1String(prefix)).arg(id).arg(a).arg(b);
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

AnimationView::AnimationView(GeometryView* source, QWidget* parent)
    : ui::View(Orientation::Vertical, parent), source_(source) {
    setPadding(0);
    caption_ = emplace<QLabel>();

    auto* timeRow = emplace<ui::View>(Orientation::Horizontal);
    timeRow->setPadding(0);
    timeRow->setSpacing(4);
    firstButton_ = flatButton(QStringLiteral("\u23EE"), QStringLiteral("firstFrame"));
    prevKeyButton_ = flatButton(QStringLiteral("\u23EA"), QStringLiteral("prevKey"));
    playButton_ = flatButton(QStringLiteral("\u25B6"), QStringLiteral("play"));
    nextKeyButton_ = flatButton(QStringLiteral("\u23E9"), QStringLiteral("nextKey"));
    for (QToolButton* button : {firstButton_, prevKeyButton_, playButton_, nextKeyButton_})
        timeRow->add(button);
    timeRow->emplace<QLabel>(QString())->setObjectName(QStringLiteral("frameLabel"));
    frameField_ = new ui::NumberField(ui::NumberField::Kind::Int);
    frameField_->setObjectName(QStringLiteral("frameField"));
    timeRow->add(frameField_, 1);
    timeRow->emplace<QLabel>(QString())->setObjectName(QStringLiteral("endLabel"));
    framesField_ = new ui::NumberField(ui::NumberField::Kind::Int);
    framesField_->setObjectName(QStringLiteral("framesField"));
    framesField_->setRange(1, 100000);
    timeRow->add(framesField_, 1);

    auto* fpsRow = emplace<ui::View>(Orientation::Horizontal);
    fpsRow->setPadding(0);
    fpsRow->setSpacing(4);
    fpsRow->emplace<QLabel>(QString())->setObjectName(QStringLiteral("fpsLabel"));
    fpsField_ = new ui::NumberField(ui::NumberField::Kind::Float);
    fpsField_->setObjectName(QStringLiteral("fpsField"));
    fpsField_->setRange(1, 240);
    fpsRow->add(fpsField_, 1);
    loopCheck_ = new QCheckBox;
    loopCheck_->setObjectName(QStringLiteral("loopCheck"));
    fpsRow->add(loopCheck_);

    timeline_ = new TimelineBar;
    timeline_->setObjectName(QStringLiteral("timeline"));
    add(timeline_);

    auto* toolRow = emplace<ui::View>(Orientation::Horizontal);
    toolRow->setPadding(0);
    toolRow->setSpacing(4);
    addRoot_ = new QToolButton;
    addRoot_->setObjectName(QStringLiteral("addRoot"));
    addChild_ = new QToolButton;
    addChild_->setObjectName(QStringLiteral("addChildBone"));
    for (QToolButton* button : {addRoot_, addChild_}) {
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

    timer_ = new QTimer(this);
    timer_->setInterval(16);
    timer_->setTimerType(Qt::PreciseTimer);
    connect(timer_, &QTimer::timeout, this, &AnimationView::tick);

    connect(playButton_, &QToolButton::clicked, this, &AnimationView::togglePlay);
    connect(firstButton_, &QToolButton::clicked, this, [this] {
        pause();
        setFrame(0);
    });
    connect(prevKeyButton_, &QToolButton::clicked, this, [this] { jumpKey(-1); });
    connect(nextKeyButton_, &QToolButton::clicked, this, [this] { jumpKey(1); });
    connect(addRoot_, &QToolButton::clicked, this, [this] { addBone(false); });
    connect(addChild_, &QToolButton::clicked, this, [this] { addBone(true); });
    connect(timeline_, &TimelineBar::frameRequested, this, [this](int frame) {
        pause();
        setFrame(frame);
    });
    connect(frameField_, &ui::NumberField::valueChanged, this, [this](double value) {
        pause();
        setFrame(value);
    });
    connect(framesField_, &ui::NumberField::valueChanged, this, [this](double value) {
        edit([value](cad::Animation& a) { a.frames = static_cast<int>(value); }, QStringLiteral("frames"));
        frameField_->setRange(0, value);
        timeline_->setFrames(static_cast<int>(value));
        if (frame_ > value)
            setFrame(value);
    });
    connect(fpsField_, &ui::NumberField::valueChanged, this,
            [this](double value) { edit([value](cad::Animation& a) { a.fps = value; }, QStringLiteral("fps")); });
    connect(loopCheck_, &QCheckBox::toggled, this,
            [this](bool on) { edit([on](cad::Animation& a) { a.loop = on; }, {}); });

    connect(source_, &GeometryView::animationChanged, this, [this] {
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
    refresh();
}

const cad::Animation& AnimationView::animation() const {
    return source_->animation();
}

int AnimationView::selectedIndex() const {
    return selected_ == 0 ? -1 : cad::boneIndex(animation(), selected_);
}

int AnimationView::roundedFrame() const {
    return static_cast<int>(std::lround(frame_));
}

void AnimationView::retranslate() {
    caption_->setText(translate("anim.caption"));
    findChild<QLabel*>(QStringLiteral("frameLabel"))->setText(translate("anim.frame"));
    findChild<QLabel*>(QStringLiteral("endLabel"))->setText(translate("anim.end"));
    findChild<QLabel*>(QStringLiteral("fpsLabel"))->setText(translate("anim.fps"));
    loopCheck_->setText(translate("anim.loop"));
    playButton_->setToolTip(translate("anim.play.tooltip"));
    firstButton_->setToolTip(translate("anim.first.tooltip"));
    prevKeyButton_->setToolTip(translate("anim.prevKey.tooltip"));
    nextKeyButton_->setToolTip(translate("anim.nextKey.tooltip"));
    addRoot_->setText(translate("anim.addRoot"));
    addChild_->setText(translate("anim.addChild"));
}

void AnimationView::applyTheme() {
    const ui::Theme& theme = ui::Theme::current();
    muted(caption_);
    QPalette palette = status_->palette();
    palette.setColor(QPalette::WindowText, statusError_ ? theme.danger : theme.textMuted);
    status_->setPalette(palette);
}

bool AnimationView::event(QEvent* event) {
    if (event->type() == ui::Theme::changedEventType())
        applyTheme();
    return ui::View::event(event);
}

void AnimationView::setStatus(const QString& text, bool error) {
    statusError_ = error;
    status_->setText(text);
    applyTheme();
}

void AnimationView::edit(const std::function<void(cad::Animation&)>& change, const QString& coalesceKey) {
    cad::Animation copy = animation();
    change(copy);
    selfEdit_ = true;
    source_->setAnimation(std::move(copy), coalesceKey);
    selfEdit_ = false;
    updatePose();
    updateTimeline();
}

void AnimationView::refresh() {
    const cad::Animation& a = animation();
    if (selected_ != 0 && !cad::findBone(a, selected_))
        selected_ = 0;
    if (frame_ > a.frames)
        frame_ = a.frames;
    framesField_->setValue(a.frames);
    frameField_->setRange(0, a.frames);
    frameField_->setValue(std::lround(frame_));
    fpsField_->setValue(a.fps);
    {
        const QSignalBlocker blocker(loopCheck_);
        loopCheck_->setChecked(a.loop);
    }
    timeline_->setFrames(a.frames);
    timeline_->setCurrent(frame_);
    rebuild();
    updatePose();
    updateTimeline();
}

void AnimationView::scheduleRebuild() {
    if (rebuildPending_)
        return;
    rebuildPending_ = true;
    QTimer::singleShot(0, this, [this] {
        rebuildPending_ = false;
        rebuild();
    });
}

void AnimationView::updatePose() {
    pose_ = cad::evaluatePose(animation(), frame_);
    deltas_ = cad::boneDeltas(animation(), frame_);
    addChild_->setEnabled(selected_ != 0);
    emit poseChanged();
}

void AnimationView::updateTimeline() {
    std::vector<double> selectedKeys, otherKeys;
    for (const cad::Bone& bone : animation().bones)
        for (const cad::Keyframe& k : bone.keys)
            (bone.id == selected_ ? selectedKeys : otherKeys).push_back(k.frame);
    timeline_->setKeys(std::move(selectedKeys), std::move(otherKeys));
}

void AnimationView::setFrame(double frame) {
    frame_ = std::clamp(frame, 0.0, static_cast<double>(animation().frames));
    if (!frameField_->hasFocus())
        frameField_->setValue(std::lround(frame_));
    timeline_->setCurrent(frame_);
    refreshPoseFields();
    updatePose();
}

void AnimationView::play() {
    if (playing_)
        return;
    const cad::Animation& a = animation();
    if (frame_ >= a.frames)
        frame_ = 0.0;
    playStart_ = frame_;
    clock_.restart();
    playing_ = true;
    playButton_->setText(QStringLiteral("⏸"));
    timer_->start();
}

void AnimationView::pause() {
    if (!playing_)
        return;
    timer_->stop();
    playing_ = false;
    playButton_->setText(QStringLiteral("▶"));
    setFrame(std::round(frame_));
}

void AnimationView::togglePlay() {
    if (playing_)
        pause();
    else
        play();
}

void AnimationView::tick() {
    const cad::Animation& a = animation();
    double t = playStart_ + static_cast<double>(clock_.elapsed()) * a.fps / 1000.0;
    if (t >= a.frames) {
        if (a.loop) {
            t = std::fmod(t, static_cast<double>(a.frames));
            playStart_ = t;
            clock_.restart();
        } else {
            setFrame(a.frames);
            pause();
            return;
        }
    }
    setFrame(t);
}

void AnimationView::selectBone(int id) {
    if (id != 0 && !cad::findBone(animation(), id))
        return;
    if (id == selected_)
        return;
    selected_ = id;
    scheduleRebuild();
    updatePose();
    updateTimeline();
}

int AnimationView::addBone(bool asChild) {
    const int parent = asChild ? selected_ : 0;
    if (asChild && parent == 0) {
        setStatus(translate("anim.status.noBone"), true);
        return 0;
    }
    if (static_cast<int>(animation().bones.size()) >= cad::kMaxBones) {
        setStatus(translate("anim.status.tooMany"), true);
        return 0;
    }
    int created = 0;
    edit([&](cad::Animation& a) { created = cad::addBone(a, parent); }, {});
    if (created == 0)
        return 0;
    selected_ = created;
    scheduleRebuild();
    updatePose();
    updateTimeline();
    setStatus(translate("anim.status.boneAdded", {QString::number(created)}), false);
    return created;
}

bool AnimationView::removeSelectedBone() {
    if (selected_ == 0) {
        setStatus(translate("anim.status.noBone"), true);
        return false;
    }
    const int id = selected_;
    edit([id](cad::Animation& a) { cad::removeBone(a, id); }, {});
    if (!cad::findBone(animation(), selected_))
        selected_ = 0;
    scheduleRebuild();
    updatePose();
    updateTimeline();
    return true;
}

bool AnimationView::addKey() {
    const cad::Bone* bone = selected_ != 0 ? cad::findBone(animation(), selected_) : nullptr;
    if (!bone) {
        setStatus(translate("anim.status.noBone"), true);
        return false;
    }
    const int id = bone->id;
    const double f = roundedFrame();
    edit(
        [id, f](cad::Animation& a) {
            cad::Bone* b = cad::findBone(a, id);
            if (!b)
                return;
            cad::Keyframe k;
            k.frame = f;
            k.pose = cad::sampleBone(*b, f);
            if (const cad::Keyframe* existing = cad::findKey(*b, f))
                k.interpolation = existing->interpolation;
            cad::setKey(*b, k);
        },
        {});
    rebuildKeys();
    return true;
}

bool AnimationView::removeKey() {
    const cad::Bone* bone = selected_ != 0 ? cad::findBone(animation(), selected_) : nullptr;
    if (!bone) {
        setStatus(translate("anim.status.noBone"), true);
        return false;
    }
    const int id = bone->id;
    const double f = roundedFrame();
    if (!cad::findKey(*bone, f)) {
        setStatus(translate("anim.status.noKey", {QString::number(roundedFrame())}), true);
        return false;
    }
    edit([id, f](cad::Animation& a) {
        if (cad::Bone* b = cad::findBone(a, id))
            cad::removeKey(*b, f);
    }, {});
    QTimer::singleShot(0, this, [this] { rebuildKeys(); });
    refreshPoseFields();
    return true;
}

void AnimationView::jumpKey(int direction) {
    const cad::Bone* bone = selected_ != 0 ? cad::findBone(animation(), selected_) : nullptr;
    if (!bone) {
        setStatus(translate("anim.status.noBone"), true);
        return;
    }
    const double current = roundedFrame();
    const cad::Keyframe* target = nullptr;
    for (const cad::Keyframe& k : bone->keys) {
        if (direction > 0 && k.frame > current + 1e-9) {
            target = &k;
            break;
        }
        if (direction < 0 && k.frame < current - 1e-9)
            target = &k;
    }
    if (!target)
        return;
    pause();
    setFrame(target->frame);
}

std::array<ui::NumberField*, 3> AnimationView::addTriple(ui::View* parent, const QString& label,
                                                         const std::array<double, 3>& values, double min, double max,
                                                         const std::function<void(int, double)>& onEdit,
                                                         const QString& objectPrefix) {
    auto* row = parent->emplace<ui::View>(Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(4);
    auto* text = row->emplace<QLabel>(label);
    text->setMinimumWidth(fontMetrics().horizontalAdvance(QLatin1Char('M')) * 7);
    std::array<ui::NumberField*, 3> fields{};
    for (int axis = 0; axis < 3; ++axis) {
        auto* field = new ui::NumberField(ui::NumberField::Kind::Float);
        field->setObjectName(objectPrefix + QString::number(axis));
        field->setRange(min, max);
        field->setValue(values[static_cast<std::size_t>(axis)]);
        row->add(field, 1);
        connect(field, &ui::NumberField::valueChanged, this, [onEdit, axis](double value) { onEdit(axis, value); });
        fields[static_cast<std::size_t>(axis)] = field;
    }
    return fields;
}

void AnimationView::rebuild() {
    poseFields_ = {};
    poseTitle_ = nullptr;
    keysBox_ = nullptr;
    selectButtons_.clear();
    const int scrollValue = scroll_->verticalScrollBar()->value();

    auto* fresh = new ui::View(Orientation::Vertical);
    fresh->setPadding(0);
    fresh->setSpacing(4);

    const cad::Animation& a = animation();
    if (a.bones.empty()) {
        auto* hint = fresh->emplace<QLabel>(translate("anim.hint"));
        hint->setWordWrap(true);
        muted(hint);
    } else {
        const auto walk = [&](auto&& self, int parent, int depth) -> void {
            for (const cad::Bone& bone : a.bones)
                if (bone.parent == parent) {
                    addBoneCard(fresh, bone, depth);
                    self(self, bone.id, depth + 1);
                }
        };
        walk(walk, 0, 0);
    }
    fresh->addStretch();

    QWidget* old = scroll_->takeWidget();
    scroll_->setWidget(fresh);
    cards_ = fresh;
    if (old) {
        old->hide();
        old->deleteLater();
    }
    QTimer::singleShot(0, scroll_, [scroll = scroll_, scrollValue] { scroll->verticalScrollBar()->setValue(scrollValue); });
    refreshPoseFields();
}

void AnimationView::addBoneCard(ui::View* parent, const cad::Bone& bone, int depth) {
    const int id = bone.id;
    const bool selected = id == selected_;
    auto* card = parent->emplace<ui::View>(Orientation::Vertical);
    card->setPadding(0);
    card->setSpacing(4);

    auto* header = card->emplace<ui::View>(Orientation::Horizontal);
    header->setPadding(0);
    header->setSpacing(4);
    header->addSpacing(depth * 16);
    auto* select = new QPushButton(QString::fromStdString(bone.name));
    select->setObjectName(QStringLiteral("boneSelect"));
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
    selectButtons_[id] = select;
    connect(select, &QPushButton::clicked, this, [this, id] { selectBone(id); });
    auto* remove = flatButton(QStringLiteral("×"), QStringLiteral("boneRemove"), translate("anim.bone.remove"));
    header->add(remove);
    connect(remove, &QToolButton::clicked, this, [this, id] {
        selectBone(id);
        removeSelectedBone();
    });
    if (!selected)
        return;

    auto* wrap = card->emplace<ui::View>(Orientation::Horizontal);
    wrap->setPadding(0);
    wrap->setSpacing(0);
    wrap->addSpacing(depth * 16 + 8);
    auto* body = new ui::View(Orientation::Vertical);
    body->setPadding(0);
    body->setSpacing(4);
    wrap->add(body, 1);

    const int labelWidth = fontMetrics().horizontalAdvance(QLatin1Char('M')) * 7;

    auto* nameRow = body->emplace<ui::View>(Orientation::Horizontal);
    nameRow->setPadding(0);
    nameRow->setSpacing(4);
    nameRow->emplace<QLabel>(translate("anim.bone.name"))->setMinimumWidth(labelWidth);
    auto* name = new QLineEdit(QString::fromStdString(bone.name));
    name->setObjectName(QStringLiteral("boneName"));
    nameRow->add(name, 1);
    connect(name, &QLineEdit::textEdited, this, [this, id, select](const QString& text) {
        edit([id, text](cad::Animation& a) {
            if (cad::Bone* b = cad::findBone(a, id))
                b->name = text.toStdString();
        }, key("name", id));
        select->setText(text);
    });

    auto* parentRow = body->emplace<ui::View>(Orientation::Horizontal);
    parentRow->setPadding(0);
    parentRow->setSpacing(4);
    parentRow->emplace<QLabel>(translate("anim.bone.parent"))->setMinimumWidth(labelWidth);
    auto* parentChoice = new ui::ChoiceField;
    parentChoice->setObjectName(QStringLiteral("boneParent"));
    QStringList choices{translate("anim.bone.parent.none")};
    std::vector<int> ids{0};
    int current = 0;
    for (const cad::Bone& other : animation().bones) {
        if (other.id == id || cad::isDescendant(animation(), id, other.id))
            continue;
        if (other.id == bone.parent)
            current = static_cast<int>(ids.size());
        ids.push_back(other.id);
        choices << QString::fromStdString(other.name);
    }
    parentChoice->setChoices(choices);
    parentChoice->setIndex(current);
    parentRow->add(parentChoice, 1);
    connect(parentChoice, &ui::ChoiceField::indexChanged, this, [this, id, ids](int index) {
        if (index < 0 || index >= static_cast<int>(ids.size()))
            return;
        const int parentId = ids[static_cast<std::size_t>(index)];
        edit([id, parentId](cad::Animation& a) { cad::setBoneParent(a, id, parentId); }, {});
        scheduleRebuild();
    });

    auto* restTitle = body->emplace<QLabel>(translate("anim.bone.rest"));
    muted(restTitle);
    addTriple(body, translate("anim.position"), bone.restPosition, -1e6, 1e6,
              [this, id](int axis, double v) {
                  edit([=](cad::Animation& a) {
                      if (cad::Bone* b = cad::findBone(a, id))
                          b->restPosition[static_cast<std::size_t>(axis)] = v;
                  }, key("restPos", id, axis));
              },
              QStringLiteral("restPos"));
    addTriple(body, translate("anim.rotation"), bone.restRotation, -3600, 3600,
              [this, id](int axis, double v) {
                  edit([=](cad::Animation& a) {
                      if (cad::Bone* b = cad::findBone(a, id))
                          b->restRotation[static_cast<std::size_t>(axis)] = v;
                  }, key("restRot", id, axis));
              },
              QStringLiteral("restRot"));
    auto* lengthRow = body->emplace<ui::View>(Orientation::Horizontal);
    lengthRow->setPadding(0);
    lengthRow->setSpacing(4);
    lengthRow->emplace<QLabel>(translate("anim.bone.length"))->setMinimumWidth(labelWidth);
    auto* length = new ui::NumberField(ui::NumberField::Kind::Float);
    length->setObjectName(QStringLiteral("boneLength"));
    length->setRange(0.001, 1e6);
    length->setValue(bone.length);
    lengthRow->add(length, 1);
    connect(length, &ui::NumberField::valueChanged, this, [this, id](double v) {
        edit([=](cad::Animation& a) {
            if (cad::Bone* b = cad::findBone(a, id))
                b->length = v;
        }, key("length", id));
    });

    poseTitle_ = body->emplace<QLabel>(QString());
    muted(poseTitle_);
    const auto poseEdit = [this](int kind) {
        return [this, kind](int axis, double v) {
            const int boneId = selected_;
            const double f = roundedFrame();
            const std::size_t before = [&] {
                const cad::Bone* b = cad::findBone(animation(), boneId);
                return b ? b->keys.size() : std::size_t{0};
            }();
            edit([=](cad::Animation& a) {
                cad::Bone* b = cad::findBone(a, boneId);
                if (!b)
                    return;
                cad::Keyframe k;
                k.frame = f;
                k.pose = cad::sampleBone(*b, f);
                if (const cad::Keyframe* existing = cad::findKey(*b, f))
                    k.interpolation = existing->interpolation;
                std::array<double, 3>& target = kind == 0 ? k.pose.position : kind == 1 ? k.pose.rotation : k.pose.scale;
                target[static_cast<std::size_t>(axis)] = v;
                cad::setKey(*b, k);
            }, key("pose", boneId, kind * 3 + axis, static_cast<int>(f)));
            const cad::Bone* after = cad::findBone(animation(), boneId);
            if (after && after->keys.size() != before)
                rebuildKeys();
        };
    };
    const cad::BonePose rest = cad::sampleBone(bone, frame_);
    poseFields_[0] = addTriple(body, translate("anim.position"), rest.position, -1e6, 1e6, poseEdit(0), QStringLiteral("posePos"));
    poseFields_[1] = addTriple(body, translate("anim.rotation"), rest.rotation, -3600, 3600, poseEdit(1), QStringLiteral("poseRot"));
    poseFields_[2] = addTriple(body, translate("anim.scale"), rest.scale, -1e6, 1e6, poseEdit(2), QStringLiteral("poseScale"));

    auto* keyRow = body->emplace<ui::View>(Orientation::Horizontal);
    keyRow->setPadding(0);
    keyRow->setSpacing(4);
    auto* keyAdd = new QToolButton;
    keyAdd->setObjectName(QStringLiteral("keyAdd"));
    keyAdd->setText(translate("anim.key.add"));
    keyAdd->setCursor(Qt::PointingHandCursor);
    auto* keyRemove = new QToolButton;
    keyRemove->setObjectName(QStringLiteral("keyRemove"));
    keyRemove->setText(translate("anim.key.remove"));
    keyRemove->setCursor(Qt::PointingHandCursor);
    keyRow->add(keyAdd);
    keyRow->add(keyRemove);
    keyRow->addStretch();
    connect(keyAdd, &QToolButton::clicked, this, [this] { addKey(); });
    connect(keyRemove, &QToolButton::clicked, this, [this] { removeKey(); });

    keysBox_ = body->emplace<ui::View>(Orientation::Vertical);
    keysBox_->setPadding(0);
    keysBox_->setSpacing(2);
    rebuildKeys();
}

void AnimationView::rebuildKeys() {
    if (!keysBox_)
        return;
    keysBox_->clear();
    const cad::Bone* bone = selected_ != 0 ? cad::findBone(animation(), selected_) : nullptr;
    if (!bone)
        return;
    auto* title = keysBox_->emplace<QLabel>(translate("anim.keys", {QString::number(bone->keys.size())}));
    muted(title);
    const int id = bone->id;
    for (const cad::Keyframe& k : bone->keys) {
        const double frame = k.frame;
        auto* row = keysBox_->emplace<ui::View>(Orientation::Horizontal);
        row->setPadding(0);
        row->setSpacing(4);
        auto* go = flatButton(translate("anim.key.frame", {ui::NumberField::format(frame, ui::NumberField::Kind::Float)}),
                              QStringLiteral("keyGoto"));
        go->setToolButtonStyle(Qt::ToolButtonTextOnly);
        row->add(go, 1);
        connect(go, &QToolButton::clicked, this, [this, frame] {
            pause();
            setFrame(frame);
        });
        auto* interp = new ui::ChoiceField;
        interp->setObjectName(QStringLiteral("keyInterp"));
        interp->setChoices({translate("anim.interp.linear"), translate("anim.interp.constant"), translate("anim.interp.smooth")});
        interp->setIndex(static_cast<int>(k.interpolation));
        row->add(interp);
        connect(interp, &ui::ChoiceField::indexChanged, this, [this, id, frame](int index) {
            edit([=](cad::Animation& a) {
                cad::Bone* b = cad::findBone(a, id);
                if (!b)
                    return;
                if (const cad::Keyframe* existing = cad::findKey(*b, frame)) {
                    cad::Keyframe changed = *existing;
                    changed.interpolation = static_cast<cad::Interpolation>(std::clamp(index, 0, 2));
                    cad::setKey(*b, changed);
                }
            }, {});
        });
        auto* del = flatButton(QStringLiteral("×"), QStringLiteral("keyDelete"));
        row->add(del);
        connect(del, &QToolButton::clicked, this, [this, id, frame] {
            edit([=](cad::Animation& a) {
                if (cad::Bone* b = cad::findBone(a, id))
                    cad::removeKey(*b, frame);
            }, {});
            QTimer::singleShot(0, this, [this] { rebuildKeys(); });
            refreshPoseFields();
        });
    }
}

void AnimationView::refreshPoseFields() {
    if (!poseFields_[0][0])
        return;
    const cad::Bone* bone = selected_ != 0 ? cad::findBone(animation(), selected_) : nullptr;
    if (!bone)
        return;
    const cad::BonePose pose = cad::sampleBone(*bone, frame_);
    const std::array<const std::array<double, 3>*, 3> values{&pose.position, &pose.rotation, &pose.scale};
    for (std::size_t kind = 0; kind < 3; ++kind)
        for (std::size_t axis = 0; axis < 3; ++axis)
            if (!poseFields_[kind][axis]->hasFocus())
                poseFields_[kind][axis]->setValue((*values[kind])[axis]);
    if (poseTitle_)
        poseTitle_->setText(translate("anim.pose", {QString::number(roundedFrame())}));
}

}  // namespace app
