#include <array>
#include <cad/mesh_ops.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <unordered_map>

namespace cad {

namespace {

struct V3 {
    double x = 0, y = 0, z = 0;
};

V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double length(V3 a) { return std::sqrt(dot(a, a)); }

V3 point(const Mesh& m, uint32_t i) {
    return {m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2]};
}

void emit(std::vector<uint32_t>& out, uint32_t a, uint32_t b, uint32_t c) {
    out.push_back(a);
    out.push_back(b);
    out.push_back(c);
}

void triangulateFace(const Mesh& m, const uint32_t* v, std::size_t n, std::vector<uint32_t>& out) {
    if (n < 3)
        return;
    if (n == 3) {
        emit(out, v[0], v[1], v[2]);
        return;
    }
    if (n == 4) {
        const V3 d02 = point(m, v[0]) - point(m, v[2]);
        const V3 d13 = point(m, v[1]) - point(m, v[3]);
        if (dot(d13, d13) < dot(d02, d02) * (1.0 - 1e-9)) {
            emit(out, v[0], v[1], v[3]);
            emit(out, v[1], v[2], v[3]);
        } else {
            emit(out, v[0], v[1], v[2]);
            emit(out, v[0], v[2], v[3]);
        }
        return;
    }

    V3 normal;
    for (std::size_t i = 0; i < n; ++i) {
        const V3 a = point(m, v[i]);
        const V3 b = point(m, v[(i + 1) % n]);
        normal.x += (a.y - b.y) * (a.z + b.z);
        normal.y += (a.z - b.z) * (a.x + b.x);
        normal.z += (a.x - b.x) * (a.y + b.y);
    }
    const double normalLength = length(normal);

    bool convex = true;
    if (normalLength > 1e-18) {
        for (std::size_t i = 0; i < n && convex; ++i) {
            const V3 p = point(m, v[(i + n - 1) % n]);
            const V3 q = point(m, v[i]);
            const V3 r = point(m, v[(i + 1) % n]);
            const V3 c = cross(q - p, r - q);
            if (dot(c, normal) < -1e-9 * length(c) * normalLength)
                convex = false;
        }
    }

    if (convex || normalLength <= 1e-18) {
        for (std::size_t i = 1; i + 1 < n; ++i)
            emit(out, v[0], v[i], v[i + 1]);
        return;
    }

    std::vector<uint32_t> ring(v, v + n);
    while (ring.size() > 3) {
        bool clipped = false;
        const std::size_t count = ring.size();
        for (std::size_t k = 0; k < count && !clipped; ++k) {
            const uint32_t ia = ring[(k + count - 1) % count], ib = ring[k], ic = ring[(k + 1) % count];
            const V3 a = point(m, ia), b = point(m, ib), c = point(m, ic);
            if (dot(cross(b - a, c - a), normal) <= 1e-12 * normalLength)
                continue;
            bool blocked = false;
            for (std::size_t q = 0; q < count && !blocked; ++q) {
                const uint32_t iq = ring[q];
                if (iq == ia || iq == ib || iq == ic)
                    continue;
                const V3 p = point(m, iq);
                blocked = dot(cross(b - a, p - a), normal) > 0 && dot(cross(c - b, p - b), normal) > 0 &&
                          dot(cross(a - c, p - c), normal) > 0;
            }
            if (blocked)
                continue;
            emit(out, ia, ib, ic);
            ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(k));
            clipped = true;
        }
        if (!clipped) {
            for (std::size_t i = 1; i + 1 < ring.size(); ++i)
                emit(out, ring[0], ring[i], ring[i + 1]);
            return;
        }
    }
    emit(out, ring[0], ring[1], ring[2]);
}

struct Edge {
    uint32_t a = 0, b = 0;
    int faces[2] = {-1, -1};
    int count = 0;
};

