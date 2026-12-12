#include <cad/blocks.h>
#include <cad/mesh_ops.h>
#include <cad/selection.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace cad {

namespace {

constexpr double kRange = 1e6;

void addTriple(std::vector<ParamDesc>& out, const std::string& row, const std::string& group,
               const std::string& prefix, const double (&defaults)[3]) {
    const char* const ids[3] = {"x", "y", "z"};
    const char* const labels[3] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i)
        out.push_back({prefix + "." + ids[i], labels[i], row, group, ParamKind::Float, defaults[i], -kRange, kRange});
}

void mirrorApply(Mesh& mesh, const ParamView& v) {
    double n[3] = {v.number("n.x"), v.number("n.y"), v.number("n.z")};
    const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (double& c : n)
        c /= length;
    const double origin[3] = {v.number("p.x"), v.number("p.y"), v.number("p.z")};

    const std::size_t vertexCount = mesh.positions.size() / 3;
    const bool hasNormals = !mesh.normals.empty() && mesh.normals.size() == mesh.positions.size();

    mesh.positions.reserve(mesh.positions.size() * 2);
    for (std::size_t i = 0; i < vertexCount; ++i) {
        const double p[3] = {mesh.positions[i * 3], mesh.positions[i * 3 + 1], mesh.positions[i * 3 + 2]};
        const double d = (p[0] - origin[0]) * n[0] + (p[1] - origin[1]) * n[1] + (p[2] - origin[2]) * n[2];
        for (int k = 0; k < 3; ++k)
            mesh.positions.push_back(static_cast<float>(p[k] - 2.0 * d * n[k]));
    }

    if (hasNormals) {
        mesh.normals.reserve(mesh.normals.size() * 2);
        for (std::size_t i = 0; i < vertexCount; ++i) {
            const double q[3] = {mesh.normals[i * 3], mesh.normals[i * 3 + 1], mesh.normals[i * 3 + 2]};
            const double d = q[0] * n[0] + q[1] * n[1] + q[2] * n[2];
            for (int k = 0; k < 3; ++k)
                mesh.normals.push_back(static_cast<float>(q[k] - 2.0 * d * n[k]));
        }
    }

    ensureFaces(mesh);
    const auto offset = static_cast<uint32_t>(vertexCount);
    const std::size_t faceCount = mesh.faceSizes.size();
    const std::size_t cornerCount = mesh.faceIndices.size();
    mesh.faceSizes.reserve(faceCount * 2);
    mesh.faceIndices.reserve(cornerCount * 2);
    std::size_t cursor = 0;
    for (std::size_t f = 0; f < faceCount; ++f) {
        const std::size_t n = mesh.faceSizes[f];
        mesh.faceSizes.push_back(static_cast<uint32_t>(n));
        for (std::size_t i = 0; i < n; ++i)
            mesh.faceIndices.push_back(mesh.faceIndices[cursor + n - 1 - i] + offset);
        cursor += n;
    }
    triangulate(mesh);
}

void subdivisionApply(Mesh& mesh, const ParamView& v) {
    SubdivisionOptions options;
    options.levels = v.integer("level");
    options.simple = v.integer("type") == 1;
    options.keepCorners = v.integer("boundary") == 1;
    options.limit = v.integer("limit") == 1;
    subdivide(mesh, options);
}

std::string moveApply(Mesh& mesh, const ParamView& v, const Selection& selection) {
    const std::vector<uint32_t> verts = selectionVertices(mesh, selection);
    const double offset[3] = {v.number("d.x"), v.number("d.y"), v.number("d.z")};
    for (const uint32_t vertex : verts)
        for (uint32_t k = 0; k < 3; ++k)
            mesh.positions[vertex * 3 + k] += static_cast<float>(offset[k]);
    mesh.normals.clear();
    triangulate(mesh);
    return {};
}

