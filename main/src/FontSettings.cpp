#include <app/FontSettings.h>

#include <ui/FontStyle.h>

#include <QApplication>
#include <QFileInfo>
#include <QFontDatabase>
#include <QSettings>

#include <algorithm>

namespace app {

namespace {

QSettings settings() {
    return QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D"));
}

}  // namespace

FontSettings& FontSettings::instance() {
    static FontSettings fonts;
    return fonts;
}

void FontSettings::initialize() {
    if (initialized_)
        return;
    initialized_ = true;
    defaultFont_ = QApplication::font();
    QSettings store = settings();
    const QString savedPath = store.value(QStringLiteral("font/path")).toString();
    const double savedSize = store.value(QStringLiteral("font/size"), 0.0).toDouble();
    size_ = savedSize > 0.0 ? std::clamp(savedSize, kMinSize, kMaxSize) : 0.0;
    if (!savedPath.isEmpty()) {
        QString family;
        if (loadFamily(savedPath, family)) {
            path_ = savedPath;
            family_ = family;
        } else {
            path_ = savedPath;
            loadFailed_ = true;
        }
    }
    apply();
}

bool FontSettings::loadFamily(const QString& path, QString& family) {
    if (const auto it = families_.constFind(path); it != families_.constEnd()) {
        family = it.value();
        return true;
    }
    if (!QFileInfo(path).isFile())
        return false;
    const int id = QFontDatabase::addApplicationFont(path);
    if (id < 0)
        return false;
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    if (families.isEmpty())
        return false;
    family = families.front();
    families_.insert(path, family);
    return true;
}

bool FontSettings::setPath(const QString& path) {
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        path_.clear();
        family_.clear();
        loadFailed_ = false;
    } else {
        QString family;
        if (!loadFamily(trimmed, family))
            return false;
        path_ = trimmed;
        family_ = family;
        loadFailed_ = false;
    }
    apply();
    save();
    emit changed();
    return true;
}

void FontSettings::setSize(double pointSize) {
    size_ = pointSize > 0.0 ? std::clamp(pointSize, kMinSize, kMaxSize) : 0.0;
    apply();
    save();
    emit changed();
}

void FontSettings::reset() {
    path_.clear();
    family_.clear();
    size_ = 0.0;
    loadFailed_ = false;
    apply();
    save();
    emit changed();
}

void FontSettings::apply() {
    QFont font = defaultFont_;
    if (!family_.isEmpty())
        font.setFamily(family_);
    if (size_ > 0.0)
        font.setPointSizeF(size_);
    QApplication::setFont(font);
    ui::refreshFontStyles();
}

void FontSettings::save() const {
    QSettings store = settings();
    store.setValue(QStringLiteral("font/path"), path_);
    store.setValue(QStringLiteral("font/size"), size_);
}

}  // namespace app