uint64_t edgeKey(uint32_t a, uint32_t b) {
    if (a > b)
        std::swap(a, b);
    return (static_cast<uint64_t>(a) << 32) | b;
}

bool subdivideOnce(Mesh& m, const SubdivisionOptions& options) {
    const std::size_t vertexCount = m.positions.size() / 3;
    const std::size_t faceCount = m.faceSizes.size();

    std::vector<std::size_t> start(faceCount + 1, 0);
    for (std::size_t f = 0; f < faceCount; ++f)
        start[f + 1] = start[f] + m.faceSizes[f];
    if (start[faceCount] != m.faceIndices.size())
        return false;

    std::vector<Edge> edges;
    std::unordered_map<uint64_t, uint32_t> edgeIds;
    std::vector<uint32_t> cornerEdge(m.faceIndices.size(), 0);
    for (std::size_t f = 0; f < faceCount; ++f) {
        const std::size_t n = m.faceSizes[f];
        if (n < 3)
            continue;
        for (std::size_t i = 0; i < n; ++i) {
            const uint32_t a = m.faceIndices[start[f] + i];
            const uint32_t b = m.faceIndices[start[f] + (i + 1) % n];
            const auto [it, inserted] = edgeIds.try_emplace(edgeKey(a, b), static_cast<uint32_t>(edges.size()));
            if (inserted) {
                Edge e;
                e.a = std::min(a, b);
                e.b = std::max(a, b);
                edges.push_back(e);
            }
            Edge& e = edges[it->second];
            if (e.count < 2)
                e.faces[e.count] = static_cast<int>(f);
            ++e.count;
            cornerEdge[start[f] + i] = it->second;
        }
    }

    std::vector<V3> facePoints(faceCount);
    for (std::size_t f = 0; f < faceCount; ++f) {
        const std::size_t n = m.faceSizes[f];
        V3 sum;
        for (std::size_t i = 0; i < n; ++i)
            sum = sum + point(m, m.faceIndices[start[f] + i]);
        facePoints[f] = n > 0 ? sum * (1.0 / static_cast<double>(n)) : V3{};
    }

    std::vector<V3> edgePoints(edges.size());
    for (std::size_t e = 0; e < edges.size(); ++e) {
        const V3 pa = point(m, edges[e].a), pb = point(m, edges[e].b);
        if (edges[e].count == 2 && !options.simple)
            edgePoints[e] = (pa + pb + facePoints[static_cast<std::size_t>(edges[e].faces[0])] +
                             facePoints[static_cast<std::size_t>(edges[e].faces[1])]) *
                            0.25;
        else
            edgePoints[e] = (pa + pb) * 0.5;
    }

    std::vector<std::vector<uint32_t>> vertexFaces(vertexCount), vertexEdges(vertexCount);
    for (std::size_t f = 0; f < faceCount; ++f)
        for (std::size_t i = 0; i < m.faceSizes[f]; ++i)
            vertexFaces[m.faceIndices[start[f] + i]].push_back(static_cast<uint32_t>(f));
    for (std::size_t e = 0; e < edges.size(); ++e) {
        vertexEdges[edges[e].a].push_back(static_cast<uint32_t>(e));
        vertexEdges[edges[e].b].push_back(static_cast<uint32_t>(e));
    }

    std::vector<V3> vertexPoints(vertexCount);
    for (std::size_t v = 0; v < vertexCount; ++v) {
        const V3 p = point(m, static_cast<uint32_t>(v));
        vertexPoints[v] = p;
        const auto& incident = vertexEdges[v];
        if (incident.empty())
            continue;

        bool nonManifold = false;
        std::vector<uint32_t> boundary;
        for (const uint32_t e : incident) {
            if (edges[e].count > 2)
                nonManifold = true;
            else if (edges[e].count == 1)
                boundary.push_back(e);
        }
        if (nonManifold || options.simple)
            continue;

        if (boundary.empty()) {
            const double n = static_cast<double>(incident.size());
            if (n < 3)
                continue;
            V3 q, r;
            for (const uint32_t f : vertexFaces[v])
                q = q + facePoints[f];
            q = q * (1.0 / static_cast<double>(vertexFaces[v].size()));
            for (const uint32_t e : incident)
                r = r + (point(m, edges[e].a) + point(m, edges[e].b)) * 0.5;
            r = r * (1.0 / n);
            vertexPoints[v] = (q + r * 2.0 + p * (n - 3.0)) * (1.0 / n);
        } else if (boundary.size() == 2) {
            if (options.keepCorners && vertexFaces[v].size() == 1)
                continue;
            const auto other = [&](uint32_t e) { return edges[e].a == v ? edges[e].b : edges[e].a; };
            vertexPoints[v] = (p * 6.0 + point(m, other(boundary[0])) + point(m, other(boundary[1]))) * 0.125;
        }
    }

    Mesh out;
    out.positions.reserve((vertexCount + edges.size() + faceCount) * 3);
    const auto push = [&out](const V3& p) {
        out.positions.push_back(static_cast<float>(p.x));
        out.positions.push_back(static_cast<float>(p.y));
        out.positions.push_back(static_cast<float>(p.z));
    };
    for (const V3& p : vertexPoints)
        push(p);
    for (const V3& p : edgePoints)
        push(p);
    for (const V3& p : facePoints)
        push(p);

    const auto edgeBase = static_cast<uint32_t>(vertexCount);
    const auto faceBase = static_cast<uint32_t>(vertexCount + edges.size());
    for (std::size_t f = 0; f < faceCount; ++f) {
        const std::size_t n = m.faceSizes[f];
        if (n < 3)
            continue;
        for (std::size_t i = 0; i < n; ++i) {
            const uint32_t quad[4] = {m.faceIndices[start[f] + i], edgeBase + cornerEdge[start[f] + i],
                                      faceBase + static_cast<uint32_t>(f),
                                      edgeBase + cornerEdge[start[f] + (i + n - 1) % n]};
            addFace(out, quad, 4);
        }
    }
    std::vector<uint32_t> loose;
    auto next = static_cast<uint32_t>(out.positions.size() / 3);
    for (std::size_t i = 0; i + 1 < m.looseEdges.size(); i += 2) {
        const uint32_t a = m.looseEdges[i], b = m.looseEdges[i + 1];
        if (a == b || a >= vertexCount || b >= vertexCount)
            continue;
        push((vertexPoints[a] + vertexPoints[b]) * 0.5);
        loose.insert(loose.end(), {a, next, next, b});
        ++next;
    }
    out.looseEdges = std::move(loose);
    m = std::move(out);
    triangulate(m);
    return true;
}