std::string extrudeFace(Mesh& mesh, int faceIndex, double distance) {
    std::size_t begin = 0;
    for (int f = 0; f < faceIndex; ++f)
        begin += mesh.faceSizes[static_cast<std::size_t>(f)];
    const std::size_t size = mesh.faceSizes[static_cast<std::size_t>(faceIndex)];

    const std::vector<uint32_t> ring(mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(begin),
                                     mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(begin + size));
    double n[3] = {0, 0, 0};
    for (std::size_t i = 0; i < size; ++i) {
        const uint32_t a = ring[i], b = ring[(i + 1) % size];
        const double p[3] = {mesh.positions[a * 3], mesh.positions[a * 3 + 1], mesh.positions[a * 3 + 2]};
        const double q[3] = {mesh.positions[b * 3], mesh.positions[b * 3 + 1], mesh.positions[b * 3 + 2]};
        n[0] += (p[1] - q[1]) * (p[2] + q[2]);
        n[1] += (p[2] - q[2]) * (p[0] + q[0]);
        n[2] += (p[0] - q[0]) * (p[1] + q[1]);
    }
    const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (length < 1e-12)
        return "wajah " + std::to_string(faceIndex + 1) + " tidak punya arah normal (luas nol)";

    const auto base = static_cast<uint32_t>(mesh.positions.size() / 3);
    for (const uint32_t vertex : ring)
        for (uint32_t k = 0; k < 3; ++k)
            mesh.positions.push_back(mesh.positions[vertex * 3 + k] + static_cast<float>(n[k] / length * distance));

    for (std::size_t i = 0; i < size; ++i) {
        const uint32_t a = ring[i], b = ring[(i + 1) % size];
        addFace(mesh, {a, b, base + static_cast<uint32_t>((i + 1) % size), base + static_cast<uint32_t>(i)});
        mesh.faceIndices[begin + i] = base + static_cast<uint32_t>(i);
    }
    return {};
}

std::string extrudeApply(Mesh& mesh, const ParamView& v, const Selection& selection) {
    const double distance = v.number("distance");
    if (distance == 0.0)
        return "jarak tidak boleh nol";
    std::vector<int> faces = selection.indices;
    std::sort(faces.begin(), faces.end());
    faces.erase(std::unique(faces.begin(), faces.end()), faces.end());
    for (const int face : faces) {
        const std::string problem = extrudeFace(mesh, face, distance);
        if (!problem.empty())
            return problem;
    }
    mesh.normals.clear();
    triangulate(mesh);
    return {};
}

std::string mirrorCheck(const ParamView& v) {
    const double x = v.number("n.x"), y = v.number("n.y"), z = v.number("n.z");
    if (std::sqrt(x * x + y * y + z * z) < 1e-9)
        return "vektor normal tidak boleh nol";
    return {};
}

std::vector<ModifierType> createModifiers() {
    std::vector<ModifierType> types;

    ModifierType mirror;
    mirror.id = "mirror";
    mirror.label = "Cermin";
    const double normal[3] = {1, 0, 0};
    const double position[3] = {0, 0, 0};
    addTriple(mirror.params, "Normal", "Bidang cermin", "n", normal);
    addTriple(mirror.params, "Posisi", "Bidang cermin", "p", position);
    mirror.apply = &mirrorApply;
    mirror.checker = &mirrorCheck;
    types.push_back(std::move(mirror));


    ModifierType subdivision;
    subdivision.id = "subdivision";
    subdivision.label = "Subdivisi (perhalus)";
    subdivision.params.push_back({"level", "Level", "Level", "Subdivisi", ParamKind::Int, 1, 1, 5});
    subdivision.params.push_back({"type", "Tipe", "Tipe", "Subdivisi", ParamKind::Choice, 0, 0, 1,
                                  {"Catmull-Clark", "Simple"}});
    subdivision.params.push_back({"boundary", "Tepi", "Tepi", "Subdivisi", ParamKind::Choice, 0, 0, 1,
                                  {"Semua halus", "Jaga sudut"}});
    subdivision.params.push_back({"limit", "Limit surface", "Limit surface", "Subdivisi", ParamKind::Bool, 0, 0, 1});
    subdivision.apply = &subdivisionApply;
    types.push_back(std::move(subdivision));

    ModifierType move;
    move.id = "move";
    move.label = "Geser";
    move.usesSelection = true;
    move.defaultKind = SelectionKind::Vertex;
    const double none[3] = {0, 0, 0};
    addTriple(move.params, "Geser", "Geser", "d", none);
    move.applySelected = &moveApply;
    types.push_back(std::move(move));

    ModifierType extrude;
    extrude.id = "extrude";
    extrude.label = "Extrude";
    extrude.selectionKinds = 1u << static_cast<unsigned>(SelectionKind::Face);
    extrude.usesSelection = true;
    extrude.params.push_back({"distance", "Jarak", "Jarak", "Extrude", ParamKind::Float, 1, -kRange, kRange});
    extrude.applySelected = &extrudeApply;
    types.push_back(std::move(extrude));

    return types;
}

}  // namespace

