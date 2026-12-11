#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QSizeF>

#include <cad/geometry_api.h>

namespace app {

int pickElement(const cad::Mesh& mesh, cad::SelectionKind kind, const QMatrix4x4& model,
                const QMatrix4x4& viewProjection, const QSizeF& size, const QPointF& pixel);

QMatrix4x4 matrixFromColumns(const float* values);

}  // namespace app
