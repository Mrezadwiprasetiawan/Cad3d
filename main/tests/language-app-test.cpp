#include <app/Language.h>
#include <app/LoadingSession.h>
#include <app/MainSession.h>
#include <app/SettingsSession.h>

#include <ui/ChoiceField.h>
#include <ui/SessionHost.h>
#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <QApplication>
#include <QElapsedTimer>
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

bool waitFor(const std::function<bool()>& done, int timeoutMs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < timeoutMs)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    using app::Language;

    CHECK(Language::directory() == qEnvironmentVariable("CAD3D_LANG_DIR"));
    QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D")).clear();
    CHECK(Language::savedId().isEmpty());

    const Language::Prepared english = Language::prepare(Language::directory(), QStringLiteral("en"));
    CHECK(english.error.isEmpty() && english.id == QStringLiteral("en") && english.primary && english.fallback);
    const Language::Prepared unknown = Language::prepare(Language::directory(), QStringLiteral("zz"));
    CHECK(unknown.id == Language::baseId() && !unknown.fallback);
    const Language::Prepared missing = Language::prepare(Language::directory() + QStringLiteral("/tidak-ada"), QString());
    CHECK(!missing.error.isEmpty() && !missing.primary);

    CHECK(app::translate("tab.file") == QStringLiteral("tab.file"));

    ui::SessionHost host;
    auto* loading = host.emplace<app::LoadingSession>(50);
    auto* main = host.emplace<app::MainSession>();
    host.start();
    CHECK(waitFor([&] { return loading->isLoaded(); }));
    CHECK(waitFor([&] { return host.current() == main && Language::instance().currentId() == Language::baseId(); }));
    CHECK(app::translate("tab.settings") == QStringLiteral("Pengaturan"));
    CHECK(app::translate("status.ok", {QStringLiteral("3")}) == QStringLiteral("OK: 3 bagian"));
    CHECK(main->tabs()->tabButton(main->settingsTab())->text().startsWith(QStringLiteral("Pengaturan")));
    CHECK(main->tabs()->tabButton(main->fileTab())->text().startsWith(QStringLiteral("File")));
    CHECK(main->settingsTab() != main->fileTab() && main->settingsTab() != main->geometryTab());

    CHECK(!main->tabs()->tabButton(main->settingsTab())->text().contains(QChar(0x25BE)));
    Q_EMIT main->tabs()->tabTriggered(main->settingsTab());
    CHECK(waitFor([&] { return qobject_cast<app::SettingsSession*>(host.current()) != nullptr; }));
    auto* settings = qobject_cast<app::SettingsSession*>(host.current());
    CHECK(settings && !main->isActive() && settings->isActive());
    ui::ChoiceField* choice = settings->languageChoice();
    CHECK(choice->count() == 2);
    const int baseIndex = choice->index();
    CHECK(choice->itemText(baseIndex) == QStringLiteral("Bahasa Indonesia"));

    Q_EMIT choice->indexChanged(baseIndex == 0 ? 1 : 0);
    CHECK(Language::instance().isLoading());
    CHECK(settings->view()->isBusy());
    CHECK(waitFor([&] { return !Language::instance().isLoading(); }));
    CHECK(Language::instance().currentId() == QStringLiteral("en"));
    CHECK(Language::savedId() == QStringLiteral("en"));
    CHECK(choice->itemText(choice->index()) == QStringLiteral("English"));
    CHECK(!settings->view()->isBusy());
    CHECK(main->tabs()->tabButton(main->settingsTab())->text() == QStringLiteral("Settings"));
    CHECK(main->tabs()->tabButton(main->geometryTab())->text().startsWith(QStringLiteral("Geometry")));
    CHECK(app::translate("status.ok", {QStringLiteral("3")}) == QStringLiteral("OK: 3 parts"));

    settings->goBack();
    CHECK(waitFor([&] { return host.current() == main; }));
    CHECK(main->isActive());

    Q_EMIT main->tabs()->tabTriggered(main->settingsTab());
    CHECK(waitFor([&] { return host.current() != main; }));
    auto* again = qobject_cast<app::SettingsSession*>(host.current());
    CHECK(again && again->languageChoice()->itemText(again->languageChoice()->index()) == QStringLiteral("English"));
    again->goBack();
    CHECK(waitFor([&] { return host.current() == main; }));

    if (failures == 0)
        std::puts("language-app-test: ok");
    return failures == 0 ? 0 : 1;
}
