#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QSizeF>

#include <cad/geometry_api.h>

#include <vector>

namespace app {

int pickElement(const cad::Mesh& mesh, cad::SelectionKind kind, const QMatrix4x4& model,
                const QMatrix4x4& viewProjection, const QSizeF& size, const QPointF& pixel);

// Indeks bone (di `bones`) yang garis kepala-ekornya paling dekat dengan piksel (maks 12 px), atau -1.
int pickBone(const std::vector<cad::PoseBone>& bones, const QMatrix4x4& viewProjection, const QSizeF& size,
             const QPointF& pixel);

QMatrix4x4 matrixFromColumns(const float* values);

}  // namespace app
