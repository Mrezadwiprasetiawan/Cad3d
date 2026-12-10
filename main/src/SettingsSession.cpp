#include <app/SettingsSession.h>

#include <app/Language.h>

#include <ui/ChoiceField.h>
#include <ui/Theme.h>
#include <ui/View.h>

#include <QFont>
#include <QLabel>
#include <QScrollArea>
#include <QShortcut>
#include <QToolButton>

namespace app {

namespace {

constexpr int kContentWidth = 560;

ui::View* addSection(ui::View* parent, QLabel*& title) {
    auto* section = parent->emplace<ui::View>(ui::View::Orientation::Vertical);
    section->setPadding(0);
    section->setSpacing(6);
    title = section->emplace<QLabel>(QString());
    QFont font = title->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.15);
    title->setFont(font);
    return section;
}

}  // namespace

SettingsSession::SettingsSession(QObject* parent) : ui::Session(parent) {
    view()->setOrientation(ui::View::Orientation::Vertical);
    view()->setPadding(0);
    view()->setSpacing(0);

    auto* header = view()->emplace<ui::View>(ui::View::Orientation::Horizontal);
    header->setSpacing(10);
    back_ = new QToolButton;
    back_->setObjectName(QStringLiteral("back"));
    back_->setAutoRaise(true);
    back_->setCursor(Qt::PointingHandCursor);
    header->add(back_);
    title_ = header->emplace<QLabel>(QString());
    QFont font = title_->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.3);
    title_->setFont(font);
    header->addStretch();
    connect(back_, &QToolButton::clicked, this, [this] { finish(); });

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new ui::View(ui::View::Orientation::Vertical);
    page->setPadding(20);
    page->setSpacing(24);
    page->setMaximumWidth(kContentWidth + 40);
    scroll->setWidget(page);
    view()->add(scroll, 1);

    ui::View* language = addSection(page, languageTitle_);
    languageHint_ = language->emplace<QLabel>(QString());
    languageHint_->setWordWrap(true);
    languageHint_->setEnabled(false);
    languageChoice_ = new ui::ChoiceField;
    languageChoice_->setObjectName(QStringLiteral("languageChoice"));
    language->add(languageChoice_);
    page->addStretch();

    connect(languageChoice_, &ui::ChoiceField::indexChanged, this, [this](int index) {
        if (index >= 0 && index < languageIds_.size())
            Language::instance().select(languageIds_[index]);
    });
    connect(&Language::instance(), &Language::changed, this, [this] {
        retranslate();
        refreshLanguages();
    });
    connect(&Language::instance(), &Language::loadingChanged, this, [this](bool loading) { view()->setBusy(loading); });

    auto* escape = new QShortcut(Qt::Key_Escape, view());
    connect(escape, &QShortcut::activated, this, [this] { finish(); });

    retranslate();
    refreshLanguages();
    view()->setBusy(Language::instance().isLoading());
}

void SettingsSession::retranslate() {
    back_->setText(QStringLiteral("← ") + translate("settings.back"));
    title_->setText(translate("tab.settings"));
    languageTitle_->setText(translate("settings.language"));
    languageHint_->setText(translate("settings.language.hint"));
}

void SettingsSession::refreshLanguages() {
    const Language& language = Language::instance();
    languageIds_.clear();
    QStringList names;
    int current = -1;
    for (const lang::Registry::Entry& entry : language.registry().entries()) {
        const QString id = QString::fromStdString(entry.info.id);
        if (id == language.currentId())
            current = static_cast<int>(names.size());
        languageIds_ << id;
        names << QString::fromStdString(entry.info.name);
    }
    languageChoice_->setChoices(names);
    languageChoice_->setIndex(current < 0 ? 0 : current);
}

}  // namespace app