void moveToLimit(Mesh& m) {
    const std::size_t vertexCount = m.positions.size() / 3;
    std::unordered_map<uint64_t, int> edgeCount;
    std::vector<std::vector<uint32_t>> neighbors(vertexCount);
    std::vector<V3> diagonals(vertexCount);
    std::vector<uint32_t> faceCount(vertexCount, 0);
    std::vector<bool> allQuads(vertexCount, true);

    std::size_t cursor = 0;
    for (const uint32_t n : m.faceSizes) {
        const uint32_t* v = m.faceIndices.data() + cursor;
        cursor += n;
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t a = v[i], b = v[(i + 1) % n];
            ++edgeCount[edgeKey(a, b)];
            ++faceCount[a];
            if (n != 4) {
                allQuads[a] = false;
                continue;
            }
            diagonals[a] = diagonals[a] + point(m, v[(i + 2) % 4]);
        }
    }
    cursor = 0;
    std::vector<std::vector<uint32_t>> adjacent(vertexCount);
    for (const uint32_t n : m.faceSizes) {
        const uint32_t* v = m.faceIndices.data() + cursor;
        cursor += n;
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t a = v[i], b = v[(i + 1) % n];
            for (const auto& [x, y] : {std::pair{a, b}, std::pair{b, a}}) {
                auto& list = adjacent[x];
                if (std::find(list.begin(), list.end(), y) == list.end())
                    list.push_back(y);
            }
        }
    }

    std::vector<float> result = m.positions;
    for (std::size_t v = 0; v < vertexCount; ++v) {
        const V3 p = point(m, static_cast<uint32_t>(v));
        V3 sum;
        bool boundary = false;
        std::vector<uint32_t> boundaryNeighbors;
        for (const uint32_t w : adjacent[v]) {
            sum = sum + point(m, w);
            const int count = edgeCount[edgeKey(static_cast<uint32_t>(v), w)];
            if (count == 1) {
                boundary = true;
                boundaryNeighbors.push_back(w);
            } else if (count > 2) {
                boundary = true;
                boundaryNeighbors.assign(3, 0);
            }
        }
        V3 q = p;
        if (boundary) {
            if (boundaryNeighbors.size() != 2)
                continue;
            q = (p * 4.0 + point(m, boundaryNeighbors[0]) + point(m, boundaryNeighbors[1])) * (1.0 / 6.0);
        } else {
            const double n = static_cast<double>(adjacent[v].size());
            if (n < 3 || !allQuads[v] || faceCount[v] != adjacent[v].size())
                continue;
            q = (p * (n * n) + sum * 4.0 + diagonals[v]) * (1.0 / (n * (n + 5.0)));
        }
        result[v * 3] = static_cast<float>(q.x);
        result[v * 3 + 1] = static_cast<float>(q.y);
        result[v * 3 + 2] = static_cast<float>(q.z);
    }
    m.positions = std::move(result);
    triangulate(m);
}

}  // namespace

