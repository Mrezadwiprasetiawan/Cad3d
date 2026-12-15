#include <cad/selection.h>

#include <cad/mesh_ops.h>

#include <cmath>
#include <cstdio>
#include <set>

namespace cad {

namespace {

struct Vec {
    double x = 0, y = 0, z = 0;
};

Vec at(const Mesh& m, uint32_t i) {
    return {m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2]};
}

std::string number(double v) {
    if (std::abs(v) < 5e-7)
        v = 0.0;
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.4g", v);
    return buffer;
}

std::string vecText(const Vec& v) {
    return "(" + number(v.x) + ", " + number(v.y) + ", " + number(v.z) + ")";
}

bool faceRange(const Mesh& m, int index, std::size_t& begin, std::size_t& size) {
    if (index < 0 || static_cast<std::size_t>(index) >= m.faceSizes.size())
        return false;
    begin = 0;
    for (int f = 0; f < index; ++f)
        begin += m.faceSizes[static_cast<std::size_t>(f)];
    size = m.faceSizes[static_cast<std::size_t>(index)];
    return true;
}

}  // namespace

std::string_view selectionKindLabel(SelectionKind kind) {
    switch (kind) {
    case SelectionKind::Vertex:
        return "Titik";
    case SelectionKind::Edge:
        return "Sisi";
    case SelectionKind::Face:
        return "Wajah";
    }
    return {};
}

std::vector<std::array<uint32_t, 2>> uniqueEdges(const Mesh& mesh) {
    std::vector<std::array<uint32_t, 2>> edges;
    std::set<std::pair<uint32_t, uint32_t>> seen;
    std::size_t cursor = 0;
    for (const uint32_t n : mesh.faceSizes) {
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t a = mesh.faceIndices[cursor + i];
            const uint32_t b = mesh.faceIndices[cursor + (i + 1) % n];
            if (seen.insert({std::min(a, b), std::max(a, b)}).second)
                edges.push_back({a, b});
        }
        cursor += n;
    }
    for (std::size_t i = 0; i + 1 < mesh.looseEdges.size(); i += 2) {
        const uint32_t a = mesh.looseEdges[i], b = mesh.looseEdges[i + 1];
        if (a != b && seen.insert({std::min(a, b), std::max(a, b)}).second)
            edges.push_back({a, b});
    }
    return edges;
}

int elementCount(const Mesh& mesh, SelectionKind kind) {
    switch (kind) {
    case SelectionKind::Vertex:
        return static_cast<int>(mesh.positions.size() / 3);
    case SelectionKind::Edge:
        return static_cast<int>(uniqueEdges(mesh).size());
    case SelectionKind::Face:
        return static_cast<int>(mesh.faceSizes.size());
    }
    return 0;
}

std::vector<uint32_t> elementVertices(const Mesh& mesh, SelectionKind kind, int index) {
    std::vector<uint32_t> result;
    switch (kind) {
    case SelectionKind::Vertex:
        if (index >= 0 && static_cast<std::size_t>(index) < mesh.positions.size() / 3)
            result.push_back(static_cast<uint32_t>(index));
        break;
    case SelectionKind::Edge: {
        const auto edges = uniqueEdges(mesh);
        if (index >= 0 && static_cast<std::size_t>(index) < edges.size())
            result = {edges[static_cast<std::size_t>(index)][0],
                      edges[static_cast<std::size_t>(index)][1]};
        break;
    }
    case SelectionKind::Face: {
        std::size_t begin = 0, size = 0;
        if (faceRange(mesh, index, begin, size))
            result.assign(mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(begin),
                          mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(begin + size));
        break;
    }
    }
    return result;
}

std::vector<uint32_t> selectionVertices(const Mesh& mesh, const Selection& selection) {
    std::set<uint32_t> unique;
    for (const int index : selection.indices)
        for (const uint32_t v : elementVertices(mesh, selection.kind, index))
            unique.insert(v);
    return {unique.begin(), unique.end()};
}

bool selectionInRange(const Mesh& mesh, const Selection& selection) {
    const int count = elementCount(mesh, selection.kind);
    for (const int index : selection.indices)
        if (index < 0 || index >= count)
            return false;
    return true;
}

ElementInfo describeElementData(const Mesh& mesh, SelectionKind kind, int index) {
    ElementInfo info;
    info.kind = kind;
    info.index = index;
    info.count = elementCount(mesh, kind);
    const std::vector<uint32_t> verts = elementVertices(mesh, kind, index);
    info.vertexCount = static_cast<int>(verts.size());
    if (verts.empty())
        return info;
    info.valid = true;

    Vec center;
    for (const uint32_t v : verts) {
        const Vec p = at(mesh, v);
        center = {center.x + p.x, center.y + p.y, center.z + p.z};
    }
    const double inv = 1.0 / static_cast<double>(verts.size());
    center = {center.x * inv, center.y * inv, center.z * inv};
    info.center[0] = center.x;
    info.center[1] = center.y;
    info.center[2] = center.z;

    if (kind == SelectionKind::Edge) {
        const Vec a = at(mesh, verts[0]), b = at(mesh, verts[1]);
        info.length =
            std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
    } else if (kind == SelectionKind::Face) {
        Vec n;
        for (std::size_t i = 0; i < verts.size(); ++i) {
            const Vec p = at(mesh, verts[i]), q = at(mesh, verts[(i + 1) % verts.size()]);
            n.x += (p.y - q.y) * (p.z + q.z);
            n.y += (p.z - q.z) * (p.x + q.x);
            n.z += (p.x - q.x) * (p.y + q.y);
        }
        const double len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (len > 0)
            n = {n.x / len, n.y / len, n.z / len};
        info.normal[0] = n.x;
        info.normal[1] = n.y;
        info.normal[2] = n.z;
    }
    return info;
}

std::string describeElement(const Mesh& mesh, SelectionKind kind, int index) {
    const ElementInfo info = describeElementData(mesh, kind, index);
    const std::string head = std::string(selectionKindLabel(kind)) + " " + std::to_string(index + 1) + " / " +
                             std::to_string(info.count);
    if (!info.valid)
        return head + " \u00B7 di luar jangkauan";
    const Vec center{info.center[0], info.center[1], info.center[2]};
    switch (kind) {
    case SelectionKind::Vertex:
        return head + " \u00B7 posisi " + vecText(center);
    case SelectionKind::Edge:
        return head + " \u00B7 tengah " + vecText(center) + " \u00B7 panjang " + number(info.length);
    case SelectionKind::Face:
        return head + " \u00B7 " + std::to_string(info.vertexCount) + " titik \u00B7 pusat " + vecText(center) +
               " \u00B7 normal " + vecText({info.normal[0], info.normal[1], info.normal[2]});
    }
    return head;
}

Highlight makeHighlight(const Mesh& mesh, SelectionKind kind, int index) {
    Highlight h;
    h.kind = kind;
    const std::vector<uint32_t> verts = elementVertices(mesh, kind, index);
    auto push = [&](uint32_t v) {
        for (int k = 0; k < 3; ++k)
            h.positions.push_back(mesh.positions[v * 3 + static_cast<uint32_t>(k)]);
    };
    switch (kind) {
    case SelectionKind::Vertex:
    case SelectionKind::Edge:
        for (const uint32_t v : verts)
            push(v);
        break;
    case SelectionKind::Face:
    {
        Mesh patch;
        patch.positions = mesh.positions;
        addFace(patch, verts.data(), verts.size());
        triangulate(patch);
        for (const uint32_t v : patch.indices)
            push(v);
        break;
    }
    }
    return h;
}

}  // namespace cad
