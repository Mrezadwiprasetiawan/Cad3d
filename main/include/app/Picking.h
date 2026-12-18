#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QPolygonF>
#include <QSizeF>

#include <cad/geometry_api.h>

#include <array>
#include <vector>

namespace app {

int pickElement(const cad::Mesh& mesh, cad::SelectionKind kind, const QMatrix4x4& model,
                const QMatrix4x4& viewProjection, const QSizeF& size, const QPointF& pixel);

// Peta kedalaman (jarak pandang terdekat per piksel) dari semua part scene, dirasterisasi di CPU.
// Dipakai untuk memutuskan elemen mana yang terlihat (tidak tertutup) dari kamera.
class DepthMap {
public:
    DepthMap(const cad::Scene& scene, const QMatrix4x4& viewProjection, const QSizeF& size);

    // True bila titik di `pixel` dengan jarak pandang `viewDepth` (clip.w) tidak tertutup apa pun.
    bool visible(const QPointF& pixel, double viewDepth) const;

private:
    void rasterize(const QVector4D& a, const QVector4D& b, const QVector4D& c);

    int width_ = 0;
    int height_ = 0;
    double scale_ = 1.0;
    std::vector<float> depth_;
};

// Indeks semua elemen (titik, sisi, atau wajah menurut `kind`) yang jatuh di dalam `region` (piksel widget).
// Titik: posisinya di dalam wilayah. Sisi: ada bagian garis di dalam wilayah. Wajah: titik pusatnya di dalam wilayah.
// Bila `occluders` diberikan, hanya elemen yang terlihat (tidak tertutup) yang dikembalikan; tanpa itu (X-ray) semuanya.
std::vector<int> pickElementsInRegion(const cad::Mesh& mesh, cad::SelectionKind kind, const QMatrix4x4& model,
                                      const QMatrix4x4& viewProjection, const QSizeF& size,
                                      const QPolygonF& region, const DepthMap* occluders);

// Indeks bone (di `bones`) yang garis kepala-ekornya paling dekat dengan piksel (maks 12 px), atau -1.
int pickBone(const std::vector<cad::PoseBone>& bones, const QMatrix4x4& viewProjection, const QSizeF& size,
             const QPointF& pixel);

struct StagePoint {
    int id = 0;
    std::array<double, 3> position{};
};

// Id objek scene yang titiknya paling dekat dengan piksel (maks 16 px), atau 0.
int pickStageObject(const std::vector<StagePoint>& points, const QMatrix4x4& viewProjection, const QSizeF& size,
                    const QPointF& pixel);

QMatrix4x4 matrixFromColumns(const float* values);

}  // namespace app
