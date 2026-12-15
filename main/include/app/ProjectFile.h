#pragma once

#include <QByteArray>
#include <QString>

#include <cad/geometry_api.h>

#include <vector>

namespace app {

QByteArray serializeProject(const cad::Document& document);
bool parseProject(const QByteArray& data, cad::Document& document, QString* error);

bool saveProject(const QString& path, const cad::Document& document, QString* error);
bool loadProject(const QString& path, cad::Document& document, QString* error);

QByteArray serializeLibrary(const std::vector<cad::LibraryMesh>& library);
bool parseLibrary(const QByteArray& data, std::vector<cad::LibraryMesh>& library, QString* error);

}  // namespace app
