#include <cad/blocks.h>

#include <algorithm>
#include <functional>
#include <set>

#include "shapes.h"

#include <cmath>
#include <utility>

namespace cad {

namespace {

constexpr double kRange = 1e6;
constexpr double kMinSize = 1e-3;
constexpr double kMaxSize = 1e6;
constexpr double kMaxAngle = 3600.0;

const char* const kShapeGroup = "Bentuk";
const char* const kTransformGroup = "Transform";
const char* const kColorGroup = "Warna";
const char* const kPivotGroup = "Titik asal";

struct Triple {
    const char* suffixes[3];
    const char* labels[3];
};

constexpr Triple kXyz{{"x", "y", "z"}, {"X", "Y", "Z"}};
constexpr Triple kRgb{{"r", "g", "b"}, {"R", "G", "B"}};

void number(std::vector<ParamDesc>& out, std::string id, std::string label, double def, double min,
            double max) {
    out.push_back({std::move(id), label, label, kShapeGroup, ParamKind::Float, def, min, max});
}

void integer(std::vector<ParamDesc>& out, std::string id, std::string label, double def, double min,
             double max) {
    out.push_back({std::move(id), label, label, kShapeGroup, ParamKind::Int, def, min, max});
}

void triple(std::vector<ParamDesc>& out, const std::string& row, const char* group,
            const std::string& prefix, const Triple& names, ParamKind kind, const double (&defs)[3],
            double min, double max) {
    for (int i = 0; i < 3; ++i)
        out.push_back({prefix + "." + names.suffixes[i], names.labels[i], row, group, kind, defs[i], min, max});
}

BlockType make(std::string id, std::string label, BlockCategory category, std::vector<ParamDesc> shape,
               double defaultZ, BlockType::Builder builder, BlockType::Warner warner = nullptr) {
    const double position[3] = {0, 0, defaultZ};
    const double rotation[3] = {0, 0, 0};
    const double scale[3] = {1, 1, 1};
    const double color[3] = {204, 204, 204};
    triple(shape, "Posisi", kTransformGroup, "pos", kXyz, ParamKind::Float, position, -kRange, kRange);
    triple(shape, "Rotasi (derajat)", kTransformGroup, "rot", kXyz, ParamKind::Float, rotation, -kMaxAngle,
           kMaxAngle);
    triple(shape, "Skala", kTransformGroup, "scale", kXyz, ParamKind::Float, scale, kMinSize, kMaxSize);
    triple(shape, "Warna (0-255)", kColorGroup, "color", kRgb, ParamKind::Int, color, 0, 255);
    shape.push_back({"pivot", "Titik asal", "Titik asal", kPivotGroup, ParamKind::Choice, 0, 0, 3,
                     {"Titik asal mesh", "Pusat kotak batas", "Pusat massa", "Manual"}});
    const double pivotAt[3] = {0, 0, 0};
    triple(shape, "Titik asal manual", kPivotGroup, "pivotAt", kXyz, ParamKind::Float, pivotAt, -kRange, kRange);

    BlockType type;
    type.id = std::move(id);
    type.label = std::move(label);
    type.category = category;
    type.params = std::move(shape);
    type.builder = builder;
    type.warner = warner;
    return type;
}

std::vector<BlockType> createTypes() {
    std::vector<BlockType> types;

    {
        std::vector<ParamDesc> p;
        const double a[3] = {0, 0, 0};
        const double b[3] = {10, 0, 0};
        const double c[3] = {0, 10, 0};
        triple(p, "Titik A", kShapeGroup, "a", kXyz, ParamKind::Float, a, -kRange, kRange);
        triple(p, "Titik B", kShapeGroup, "b", kXyz, ParamKind::Float, b, -kRange, kRange);
        triple(p, "Titik C", kShapeGroup, "c", kXyz, ParamKind::Float, c, -kRange, kRange);
        types.push_back(make("triangle", "Segitiga", BlockCategory::Basic, std::move(p), 0, &triangleMesh,
                             &triangleWarning));
    }
    {
        std::vector<ParamDesc> p;
        types.push_back(make("rectangle", "Persegi Panjang", BlockCategory::Basic, std::move(p), 0,
                             &rectangleMesh));
    }
    {
        std::vector<ParamDesc> p;
        number(p, "radius", "Radius", 5, kMinSize, kMaxSize);
        integer(p, "sides", "Jumlah sisi", 6, 3, 256);
        types.push_back(make("polygon", "Poligon", BlockCategory::Basic, std::move(p), 0, &polygonMesh));
    }
    {
        std::vector<ParamDesc> p;
        number(p, "radius", "Radius", 5, kMinSize, kMaxSize);
        integer(p, "segments", "Segmen", 32, 3, 1024);
        types.push_back(make("circle", "Lingkaran", BlockCategory::Basic, std::move(p), 0, &circleMesh));
    }
    {
        std::vector<ParamDesc> p;
        types.push_back(make("cube", "Kubus", BlockCategory::Advanced, std::move(p), 5, &cubeMesh));
    }
    {
        std::vector<ParamDesc> p;
        number(p, "radius", "Radius", 5, kMinSize, kMaxSize);
        integer(p, "segments", "Segmen", 24, 3, 256);
        integer(p, "rings", "Cincin", 12, 2, 256);
        types.push_back(make("sphere", "Bola", BlockCategory::Advanced, std::move(p), 5, &sphereMesh));
    }
    {
        std::vector<ParamDesc> p;
        number(p, "radius", "Radius", 5, kMinSize, kMaxSize);
        number(p, "height", "Tinggi", 10, kMinSize, kMaxSize);
        integer(p, "segments", "Segmen", 32, 3, 256);
        types.push_back(make("cylinder", "Tabung", BlockCategory::Advanced, std::move(p), 5, &cylinderMesh));
    }
    {
        std::vector<ParamDesc> p;
        number(p, "radius", "Radius", 5, kMinSize, kMaxSize);
        number(p, "height", "Tinggi", 10, kMinSize, kMaxSize);
        integer(p, "segments", "Segmen", 32, 3, 256);
        types.push_back(make("cone", "Kerucut", BlockCategory::Advanced, std::move(p), 5, &coneMesh));
    }
    {
        std::vector<ParamDesc> p;
        number(p, "major", "Radius utama", 8, kMinSize, kMaxSize);
        number(p, "minor", "Radius tabung", 2, kMinSize, kMaxSize);
        integer(p, "major_segments", "Segmen utama", 32, 3, 256);
        integer(p, "minor_segments", "Segmen tabung", 16, 3, 128);
        types.push_back(make("torus", "Torus", BlockCategory::Advanced, std::move(p), 2, &torusMesh,
                             &torusWarning));
    }
    {
        BlockType mesh = make("mesh", "Mesh impor", BlockCategory::Data, {}, 0, nullptr);
        mesh.usesMesh = true;
        types.push_back(std::move(mesh));
    }
    return types;
}

}  // namespace

ParamView::ParamView(const std::vector<ParamDesc>& params, const std::vector<double>& values)
    : params_(params), values_(values) {}

double ParamView::number(std::string_view id) const {
    for (std::size_t i = 0; i < params_.size() && i < values_.size(); ++i)
        if (params_[i].id == id)
            return values_[i];
    return 0.0;
}

int ParamView::integer(std::string_view id) const {
    return static_cast<int>(std::llround(number(id)));
}

const std::vector<BlockType>& blockTypes() {
    static const std::vector<BlockType> types = createTypes();
    return types;
}

const BlockType* findBlockType(std::string_view id) {
    for (const BlockType& type : blockTypes())
        if (type.id == id)
            return &type;
    return nullptr;
}

std::string_view categoryLabel(BlockCategory category) {
    switch (category) {
    case BlockCategory::Basic:
        return "Mesh dasar";
    case BlockCategory::Advanced:
        return "Mesh lanjutan";
    case BlockCategory::High:
        return "Mesh tinggi";
    case BlockCategory::Data:
        return "Data";
    }
    return {};
}

Block makeBlock(std::string_view typeId) {
    Block block;
    const BlockType* type = findBlockType(typeId);
    if (!type)
        return block;
    block.type = type->id;
    block.values.reserve(type->params.size());
    for (const ParamDesc& param : type->params)
        block.values.push_back(param.def);
    return block;
}

namespace {

void collectIds(const Block& block, std::set<int>& ids) {
    if (block.id > 0)
        ids.insert(block.id);
    for (const Block& child : block.children)
        collectIds(child, ids);
}

void fillIds(Block& block, std::set<int>& seen, int& next) {
    if (block.id <= 0 || !seen.insert(block.id).second) {
        while (seen.count(next))
            ++next;
        block.id = next;
        seen.insert(next);
    }
    for (Block& child : block.children)
        fillIds(child, seen, next);
}

void dropTargets(Block& block, const std::set<int>& ids) {
    block.merges.erase(std::remove_if(block.merges.begin(), block.merges.end(),
                                      [&](const MergeRef& ref) { return ids.count(ref.target) > 0; }),
                       block.merges.end());
    for (Block& child : block.children)
        dropTargets(child, ids);
}

}  // namespace

void ensureBlockIds(Document& document) {
    std::set<int> seen;
    int next = 1;
    for (Block& block : document.blocks)
        fillIds(block, seen, next);
}

void assignFreshIds(Block& block, Document& document) {
    std::set<int> used;
    for (const Block& other : document.blocks)
        collectIds(other, used);
    int next = 1;
    std::function<void(Block&)> assign = [&](Block& b) {
        while (used.count(next))
            ++next;
        b.id = next;
        used.insert(next);
        for (Block& child : b.children)
            assign(child);
    };
    assign(block);
}

void removeMergeTargets(Document& document, const Block& removed) {
    std::set<int> ids;
    collectIds(removed, ids);
    for (Block& block : document.blocks)
        dropTargets(block, ids);
}

int paramIndex(const BlockType& type, std::string_view paramId) {
    for (std::size_t i = 0; i < type.params.size(); ++i)
        if (type.params[i].id == paramId)
            return static_cast<int>(i);
    return -1;
}

bool setParam(Block& block, std::string_view paramId, double value) {
    const BlockType* type = findBlockType(block.type);
    if (!type)
        return false;
    const int index = paramIndex(*type, paramId);
    if (index < 0 || static_cast<std::size_t>(index) >= block.values.size())
        return false;
    block.values[static_cast<std::size_t>(index)] = value;
    return true;
}

}  // namespace cad
