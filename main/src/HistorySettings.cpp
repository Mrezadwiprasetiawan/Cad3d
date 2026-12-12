#include <app/HistorySettings.h>

#include <QSettings>

#include <algorithm>

namespace app {

namespace {

QSettings settings() {
    return QSettings(QStringLiteral("Cad3D"), QStringLiteral("Cad3D"));
}

}  // namespace

HistorySettings::HistorySettings() {
    const int saved = settings().value(QStringLiteral("history/length"), kDefaultLength).toInt();
    length_ = std::clamp(saved, 0, kMaxLength);
}

HistorySettings& HistorySettings::instance() {
    static HistorySettings history;
    return history;
}

void HistorySettings::setLength(int length) {
    length = std::clamp(length, 0, kMaxLength);
    if (length == length_)
        return;
    length_ = length;
    settings().setValue(QStringLiteral("history/length"), length_);
    emit changed();
}

}  // namespace app
