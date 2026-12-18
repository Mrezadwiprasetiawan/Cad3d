#include <app/Picking.h>

#include <cad/selection.h>

#include <QVector3D>
#include <QVector4D>

#include <algorithm>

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

QPointF toPixel(const QVector4D& clip, const QSizeF& size) {
    return QPointF((clip.x() / clip.w() * 0.5 + 0.5) * size.width(),
                   (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * size.height());
}

QVector4D clipOf(const QMatrix4x4& mvp, const cad::Mesh& mesh, uint32_t vertex) {
    const std::size_t i = static_cast<std::size_t>(vertex) * 3;
    if (i + 2 >= mesh.positions.size())
        return QVector4D(0, 0, 0, 0);
    return mvp * QVector4D(mesh.positions[i], mesh.positions[i + 1], mesh.positions[i + 2], 1.0f);
}

constexpr float kNearW = 1e-4f;

}  // namespace

DepthMap::DepthMap(const cad::Scene& scene, const QMatrix4x4& viewProjection, const QSizeF& size) {
    constexpr double kMaxSide = 1024.0;
    const double longest = std::max(size.width(), size.height());
    if (longest < 1.0)
        return;
    scale_ = std::min(1.0, kMaxSide / longest);
    width_ = std::max(1, static_cast<int>(std::ceil(size.width() * scale_)));
    height_ = std::max(1, static_cast<int>(std::ceil(size.height() * scale_)));
    depth_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_),
                  std::numeric_limits<float>::infinity());

    for (const cad::Part& part : scene.parts) {
        const cad::Mesh& mesh = part.mesh;
        if (mesh.positions.size() < 3 || mesh.indices.size() < 3)
            continue;
        const QMatrix4x4 mvp = viewProjection * matrixFromColumns(part.transform);
        const std::size_t vertexCount = mesh.positions.size() / 3;
        std::vector<QVector4D> clips(vertexCount);
        for (std::size_t v = 0; v < vertexCount; ++v)
            clips[v] = clipOf(mvp, mesh, static_cast<uint32_t>(v));
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            const uint32_t a = mesh.indices[t], b = mesh.indices[t + 1], c = mesh.indices[t + 2];
            if (a >= vertexCount || b >= vertexCount || c >= vertexCount)
                continue;
            rasterize(clips[a], clips[b], clips[c]);
        }
    }
}

void DepthMap::rasterize(const QVector4D& a, const QVector4D& b, const QVector4D& c) {
    std::array<QVector4D, 3> input{a, b, c};
    std::array<QVector4D, 4> polygon;
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const QVector4D& p = input[static_cast<std::size_t>(i)];
        const QVector4D& q = input[static_cast<std::size_t>((i + 1) % 3)];
        const float dp = p.z() + p.w(), dq = q.z() + q.w();
        const bool pin = dp >= 0 && p.w() > kNearW, qin = dq >= 0 && q.w() > kNearW;
        if (pin && count < 4)
            polygon[static_cast<std::size_t>(count++)] = p;
        if (pin != qin && count < 4) {
            const float t = dp / (dp - dq);
            polygon[static_cast<std::size_t>(count++)] = p + (q - p) * t;
        }
    }
    if (count < 3)
        return;
    const QSizeF size(width_, height_);
    for (int i = 1; i + 1 < count; ++i) {
        const QVector4D* v[3] = {&polygon[0], &polygon[static_cast<std::size_t>(i)],
                                 &polygon[static_cast<std::size_t>(i + 1)]};
        QPointF s[3];
        float inverse[3];
        bool usable = true;
        for (int k = 0; k < 3; ++k) {
            if (v[k]->w() <= kNearW) {
                usable = false;
                break;
            }
            s[k] = toPixel(*v[k], size);
            inverse[k] = 1.0f / v[k]->w();
        }
        if (!usable)
            continue;
        const double area = (s[1].x() - s[0].x()) * (s[2].y() - s[0].y()) - (s[1].y() - s[0].y()) * (s[2].x() - s[0].x());
        if (std::abs(area) < 1e-9)
            continue;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({s[0].x(), s[1].x(), s[2].x()}))));
        const int x1 = std::min(width_ - 1, static_cast<int>(std::ceil(std::max({s[0].x(), s[1].x(), s[2].x()}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({s[0].y(), s[1].y(), s[2].y()}))));
        const int y1 = std::min(height_ - 1, static_cast<int>(std::ceil(std::max({s[0].y(), s[1].y(), s[2].y()}))));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const double px = x + 0.5, py = y + 0.5;
                const double w0 = ((s[1].x() - px) * (s[2].y() - py) - (s[1].y() - py) * (s[2].x() - px)) / area;
                const double w1 = ((s[2].x() - px) * (s[0].y() - py) - (s[2].y() - py) * (s[0].x() - px)) / area;
                const double w2 = 1.0 - w0 - w1;
                constexpr double kEdge = -1e-4;
                if (w0 < kEdge || w1 < kEdge || w2 < kEdge)
                    continue;
                const double invW = w0 * inverse[0] + w1 * inverse[1] + w2 * inverse[2];
                if (invW <= 0)
                    continue;
                const float viewDepth = static_cast<float>(1.0 / invW);
                float& cell = depth_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)];
                if (viewDepth < cell)
                    cell = viewDepth;
            }
        }
    }
}