void addFace(Mesh& mesh, std::initializer_list<uint32_t> vertices) {
    addFace(mesh, vertices.begin(), vertices.size());
}

void addFace(Mesh& mesh, const uint32_t* vertices, std::size_t count) {
    mesh.faceSizes.push_back(static_cast<uint32_t>(count));
    mesh.faceIndices.insert(mesh.faceIndices.end(), vertices, vertices + count);
}

void triangulate(Mesh& mesh) {
    if (mesh.faceSizes.empty())
        return;
    std::vector<uint32_t> out;
    out.reserve(mesh.faceIndices.size() * 3);
    std::size_t cursor = 0;
    const std::size_t vertexCount = mesh.positions.size() / 3;
    for (const uint32_t n : mesh.faceSizes) {
        if (cursor + n > mesh.faceIndices.size())
            break;
        const uint32_t* v = mesh.faceIndices.data() + cursor;
        cursor += n;
        bool valid = true;
        for (uint32_t i = 0; i < n; ++i)
            valid = valid && v[i] < vertexCount;
        if (valid)
            triangulateFace(mesh, v, n, out);
    }
    mesh.indices = std::move(out);
}

void ensureFaces(Mesh& mesh) {
    if (!mesh.faceSizes.empty() || mesh.indices.empty())
        return;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3)
        addFace(mesh, mesh.indices.data() + t, 3);
}

void subdivide(Mesh& mesh, const SubdivisionOptions& options) {
    constexpr std::size_t kMaxFaces = 3000000;
    ensureFaces(mesh);
    mesh.normals.clear();
    for (int level = 0; level < options.levels; ++level) {
        std::size_t next = 0;
        for (const uint32_t n : mesh.faceSizes)
            if (n >= 3)
                next += n;
        if (next > kMaxFaces || !subdivideOnce(mesh, options))
            break;
    }
    if (options.limit && !options.simple)
        moveToLimit(mesh);
}

}  // namespace cad

