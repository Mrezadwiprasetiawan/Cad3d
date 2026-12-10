#pragma once

#include <ui/Session.h>

class QLabel;
class QToolButton;

namespace ui {
class ChoiceField;
}

namespace app {

class SettingsSession : public ui::Session {
    Q_OBJECT

public:
    explicit SettingsSession(QObject* parent = nullptr);

    ui::ChoiceField* languageChoice() const { return languageChoice_; }
    void goBack() { finish(); }

private:
    void retranslate();
    void refreshLanguages();

    QToolButton* back_;
    QLabel* title_;
    QLabel* languageTitle_;
    QLabel* languageHint_;
    ui::ChoiceField* languageChoice_;
    QStringList languageIds_;
};

}  // namespace app