const std::vector<ModifierType>& modifierTypes() {
    static const std::vector<ModifierType> types = createModifiers();
    return types;
}

const ModifierType* findModifierType(std::string_view id) {
    for (const ModifierType& type : modifierTypes())
        if (type.id == id)
            return &type;
    return nullptr;
}

Modifier makeModifier(std::string_view typeId) {
    Modifier modifier;
    const ModifierType* type = findModifierType(typeId);
    if (!type)
        return modifier;
    modifier.type = type->id;
    for (const ParamDesc& param : type->params)
        modifier.values.push_back(param.def);
    if (type->usesSelection) {
        modifier.selection.kind = type->defaultKind;
        modifier.selection.indices = {0};
    }
    return modifier;
}

bool replaceBlockMesh(Block& block, Mesh mesh) {
    const BlockType* type = findBlockType(block.type);
    const BlockType* meshType = findBlockType("mesh");
    if (!type || !meshType || block.values.size() != type->params.size())
        return false;
    Block applied = makeBlock("mesh");
    for (std::size_t p = 0; p < applied.values.size(); ++p) {
        const int source = paramIndex(*type, meshType->params[p].id);
        if (source >= 0)
            applied.values[p] = block.values[static_cast<std::size_t>(source)];
    }
    ensureFaces(mesh);
    block.type = applied.type;
    block.values = std::move(applied.values);
    block.mesh = std::make_shared<const Mesh>(std::move(mesh));
    return true;
}

std::string applyModifiers(Block& block, std::size_t count) {
    const BlockType* type = findBlockType(block.type);
    if (!type)
        return "tipe block tidak dikenal";
    if (count == 0 || count > block.modifiers.size())
        return "jumlah modifier tidak valid";
    if (block.values.size() != type->params.size())
        return "jumlah nilai tidak sesuai";
    if (type->usesMesh && !block.mesh)
        return "block tidak memiliki data mesh";

    Mesh mesh = type->usesMesh ? *block.mesh : type->builder(ParamView(type->params, block.values));
    for (std::size_t m = 0; m < count; ++m) {
        const Modifier& modifier = block.modifiers[m];
        const ModifierType* modifierType = findModifierType(modifier.type);
        if (!modifierType)
            return "tipe modifier tidak dikenal";
        if (modifier.values.size() != modifierType->params.size())
            return modifierType->label + ": jumlah nilai tidak sesuai";
        for (std::size_t p = 0; p < modifierType->params.size(); ++p) {
            const ParamDesc& param = modifierType->params[p];
            if (!(modifier.values[p] >= param.min && modifier.values[p] <= param.max))
                return modifierType->label + ": " + param.label + " di luar rentang";
        }
        const ParamView view(modifierType->params, modifier.values);
        if (modifierType->checker) {
            const std::string problem = modifierType->checker(view);
            if (!problem.empty())
                return modifierType->label + ": " + problem;
        }
        if (!modifierType->usesSelection) {
            modifierType->apply(mesh, view);
            continue;
        }
        if (!(modifierType->selectionKinds & (1u << static_cast<unsigned>(modifier.selection.kind))))
            return modifierType->label + ": jenis seleksi tidak didukung";
        ensureFaces(mesh);
        if (modifier.selection.indices.empty())
            continue;
        if (!selectionInRange(mesh, modifier.selection))
            return modifierType->label + ": ada elemen di luar jangkauan";
        const std::string problem = modifierType->applySelected(mesh, view, modifier.selection);
        if (!problem.empty())
            return modifierType->label + ": " + problem;
    }

    replaceBlockMesh(block, std::move(mesh));
    block.modifiers.erase(block.modifiers.begin(), block.modifiers.begin() + static_cast<std::ptrdiff_t>(count));
    return {};
}

}  // namespace cad
