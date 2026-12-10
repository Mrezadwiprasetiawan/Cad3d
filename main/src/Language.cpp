#include <app/Language.h>

#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QThread>

#include <vector>

namespace app {

namespace {

QSettings settings() {
    return QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D"));
}

}  // namespace

Language& Language::instance() {
    static Language language;
    return language;
}

QString Language::baseId() {
    return QStringLiteral("id");
}

QString Language::directory() {
    const QByteArray custom = qgetenv("CAD3D_LANG_DIR");
    if (!custom.isEmpty())
        return QString::fromLocal8Bit(custom);
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates = {
        appDir.filePath(QStringLiteral("lang")),
        appDir.filePath(QStringLiteral("../share/cad3d/lang")),
        appDir.filePath(QStringLiteral("../Resources/lang")),
    };
    for (const QString& candidate : candidates) {
        if (QDir(candidate).exists())
            return QDir::cleanPath(candidate);
    }
    return candidates.front();
}

QString Language::savedId() {
    return settings().value(QStringLiteral("language")).toString();
}

Language::Prepared Language::prepare(const QString& directory, const QString& wantedId) {
    Prepared result;
    std::string problem;
    if (!result.registry.scanDirectory(directory.toStdString(), problem)) {
        result.error = QString::fromStdString(problem);
        return result;
    }
    const auto& entries = result.registry.entries();
    if (entries.empty()) {
        result.error = QStringLiteral("tidak ada berkas bahasa di %1").arg(directory);
        return result;
    }

    const std::string base = baseId().toStdString();
    std::string chosen = wantedId.toStdString();
    if (!result.registry.find(chosen))
        chosen = result.registry.find(base) ? base : entries.front().info.id;

    auto primary = std::make_shared<lang::Catalog>();
    if (!result.registry.load(chosen, *primary, problem)) {
        result.error = QString::fromStdString(problem);
        return result;
    }
    result.primary = primary;
    result.id = QString::fromStdString(chosen);

    if (chosen != base && result.registry.find(base)) {
        auto fallback = std::make_shared<lang::Catalog>();
        if (result.registry.load(base, *fallback, problem))
            result.fallback = fallback;
        else
            result.error = QString::fromStdString(problem);
    }
    return result;
}

void Language::install(Prepared prepared) {
    registry_ = std::move(prepared.registry);
    translator_.set(std::move(prepared.primary), std::move(prepared.fallback));
    currentId_ = prepared.id;
    error_ = prepared.error;
    emit changed();
}

void Language::select(const QString& id) {
    if (!registry_.find(id.toStdString()) || (id == currentId_ && !loading_))
        return;
    settings().setValue(QStringLiteral("language"), id);

    const int generation = ++generation_;
    if (!loading_) {
        loading_ = true;
        emit loadingChanged(true);
    }
    const QString dir = directory();
    auto result = std::make_shared<Prepared>();
    QThread* thread = QThread::create([result, dir, id] { *result = prepare(dir, id); });
    connect(thread, &QThread::finished, this, [this, thread, result, generation] {
        thread->deleteLater();
        if (generation != generation_)
            return;
        install(std::move(*result));
        loading_ = false;
        emit loadingChanged(false);
    });
    thread->start();
}

QString translate(const char* key) {
    const std::string_view text = Language::instance().translator().text(key);
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QString translateOr(const QString& key, const QString& fallback) {
    const std::string utf8 = key.toStdString();
    const lang::Translator& translator = Language::instance().translator();
    if (!translator.has(utf8))
        return fallback;
    const std::string_view text = translator.text(utf8);
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QString translate(const char* key, std::initializer_list<QString> arguments) {
    std::vector<std::string> storage;
    storage.reserve(arguments.size());
    for (const QString& argument : arguments)
        storage.push_back(argument.toStdString());
    const std::vector<std::string_view> views(storage.begin(), storage.end());
    const std::string text = lang::substitute(Language::instance().translator().text(key), views);
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

}  // namespace app
