#include <cad/blocks.h>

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

    const std::size_t triangleCount = mesh.indices.size() / 3;
    const auto offset = static_cast<uint32_t>(vertexCount);
    mesh.indices.reserve(mesh.indices.size() * 2);
    for (std::size_t t = 0; t < triangleCount; ++t) {
        const uint32_t a = mesh.indices[t * 3], b = mesh.indices[t * 3 + 1], c = mesh.indices[t * 3 + 2];
        mesh.indices.push_back(c + offset);
        mesh.indices.push_back(b + offset);
        mesh.indices.push_back(a + offset);
    }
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
    return modifier;
}

}  // namespace cad
