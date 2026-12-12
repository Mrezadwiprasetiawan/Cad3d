#include <app/FontSettings.h>
#include <app/Language.h>
#include <app/HistorySettings.h>
#include <app/SettingsSession.h>

#include <ui/FontStyle.h>
#include <ui/NumberField.h>
#include <ui/View.h>

#include <QApplication>
#include <QDirIterator>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QToolButton>

#include <cstdio>

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

QString findFontFile() {
    const QStringList roots = {QStringLiteral("/usr/share/fonts"), QStringLiteral("/usr/local/share/fonts"),
                               QStringLiteral("C:/Windows/Fonts"), QStringLiteral("/Library/Fonts"),
                               QStringLiteral("/System/Library/Fonts")};
    for (const QString& root : roots) {
        QDirIterator it(root, {QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext())
            return it.next();
    }
    return {};
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D")).clear();
    app::Language::instance().install(app::Language::prepare(app::Language::directory(), QStringLiteral("id")));

    app::FontSettings& fonts = app::FontSettings::instance();
    fonts.initialize();
    const double base = fonts.defaultSize();
    CHECK(base > 0.0);
    CHECK(fonts.path().isEmpty() && fonts.customSize() == 0.0 && fonts.effectiveSize() == base);

    QLabel heading;
    ui::applyFontStyle(&heading, {1.5, true});
    CHECK(qAbs(heading.font().pointSizeF() - base * 1.5) < 0.01 && heading.font().bold());

    int changedCount = 0;
    QObject::connect(&fonts, &app::FontSettings::changed, [&] { ++changedCount; });
    fonts.setSize(20.0);
    CHECK(changedCount == 1 && qAbs(QApplication::font().pointSizeF() - 20.0) < 0.01);
    CHECK(qAbs(heading.font().pointSizeF() - 30.0) < 0.01);
    fonts.setSize(500.0);
    CHECK(fonts.customSize() == app::FontSettings::kMaxSize);
    fonts.setSize(-3.0);
    CHECK(fonts.customSize() == 0.0 && qAbs(QApplication::font().pointSizeF() - base) < 0.01);

    const int callsBefore = changedCount;
    CHECK(!fonts.setPath(QStringLiteral("/tidak/ada/font.ttf")));
    CHECK(changedCount == callsBefore && fonts.path().isEmpty());

    const QString file = findFontFile();
    if (!file.isEmpty()) {
        CHECK(fonts.setPath(file));
        CHECK(fonts.path() == file && !fonts.family().isEmpty());
        CHECK(QApplication::font().family() == fonts.family());
        CHECK(heading.font().family() == fonts.family());
        CHECK(QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D")).value(QStringLiteral("font/path")).toString() == file);
    } else {
        std::puts("font-settings-test: tidak ada berkas font di sistem, bagian muat font dilewati");
    }

    app::SettingsSession settings;
    QLineEdit* pathField = settings.fontPathField();
    ui::NumberField* sizeField = settings.fontSizeField();
    CHECK(pathField && sizeField);
    CHECK(pathField->text() == fonts.path());

    sizeField->setValue(15.0);
    emit sizeField->valueChanged(15.0);
    CHECK(fonts.customSize() == 15.0 && qAbs(QApplication::font().pointSizeF() - 15.0) < 0.01);

    pathField->setText(QStringLiteral("/tidak/ada/lagi.ttf"));
    emit pathField->editingFinished();
    CHECK(fonts.path() == file);

    QToolButton* reset = settings.view()->findChild<QToolButton*>(QStringLiteral("fontReset"));
    CHECK(reset);
    reset->click();
    CHECK(fonts.path().isEmpty() && fonts.customSize() == 0.0 && pathField->text().isEmpty());
    CHECK(qAbs(sizeField->value() - base) < 0.01);

    settings.setFontChooser([&] { return file; });
    if (!file.isEmpty()) {
        settings.view()->findChild<QToolButton*>(QStringLiteral("fontBrowse"))->click();
        CHECK(fonts.path() == file);
    }

    ui::NumberField* historyField = settings.historyLengthField();
    CHECK(historyField && historyField->value() == app::HistorySettings::instance().length());
    historyField->setValue(25);
    emit historyField->valueChanged(25);
    CHECK(app::HistorySettings::instance().length() == 25);
    CHECK(QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D")).value(QStringLiteral("history/length")).toInt() == 25);
    app::HistorySettings::instance().setLength(app::HistorySettings::kDefaultLength);
    CHECK(historyField->value() == app::HistorySettings::kDefaultLength);

    if (failures == 0)
        std::puts("font-settings-test: ok");
    return failures == 0 ? 0 : 1;
}
