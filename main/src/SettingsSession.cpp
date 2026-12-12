#include <app/SettingsSession.h>

#include <app/FontSettings.h>
#include <app/HistorySettings.h>
#include <app/Language.h>

#include <ui/ChoiceField.h>
#include <ui/NumberField.h>
#include <ui/FontStyle.h>
#include <ui/Theme.h>
#include <ui/View.h>

#include <QFileDialog>
#include <QFont>
#include <QLabel>
#include <QLineEdit>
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
    ui::applyFontStyle(title, {1.15, true});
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
    ui::applyFontStyle(title_, {1.3, true});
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

    ui::View* font = addSection(page, fontTitle_);
    fontHint_ = font->emplace<QLabel>(QString());
    fontHint_->setWordWrap(true);
    fontHint_->setEnabled(false);
    fontPathCaption_ = font->emplace<QLabel>(QString());
    auto* pathRow = font->emplace<ui::View>(ui::View::Orientation::Horizontal);
    pathRow->setPadding(0);
    pathRow->setSpacing(6);
    fontPath_ = new QLineEdit;
    fontPath_->setObjectName(QStringLiteral("fontPath"));
    pathRow->add(fontPath_, 1);
    fontBrowse_ = new QToolButton;
    fontBrowse_->setObjectName(QStringLiteral("fontBrowse"));
    fontBrowse_->setCursor(Qt::PointingHandCursor);
    pathRow->add(fontBrowse_);
    fontStatus_ = font->emplace<QLabel>(QString());
    fontStatus_->setWordWrap(true);
    fontSizeCaption_ = font->emplace<QLabel>(QString());
    auto* sizeRow = font->emplace<ui::View>(ui::View::Orientation::Horizontal);
    sizeRow->setPadding(0);
    sizeRow->setSpacing(6);
    fontSize_ = new ui::NumberField(ui::NumberField::Kind::Float);
    fontSize_->setObjectName(QStringLiteral("fontSize"));
    fontSize_->setRange(FontSettings::kMinSize, FontSettings::kMaxSize);
    fontSize_->setMaximumWidth(100);
    sizeRow->add(fontSize_);
    fontReset_ = new QToolButton;
    fontReset_->setObjectName(QStringLiteral("fontReset"));
    fontReset_->setCursor(Qt::PointingHandCursor);
    sizeRow->add(fontReset_);
    sizeRow->addStretch();

    ui::View* history = addSection(page, historyTitle_);
    historyHint_ = history->emplace<QLabel>(QString());
    historyHint_->setWordWrap(true);
    historyHint_->setEnabled(false);
    historyLengthCaption_ = history->emplace<QLabel>(QString());
    auto* lengthRow = history->emplace<ui::View>(ui::View::Orientation::Horizontal);
    lengthRow->setPadding(0);
    lengthRow->setSpacing(6);
    historyLength_ = new ui::NumberField(ui::NumberField::Kind::Int);
    historyLength_->setObjectName(QStringLiteral("historyLength"));
    historyLength_->setRange(0, HistorySettings::kMaxLength);
    historyLength_->setMaximumWidth(100);
    lengthRow->add(historyLength_);
    lengthRow->addStretch();
    page->addStretch();

    connect(historyLength_, &ui::NumberField::valueChanged, this, [this](double value) {
        if (!historyRefreshing_)
            HistorySettings::instance().setLength(static_cast<int>(value));
    });
    connect(&HistorySettings::instance(), &HistorySettings::changed, this, [this] { refreshHistory(); });

    connect(fontPath_, &QLineEdit::editingFinished, this, [this] { commitFontPath(); });
    connect(fontBrowse_, &QToolButton::clicked, this, [this] { browseFont(); });
    connect(fontSize_, &ui::NumberField::valueChanged, this, [this](double value) {
        if (!fontRefreshing_)
            FontSettings::instance().setSize(value);
    });
    connect(fontReset_, &QToolButton::clicked, this, [] { FontSettings::instance().reset(); });
    connect(&FontSettings::instance(), &FontSettings::changed, this, [this] { refreshFont(); });

    connect(languageChoice_, &ui::ChoiceField::indexChanged, this, [this](int index) {
        if (index >= 0 && index < languageIds_.size())
            Language::instance().select(languageIds_[index]);
    });
    connect(&Language::instance(), &Language::changed, this, [this] {
        retranslate();
        refreshLanguages();
        refreshFont();
        refreshHistory();
    });
    connect(&Language::instance(), &Language::loadingChanged, this, [this](bool loading) { view()->setBusy(loading); });

    auto* escape = new QShortcut(Qt::Key_Escape, view());
    connect(escape, &QShortcut::activated, this, [this] { finish(); });

    retranslate();
    refreshLanguages();
    refreshFont();
    refreshHistory();
    view()->setBusy(Language::instance().isLoading());
}

void SettingsSession::retranslate() {
    back_->setText(QStringLiteral("← ") + translate("settings.back"));
    title_->setText(translate("tab.settings"));
    languageTitle_->setText(translate("settings.language"));
    languageHint_->setText(translate("settings.language.hint"));
    fontTitle_->setText(translate("settings.font"));
    fontHint_->setText(translate("settings.font.hint"));
    fontPathCaption_->setText(translate("settings.font.path"));
    fontPath_->setPlaceholderText(translate("settings.font.path.placeholder"));
    fontBrowse_->setText(translate("settings.font.browse"));
    fontSizeCaption_->setText(translate("settings.font.size"));
    fontReset_->setText(translate("settings.font.reset"));
    historyTitle_->setText(translate("settings.history"));
    historyHint_->setText(translate("settings.history.hint"));
    historyLengthCaption_->setText(translate("settings.history.length"));
}

void SettingsSession::commitFontPath() {
    FontSettings& fonts = FontSettings::instance();
    const QString text = fontPath_->text().trimmed();
    if (text == fonts.path() && !fonts.loadFailed())
        return;
    if (fonts.setPath(text)) {
        fontError_ = false;
        refreshFont();
    } else {
        fontError_ = true;
        fontStatus_->setText(translate("settings.font.error", {text}));
        QPalette palette = fontStatus_->palette();
        palette.setColor(QPalette::WindowText, ui::Theme::current().danger);
        fontStatus_->setPalette(palette);
    }
}

void SettingsSession::browseFont() {
    const QString start = FontSettings::instance().path();
    const QString chosen = fontChooser_ ? fontChooser_()
                                        : QFileDialog::getOpenFileName(view(), translate("settings.font.browse.title"), start,
                                                                       translate("settings.font.filter"));
    if (chosen.isEmpty())
        return;
    fontPath_->setText(chosen);
    commitFontPath();
}

void SettingsSession::refreshFont() {
    const FontSettings& fonts = FontSettings::instance();
    fontRefreshing_ = true;
    fontPath_->setText(fonts.path());
    fontSize_->setValue(fonts.effectiveSize());
    fontRefreshing_ = false;

    fontError_ = fonts.loadFailed();
    QString status;
    if (fonts.loadFailed())
        status = translate("settings.font.error", {fonts.path()});
    else if (!fonts.family().isEmpty())
        status = translate("settings.font.using", {fonts.family()});
    else
        status = translate("settings.font.default");
    fontStatus_->setText(status);
    QPalette palette = fontStatus_->palette();
    palette.setColor(QPalette::WindowText, fontError_ ? ui::Theme::current().danger : ui::Theme::current().textMuted);
    fontStatus_->setPalette(palette);
}

void SettingsSession::refreshHistory() {
    historyRefreshing_ = true;
    historyLength_->setValue(HistorySettings::instance().length());
    historyRefreshing_ = false;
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
