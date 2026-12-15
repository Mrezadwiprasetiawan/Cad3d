#include <app/Picking.h>

#include <cad/selection.h>

#include <QVector3D>
#include <QVector4D>

#include <array>
#include <cmath>
#include <limits>

namespace app {

namespace {

constexpr double kVertexRadius = 10.0;
constexpr double kEdgeRadius = 8.0;

struct Screen {
    QPointF point;
    double depth = 0;
    bool visible = false;
};

Screen project(const QMatrix4x4& mvp, const cad::Mesh& mesh, uint32_t vertex, const QSizeF& size) {
    Screen s;
    const std::size_t i = static_cast<std::size_t>(vertex) * 3;
    if (i + 2 >= mesh.positions.size())
        return s;
    const QVector4D clip = mvp * QVector4D(mesh.positions[i], mesh.positions[i + 1], mesh.positions[i + 2], 1.0f);
    if (clip.w() <= 1e-6f)
        return s;
    const double x = clip.x() / clip.w(), y = clip.y() / clip.w();
    s.point = QPointF((x * 0.5 + 0.5) * size.width(), (1.0 - (y * 0.5 + 0.5)) * size.height());
    s.depth = clip.z() / clip.w();
    s.visible = true;
    return s;
}

double segmentDistance(const QPointF& p, const QPointF& a, const QPointF& b) {
    const QPointF ab = b - a;
    const double length2 = ab.x() * ab.x() + ab.y() * ab.y();
    double t = 0.0;
    if (length2 > 1e-12)
        t = std::clamp(((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / length2, 0.0, 1.0);
    const QPointF q = a + ab * t;
    return std::hypot(p.x() - q.x(), p.y() - q.y());
}

int pickVertex(const cad::Mesh& mesh, const QMatrix4x4& mvp, const QSizeF& size, const QPointF& pixel) {
    int best = -1;
    double bestDistance = kVertexRadius, bestDepth = 0;
    const auto count = static_cast<uint32_t>(mesh.positions.size() / 3);
    for (uint32_t v = 0; v < count; ++v) {
        const Screen s = project(mvp, mesh, v, size);
        if (!s.visible)
            continue;
        const double d = std::hypot(s.point.x() - pixel.x(), s.point.y() - pixel.y());
        if (d > kVertexRadius)
            continue;
        if (best < 0 || d < bestDistance - 1.0 || (std::abs(d - bestDistance) <= 1.0 && s.depth < bestDepth)) {
            best = static_cast<int>(v);
            bestDistance = d;
            bestDepth = s.depth;
        }
    }
    return best;
}

int pickEdge(const cad::Mesh& mesh, const QMatrix4x4& mvp, const QSizeF& size, const QPointF& pixel) {
    const auto edges = cad::uniqueEdges(mesh);
    int best = -1;
    double bestDistance = kEdgeRadius, bestDepth = 0;
    for (std::size_t e = 0; e < edges.size(); ++e) {
        const Screen a = project(mvp, mesh, edges[e][0], size);
        const Screen b = project(mvp, mesh, edges[e][1], size);
        if (!a.visible || !b.visible)
            continue;
        const double d = segmentDistance(pixel, a.point, b.point);
        if (d > kEdgeRadius)
            continue;
        const double depth = (a.depth + b.depth) * 0.5;
        if (best < 0 || d < bestDistance - 1.0 || (std::abs(d - bestDistance) <= 1.0 && depth < bestDepth)) {
            best = static_cast<int>(e);
            bestDistance = d;
            bestDepth = depth;
        }
    }
    return best;
}

bool insidePolygon(const std::vector<QPointF>& polygon, const QPointF& p) {
    bool inside = false;
    for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const QPointF& a = polygon[i];
        const QPointF& b = polygon[j];
        if ((a.y() > p.y()) != (b.y() > p.y()) &&
            p.x() < (b.x() - a.x()) * (p.y() - a.y()) / (b.y() - a.y()) + a.x())
            inside = !inside;
    }
    return inside;
}

int pickFace(const cad::Mesh& mesh, const QMatrix4x4& model, const QMatrix4x4& viewProjection, const QSizeF& size,
             const QPointF& pixel) {
    bool invertible = false;
    const QMatrix4x4 inverseView = viewProjection.inverted(&invertible);
    if (!invertible || size.width() <= 0 || size.height() <= 0)
        return -1;
    const QMatrix4x4 inverseModel = model.inverted(&invertible);
    if (!invertible)
        return -1;
    const float nx = static_cast<float>(pixel.x() / size.width() * 2.0 - 1.0);
    const float ny = static_cast<float>(1.0 - pixel.y() / size.height() * 2.0);
    const QVector3D origin = inverseModel.map(inverseView.map(QVector3D(nx, ny, -1.0f)));
    const QVector3D direction = inverseModel.map(inverseView.map(QVector3D(nx, ny, 1.0f))) - origin;

    int best = -1;
    double bestT = std::numeric_limits<double>::max();
    std::size_t cursor = 0;
    for (std::size_t f = 0; f < mesh.faceSizes.size(); ++f) {
        const std::size_t n = mesh.faceSizes[f];
        const uint32_t* ids = mesh.faceIndices.data() + cursor;
        cursor += n;
        if (n < 3)
            continue;
        auto point = [&](std::size_t i) {
            const std::size_t k = static_cast<std::size_t>(ids[i]) * 3;
            return QVector3D(mesh.positions[k], mesh.positions[k + 1], mesh.positions[k + 2]);
        };
        QVector3D normal;
        for (std::size_t i = 0; i < n; ++i) {
            const QVector3D p = point(i), q = point((i + 1) % n);
            normal += QVector3D((p.y() - q.y()) * (p.z() + q.z()), (p.z() - q.z()) * (p.x() + q.x()),
                                (p.x() - q.x()) * (p.y() + q.y()));
        }
        const float denominator = QVector3D::dotProduct(normal, direction);
        if (std::abs(denominator) < 1e-12f)
            continue;
        const double t = QVector3D::dotProduct(normal, point(0) - origin) / denominator;
        if (t < 0.0 || t >= bestT)
            continue;
        const QVector3D hit = origin + direction * static_cast<float>(t);
        const float ax = std::abs(normal.x()), ay = std::abs(normal.y()), az = std::abs(normal.z());
        auto flatten = [&](const QVector3D& v) {
            if (ax >= ay && ax >= az)
                return QPointF(v.y(), v.z());
            if (ay >= az)
                return QPointF(v.x(), v.z());
            return QPointF(v.x(), v.y());
        };
        std::vector<QPointF> polygon;
        polygon.reserve(n);
        for (std::size_t i = 0; i < n; ++i)
            polygon.push_back(flatten(point(i)));
        if (insidePolygon(polygon, flatten(hit))) {
            best = static_cast<int>(f);
            bestT = t;
        }
    }
    return best;
}

}  // namespace

QMatrix4x4 matrixFromColumns(const float* values) {
    QMatrix4x4 m;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            m(r, c) = values[c * 4 + r];
    return m;
}

int pickElement(const cad::Mesh& mesh, cad::SelectionKind kind, const QMatrix4x4& model,
                const QMatrix4x4& viewProjection, const QSizeF& size, const QPointF& pixel) {
    const QMatrix4x4 mvp = viewProjection * model;
    switch (kind) {
    case cad::SelectionKind::Vertex:
        return pickVertex(mesh, mvp, size, pixel);
    case cad::SelectionKind::Edge:
        return pickEdge(mesh, mvp, size, pixel);
    case cad::SelectionKind::Face:
        return pickFace(mesh, model, viewProjection, size, pixel);
    }
    return -1;
}

int pickBone(const std::vector<cad::PoseBone>& bones, const QMatrix4x4& viewProjection, const QSizeF& size,
             const QPointF& pixel) {
    constexpr double kBoneRadius = 12.0;
    const auto toScreen = [&](const std::array<double, 3>& p, QPointF& out) {
        const QVector4D clip = viewProjection * QVector4D(static_cast<float>(p[0]), static_cast<float>(p[1]),
                                                          static_cast<float>(p[2]), 1.0f);
        if (clip.w() <= 1e-6f)
            return false;
        out = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * size.width(),
                      (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * size.height());
        return true;
    };
    int best = -1;
    double bestDistance = kBoneRadius;
    for (std::size_t i = 0; i < bones.size(); ++i) {
        QPointF a, b;
        if (!toScreen(bones[i].head, a) || !toScreen(bones[i].tail, b))
            continue;
        const double d = segmentDistance(pixel, a, b);
        if (d <= bestDistance) {
            bestDistance = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

}  // namespace app
