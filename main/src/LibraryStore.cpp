#include <app/LibraryStore.h>

#include <app/ProjectFile.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace app {

namespace {

QString& override() {
    static QString value;
    return value;
}

}  // namespace

QString LibraryStore::path() {
    if (!override().isEmpty())
        return override();
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/library.cad3dlib");
}

void LibraryStore::setPath(const QString& path) {
    override() = path;
}

bool LibraryStore::load(std::vector<cad::LibraryMesh>& library, QString* error) {
    const QString file = path();
    QFile input(file);
    if (!input.exists()) {
        library.clear();
        return true;
    }
    if (!input.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("tidak dapat membuka: %1").arg(input.errorString());
        return false;
    }
    std::vector<cad::LibraryMesh> result;
    QString message;
    if (!parseLibrary(input.readAll(), result, &message)) {
        input.close();
        const QString backup = file + QStringLiteral(".rusak");
        QFile::remove(backup);
        QFile::rename(file, backup);
        if (error)
            *error = message;
        return false;
    }
    library = std::move(result);
    return true;
}

bool LibraryStore::save(const std::vector<cad::LibraryMesh>& library, QString* error) {
    const QString file = path();
    if (!QDir().mkpath(QFileInfo(file).absolutePath())) {
        if (error)
            *error = QStringLiteral("tidak dapat membuat folder pustaka");
        return false;
    }
    QSaveFile output(file);
    if (!output.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("tidak dapat menulis: %1").arg(output.errorString());
        return false;
    }
    output.write(serializeLibrary(library));
    if (!output.commit()) {
        if (error)
            *error = QStringLiteral("gagal menyimpan: %1").arg(output.errorString());
        return false;
    }
    return true;
}

}  // namespace app