bool DepthMap::visible(const QPointF& pixel, double viewDepth) const {
    if (depth_.empty())
        return true;
    const int cx = static_cast<int>(std::floor(pixel.x() * scale_));
    const int cy = static_cast<int>(std::floor(pixel.y() * scale_));
    if (cx < 0 || cy < 0 || cx >= width_ || cy >= height_)
        return true;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= width_ || y >= height_)
                continue;
            const float nearest = depth_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)];
            if (viewDepth <= static_cast<double>(nearest) * 1.001 + 1e-4)
                return true;
        }
    }
    return false;
}

std::vector<int> pickElementsInRegion(const cad::Mesh& mesh, cad::SelectionKind kind, const QMatrix4x4& model,
                                      const QMatrix4x4& viewProjection, const QSizeF& size,
                                      const QPolygonF& region, const DepthMap* occluders) {
    std::vector<int> result;
    if (region.size() < 3 || size.width() <= 0 || size.height() <= 0)
        return result;
    const QRectF bounds = region.boundingRect();
    const QMatrix4x4 mvp = viewProjection * model;
    const std::size_t vertexCount = mesh.positions.size() / 3;
    const auto inside = [&](const QPointF& p) {
        return bounds.contains(p) && region.containsPoint(p, Qt::OddEvenFill);
    };
    const auto shown = [&](const QPointF& p, const QVector4D& clip) {
        return !occluders || occluders->visible(p, clip.w());
    };

    switch (kind) {
    case cad::SelectionKind::Vertex: {
        for (std::size_t v = 0; v < vertexCount; ++v) {
            const QVector4D clip = clipOf(mvp, mesh, static_cast<uint32_t>(v));
            if (clip.w() <= kNearW)
                continue;
            const QPointF p = toPixel(clip, size);
            if (inside(p) && shown(p, clip))
                result.push_back(static_cast<int>(v));
        }
        break;
    }
    case cad::SelectionKind::Edge: {
        const auto edges = cad::uniqueEdges(mesh);
        std::vector<QVector4D> clips(vertexCount);
        for (std::size_t v = 0; v < vertexCount; ++v)
            clips[v] = clipOf(mvp, mesh, static_cast<uint32_t>(v));
        for (std::size_t e = 0; e < edges.size(); ++e) {
            if (edges[e][0] >= vertexCount || edges[e][1] >= vertexCount)
                continue;
            const QVector4D& a = clips[edges[e][0]];
            const QVector4D& b = clips[edges[e][1]];
            if (a.w() <= kNearW || b.w() <= kNearW)
                continue;
            const QPointF pa = toPixel(a, size), pb = toPixel(b, size);
            const QRectF box = QRectF(pa, pb).normalized().adjusted(-1, -1, 1, 1);
            if (!box.intersects(bounds))
                continue;
            const double length = std::hypot(pb.x() - pa.x(), pb.y() - pa.y());
            const int steps = std::clamp(static_cast<int>(length / 4.0), 1, 96);
            for (int i = 0; i <= steps; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(steps);
                const QVector4D clip = a + (b - a) * t;
                const QPointF p = toPixel(clip, size);
                if (inside(p) && shown(p, clip)) {
                    result.push_back(static_cast<int>(e));
                    break;
                }
            }
        }
        break;
    }
    case cad::SelectionKind::Face: {
        std::size_t cursor = 0;
        for (std::size_t f = 0; f < mesh.faceSizes.size(); ++f) {
            const std::size_t n = mesh.faceSizes[f];
            if (cursor + n > mesh.faceIndices.size())
                break;
            const uint32_t* ids = mesh.faceIndices.data() + cursor;
            cursor += n;
            if (n < 3)
                continue;
            QVector4D sum;
            bool usable = true;
            for (std::size_t i = 0; i < n; ++i) {
                if (ids[i] >= vertexCount) {
                    usable = false;
                    break;
                }
                sum += clipOf(mvp, mesh, ids[i]);
            }
            if (!usable)
                continue;
            const QVector4D clip = sum / static_cast<float>(n);
            if (clip.w() <= kNearW)
                continue;
            const QPointF p = toPixel(clip, size);
            if (inside(p) && shown(p, clip))
                result.push_back(static_cast<int>(f));
        }
        break;
    }
    }
    return result;
}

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

int pickStageObject(const std::vector<StagePoint>& points, const QMatrix4x4& viewProjection, const QSizeF& size,
                    const QPointF& pixel) {
    constexpr double kRadius = 16.0;
    int best = 0;
    double bestDistance = kRadius;
    for (const StagePoint& point : points) {
        const QVector4D clip = viewProjection * QVector4D(static_cast<float>(point.position[0]),
                                                          static_cast<float>(point.position[1]),
                                                          static_cast<float>(point.position[2]), 1.0f);
        if (clip.w() <= 1e-6f)
            continue;
        const QPointF screen((clip.x() / clip.w() * 0.5 + 0.5) * size.width(),
                             (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * size.height());
        const double d = std::hypot(screen.x() - pixel.x(), screen.y() - pixel.y());
        if (d <= bestDistance) {
            bestDistance = d;
            best = point.id;
        }
    }
    return best;
}

}  // namespace app