namespace cad {

Mesh bakeTransform(const Mesh& source, const float m[16]) {
    Mesh mesh = source;
    ensureFaces(mesh);
    const std::size_t count = mesh.positions.size() / 3;
    for (std::size_t v = 0; v < count; ++v) {
        const double x = mesh.positions[v * 3], y = mesh.positions[v * 3 + 1], z = mesh.positions[v * 3 + 2];
        mesh.positions[v * 3] = static_cast<float>(m[0] * x + m[4] * y + m[8] * z + m[12]);
        mesh.positions[v * 3 + 1] = static_cast<float>(m[1] * x + m[5] * y + m[9] * z + m[13]);
        mesh.positions[v * 3 + 2] = static_cast<float>(m[2] * x + m[6] * y + m[10] * z + m[14]);
    }
    mesh.normals.clear();

    const double det = double(m[0]) * (double(m[5]) * m[10] - double(m[9]) * m[6]) -
                       double(m[4]) * (double(m[1]) * m[10] - double(m[9]) * m[2]) +
                       double(m[8]) * (double(m[1]) * m[6] - double(m[5]) * m[2]);
    if (det < 0) {
        std::size_t cursor = 0;
        for (const uint32_t n : mesh.faceSizes) {
            std::reverse(mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(cursor),
                         mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(cursor + n));
            cursor += n;
        }
    }
    triangulate(mesh);
    return mesh;
}

std::array<double, 3> boundsCenter(const Mesh& mesh) {
    const std::size_t count = mesh.positions.size() / 3;
    if (count == 0)
        return {0, 0, 0};
    std::array<double, 3> lo{}, hi{};
    for (std::size_t k = 0; k < 3; ++k)
        lo[k] = hi[k] = mesh.positions[k];
    for (std::size_t v = 1; v < count; ++v)
        for (std::size_t k = 0; k < 3; ++k) {
            lo[k] = std::min<double>(lo[k], mesh.positions[v * 3 + k]);
            hi[k] = std::max<double>(hi[k], mesh.positions[v * 3 + k]);
        }
    return {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5};
}

std::array<double, 3> massCenter(const Mesh& mesh) {
    const std::array<double, 3> reference = boundsCenter(mesh);
    double volume = 0.0, area = 0.0;
    std::array<double, 3> volumeSum{}, areaSum{};
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        double p[3][3];
        for (std::size_t i = 0; i < 3; ++i)
            for (std::size_t k = 0; k < 3; ++k)
                p[i][k] = static_cast<double>(mesh.positions[mesh.indices[t + i] * 3 + k]) - reference[k];
        const double cx = p[1][1] * p[2][2] - p[1][2] * p[2][1];
        const double cy = p[1][2] * p[2][0] - p[1][0] * p[2][2];
        const double cz = p[1][0] * p[2][1] - p[1][1] * p[2][0];
        const double tetra = (p[0][0] * cx + p[0][1] * cy + p[0][2] * cz) / 6.0;
        const double ux = p[1][0] - p[0][0], uy = p[1][1] - p[0][1], uz = p[1][2] - p[0][2];
        const double vx = p[2][0] - p[0][0], vy = p[2][1] - p[0][1], vz = p[2][2] - p[0][2];
        const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        const double triangleArea = 0.5 * std::sqrt(nx * nx + ny * ny + nz * nz);
        volume += tetra;
        area += triangleArea;
        for (std::size_t k = 0; k < 3; ++k) {
            volumeSum[k] += tetra * (p[0][k] + p[1][k] + p[2][k]) * 0.25;
            areaSum[k] += triangleArea * (p[0][k] + p[1][k] + p[2][k]) / 3.0;
        }
    }
    std::array<double, 3> out = reference;
    if (isClosedMesh(mesh) && std::fabs(volume) > 1e-12) {
        for (std::size_t k = 0; k < 3; ++k)
            out[k] += volumeSum[k] / volume;
    } else if (area > 1e-12) {
        for (std::size_t k = 0; k < 3; ++k)
            out[k] += areaSum[k] / area;
    }
    return out;
}

}  // namespace cad
