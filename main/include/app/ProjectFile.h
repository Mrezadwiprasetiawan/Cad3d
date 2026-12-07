#pragma once

#include <QByteArray>
#include <QString>

#include <cad/geometry_api.h>

namespace app {

QByteArray serializeProject(const cad::Document& document);
bool parseProject(const QByteArray& data, cad::Document& document, QString* error);

bool saveProject(const QString& path, const cad::Document& document, QString* error);
bool loadProject(const QString& path, cad::Document& document, QString* error);

}  // namespace app
