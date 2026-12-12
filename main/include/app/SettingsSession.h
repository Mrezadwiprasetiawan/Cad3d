#pragma once

#include <ui/Session.h>

#include <QStringList>

#include <functional>

class QLabel;
class QLineEdit;
class QToolButton;

namespace ui {
class ChoiceField;
class NumberField;
}

namespace app {

class SettingsSession : public ui::Session {
    Q_OBJECT

public:
    explicit SettingsSession(QObject* parent = nullptr);

    ui::ChoiceField* languageChoice() const { return languageChoice_; }
    QLineEdit* fontPathField() const { return fontPath_; }
    ui::NumberField* fontSizeField() const { return fontSize_; }
    ui::NumberField* historyLengthField() const { return historyLength_; }
    void goBack() { finish(); }
    // Dipakai uji; dialog pemilih berkas diganti bila diset.
    void setFontChooser(std::function<QString()> chooser) { fontChooser_ = std::move(chooser); }

private:
    void retranslate();
    void refreshLanguages();
    void refreshFont();
    void refreshHistory();
    void commitFontPath();
    void browseFont();

    QToolButton* back_;
    QLabel* title_;
    QLabel* languageTitle_;
    QLabel* languageHint_;
    ui::ChoiceField* languageChoice_;
    QStringList languageIds_;

    QLabel* fontTitle_;
    QLabel* fontHint_;
    QLabel* fontPathCaption_;
    QLabel* fontSizeCaption_;
    QLabel* fontStatus_;
    QLineEdit* fontPath_;
    QToolButton* fontBrowse_;
    QToolButton* fontReset_;
    ui::NumberField* fontSize_;
    QLabel* historyTitle_;
    QLabel* historyHint_;
    QLabel* historyLengthCaption_;
    ui::NumberField* historyLength_;
    bool historyRefreshing_ = false;
    bool fontRefreshing_ = false;
    bool fontError_ = false;
    std::function<QString()> fontChooser_;
};

}  // namespace app
