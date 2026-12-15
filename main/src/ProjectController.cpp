#include <app/ProjectController.h>

#include <app/Language.h>

#include <app/GeometryView.h>
#include <app/ProjectFile.h>

#include <cad/blocks.h>
#include <cad/obj.h>

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

namespace app {

namespace {

constexpr qint64 kMaxImportBytes = 512LL * 1024 * 1024;

bool writeFile(const QString& path, const std::string& content, QString* error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("tidak dapat menulis: %1").arg(file.errorString());
        return false;
    }
    file.write(content.data(), static_cast<qint64>(content.size()));
    if (!file.commit()) {
        if (error)
            *error = QStringLiteral("gagal menyimpan: %1").arg(file.errorString());
        return false;
    }
    return true;
}

}  // namespace

ProjectController::ProjectController(GeometryView* view, QObject* parent) : QObject(parent), view_(view) {
    const auto markDirty = [this] {
        if (!dirty_) {
            dirty_ = true;
            emit stateChanged();
        }
    };
    connect(view_, &GeometryView::changed, this, markDirty);
    connect(view_, &GeometryView::animationChanged, this, markDirty);
}

QString ProjectController::displayName() const {
    return path_.isEmpty() ? translate("project.untitled") : QFileInfo(path_).fileName();
}

void ProjectController::setState(const QString& path, bool dirty) {
    path_ = path;
    dirty_ = dirty;
    emit stateChanged();
}

void ProjectController::newProject() {
    view_->setDocument({});
    setState(QString(), false);
}

bool ProjectController::open(const QString& path, QString* error) {
    cad::Document document;
    if (!loadProject(path, document, error))
        return false;
    view_->setDocument(std::move(document));
    setState(path, false);
    return true;
}

bool ProjectController::save(QString* error) {
    if (path_.isEmpty()) {
        if (error)
            *error = QStringLiteral("belum ada nama berkas");
        return false;
    }
    return saveAs(path_, error);
}

bool ProjectController::saveAs(const QString& path, QString* error) {
    if (!saveProject(path, view_->document(), error))
        return false;
    setState(path, false);
    return true;
}

bool ProjectController::importObj(const QString& path, QString* error, int* count) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("tidak dapat membuka: %1").arg(file.errorString());
        return false;
    }
    if (file.size() > kMaxImportBytes) {
        if (error)
            *error = QStringLiteral("berkas terlalu besar");
        return false;
    }
    const QByteArray data = file.readAll();

    cad::ObjImport imported;
    std::string message;
    if (!cad::parseObj(std::string_view(data.constData(), static_cast<std::size_t>(data.size())), imported, message)) {
        if (error)
            *error = QString::fromStdString(message);
        return false;
    }

    cad::Document document = view_->document();
    const std::string base = QFileInfo(path).completeBaseName().toStdString();
    for (cad::ObjObject& object : imported.objects) {
        cad::Block block = cad::makeBlock("mesh");
        block.name = object.name.empty() ? base : object.name;
        block.mesh = std::make_shared<const cad::Mesh>(std::move(object.mesh));
        document.blocks.push_back(std::move(block));
    }
    if (count)
        *count = static_cast<int>(imported.objects.size());
    view_->replaceDocument(std::move(document));
    return true;
}

bool ProjectController::exportObj(const QString& path, QString* error) {
    const cad::EvalResult result = cad::build(view_->document());
    if (!result.ok()) {
        for (const cad::Diagnostic& d : result.diagnostics)
            if (d.severity == cad::Severity::Error) {
                if (error)
                    *error = QStringLiteral("dokumen berisi kesalahan: %1").arg(QString::fromStdString(d.message));
                return false;
            }
    }
    bool any = false;
    for (const cad::Part& part : result.scene.parts)
        any = any || !part.mesh.empty();
    if (!any) {
        if (error)
            *error = QStringLiteral("tidak ada mesh untuk diekspor");
        return false;
    }

    const QFileInfo info(path);
    const QString mtlName = info.completeBaseName() + QStringLiteral(".mtl");
    std::string obj, mtl;
    cad::writeObj(result.scene, obj, mtl, mtlName.toStdString());
    if (!writeFile(path, obj, error))
        return false;
    return writeFile(info.dir().filePath(mtlName), mtl, error);
}

}  // namespace app
