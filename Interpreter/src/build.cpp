#include <cad/blocks.h>
#include <cad/mesh_ops.h>
#include <cad/selection.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <set>
#include <string>

namespace cad {

namespace {

MergeMode mergeModeOf(int value) {
    return value == 1 ? MergeMode::Subtract : value == 2 ? MergeMode::SubtractReverse : MergeMode::Union;
}

}  // namespace

namespace {

using Mat4 = std::array<double, 16>;

Mat4 identity() {
    Mat4 m{};
    m[0] = m[5] = m[10] = m[15] = 1.0;
    return m;
}

Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k)
                sum += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = sum;
        }
    return r;
}

Mat4 translation(double x, double y, double z) {
    Mat4 m = identity();
    m[12] = x;
    m[13] = y;
    m[14] = z;
    return m;
}

Mat4 scaling(double x, double y, double z) {
    Mat4 m = identity();
    m[0] = x;
    m[5] = y;
    m[10] = z;
    return m;
}

Mat4 inverseAffine(const Mat4& m) {
    const double a = m[0], b = m[4], c = m[8];
    const double d = m[1], e = m[5], f = m[9];
    const double g = m[2], h = m[6], i = m[10];
    const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    Mat4 r = identity();
    if (std::fabs(det) < 1e-300)
        return r;
    const double k = 1.0 / det;
    r[0] = (e * i - f * h) * k;
    r[4] = (c * h - b * i) * k;
    r[8] = (b * f - c * e) * k;
    r[1] = (f * g - d * i) * k;
    r[5] = (a * i - c * g) * k;
    r[9] = (c * d - a * f) * k;
    r[2] = (d * h - e * g) * k;
    r[6] = (b * g - a * h) * k;
    r[10] = (a * e - b * d) * k;
    const double tx = m[12], ty = m[13], tz = m[14];
    r[12] = -(r[0] * tx + r[4] * ty + r[8] * tz);
    r[13] = -(r[1] * tx + r[5] * ty + r[9] * tz);
    r[14] = -(r[2] * tx + r[6] * ty + r[10] * tz);
    return r;
}

Mesh transformMesh(const Mesh& source, const Mat4& m) {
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
    const double det = m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) +
                       m[8] * (m[1] * m[6] - m[5] * m[2]);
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

double radians(double degrees) {
    return degrees * std::numbers::pi / 180.0;
}

Mat4 rotationX(double degrees) {
    const double c = std::cos(radians(degrees)), s = std::sin(radians(degrees));
    Mat4 m = identity();
    m[5] = c;
    m[6] = s;
    m[9] = -s;
    m[10] = c;
    return m;
}

Mat4 rotationY(double degrees) {
    const double c = std::cos(radians(degrees)), s = std::sin(radians(degrees));
    Mat4 m = identity();
    m[0] = c;
    m[2] = -s;
    m[8] = s;
    m[10] = c;
    return m;
}

Mat4 rotationZ(double degrees) {
    const double c = std::cos(radians(degrees)), s = std::sin(radians(degrees));
    Mat4 m = identity();
    m[0] = c;
    m[1] = s;
    m[4] = -s;
    m[5] = c;
    return m;
}

Mat4 composeTransform(const ParamView& v) {
    const Mat4 rotation = multiply(rotationZ(v.number("rot.z")),
                                   multiply(rotationY(v.number("rot.y")), rotationX(v.number("rot.x"))));
    const Mat4 scale = scaling(v.number("scale.x"), v.number("scale.y"), v.number("scale.z"));
    const Mat4 move = translation(v.number("pos.x"), v.number("pos.y"), v.number("pos.z"));
    return multiply(move, multiply(rotation, scale));
}

std::string paramName(const ParamDesc& param) {
    return param.row == param.label ? param.label : param.row + " " + param.label;
}

std::string blockName(int index, const BlockType& type) {
    return "Block " + std::to_string(index + 1) + " (" + type.label + "): ";
}

std::string numberText(double v) {
    std::string s = std::to_string(v);
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0')
            s.pop_back();
        if (!s.empty() && s.back() == '.')
            s.pop_back();
    }
    return s;
}

struct Builder {
    const EvalOptions& options;
    EvalResult& result;
    int counter = 0;
    std::map<int, int> idToIndex;
    std::map<int, const Block*> blockOfIndex;
    std::map<int, const BlockType*> typeOfIndex;
    std::map<int, std::size_t> partOfIndex;
    std::map<int, Mat4> worldOfIndex;

    static int countSubtree(const Block& block) {
        int n = 1;
        for (const Block& child : block.children)
            n += countSubtree(child);
        return n;
    }

    bool cancelled() const { return options.cancel && options.cancel->load(); }

    void visit(const Block& block, const Mat4& parentWorld, int inheritedBone = 0) {
        if (cancelled())
            return;

        const int index = counter++;
        blockOfIndex[index] = &block;
        if (block.id > 0)
            idToIndex.emplace(block.id, index);

        const BlockType* type = findBlockType(block.type);
        if (!type) {
            result.diagnostics.push_back(
                {Severity::Error, index, "Block " + std::to_string(index + 1) + ": tipe tidak dikenal '" + block.type + "'"});
            skipChildren(block);
            return;
        }
        if (block.values.size() != type->params.size()) {
            result.diagnostics.push_back(
                {Severity::Error, index, blockName(index, *type) + "jumlah nilai tidak sesuai dengan tipe block"});
            skipChildren(block);
            return;
        }

        bool valid = true;
        for (std::size_t p = 0; p < type->params.size(); ++p) {
            const ParamDesc& param = type->params[p];
            const double value = block.values[p];
            if (!(value >= param.min && value <= param.max)) {
                result.diagnostics.push_back(
                    {Severity::Error, index,
                     blockName(index, *type) + paramName(param) + " harus antara " + numberText(param.min) +
                         " dan " + numberText(param.max)});
                valid = false;
            }
        }
        for (const Modifier& modifier : block.modifiers)
            valid = validateModifier(index, *type, modifier) && valid;
        if (!valid) {
            skipChildren(block);
            return;
        }

        if (type->usesMesh && !block.mesh) {
            result.diagnostics.push_back(
                {Severity::Error, index, blockName(index, *type) + "block tidak memiliki data mesh"});
            skipChildren(block);
            return;
        }

        const ParamView view(type->params, block.values);

        if (type->warner) {
            const std::string warning = type->warner(view);
            if (!warning.empty())
                result.diagnostics.push_back({Severity::Warning, index, blockName(index, *type) + warning});
        }

        Part part;
        part.name = block.name.empty() ? type->label : block.name;
        part.block = index;
        const bool skinned = block.skin.armature != 0;
        const int effectiveBone = skinned ? 0 : (block.bone != 0 ? block.bone : inheritedBone);
        part.bone = effectiveBone;
        if (skinned)
            part.skin = block.skin;
        if (type->usesMesh)
            part.mesh = *block.mesh;
        else
            part.mesh = type->builder(view);
        const std::array<double, 3> pivot = blockPivot(view, part.mesh);
        for (std::size_t k = 0; k < 3; ++k)
            part.pivot[k] = static_cast<float>(pivot[k]);
        const Mat4 pivotShift = translation(-pivot[0], -pivot[1], -pivot[2]);
        std::vector<SelectionInfo> infos;
        bool failed = false;
        for (std::size_t m = 0; m < block.modifiers.size(); ++m) {
            const Modifier& modifier = block.modifiers[m];
            const ModifierType* modifierType = findModifierType(modifier.type);
            const ParamView modifierView(modifierType->params, modifier.values);
            if (!modifierType->usesSelection) {
                if (!failed)
                    modifierType->apply(part.mesh, modifierView);
                continue;
            }

            const std::string prefix = blockName(index, *type) + "Modifier " + modifierType->label + ": ";
            const Selection& selection = modifier.selection;
            ensureFaces(part.mesh);
            if (index == options.pickBlock && static_cast<int>(m) == options.pickModifier) {
                result.pick.valid = true;
                result.pick.kind = selection.kind;
                result.pick.mesh = part.mesh;
                const Mat4 world = multiply(multiply(parentWorld, composeTransform(view)), pivotShift);
                for (int k = 0; k < 16; ++k)
                    result.pick.transform[k] = static_cast<float>(world[static_cast<std::size_t>(k)]);
            }
            SelectionInfo info{index, static_cast<int>(m), elementCount(part.mesh, selection.kind), {}, {}, {}, false};
            const bool inRange = selectionInRange(part.mesh, selection);
            const auto describeTexts = [&] {
                for (const int element : selection.indices) {
                    info.texts.push_back(describeElement(part.mesh, selection.kind, element));
                    info.elements.push_back(describeElementData(part.mesh, selection.kind, element));
                }
            };
            const auto describeAll = [&] {
                for (const int element : selection.indices) {
                    info.texts.push_back(describeElement(part.mesh, selection.kind, element));
                    info.elements.push_back(describeElementData(part.mesh, selection.kind, element));
                    Highlight h = makeHighlight(part.mesh, selection.kind, element);
                    h.modifier = static_cast<int>(m);
                    if (!h.positions.empty())
                        part.highlights.push_back(std::move(h));
                }
            };
            if (failed) {
                if (inRange)
                    describeTexts();
                info.message = "dilewati karena modifier sebelumnya gagal";
                infos.push_back(std::move(info));
                continue;
            }
            if (selection.indices.empty()) {
                info.message = "belum ada elemen terpilih";
                result.diagnostics.push_back({Severity::Warning, index, prefix + info.message});
                infos.push_back(std::move(info));
                continue;
            }
            if (!inRange) {
                describeTexts();
                info.message = "ada elemen di luar jangkauan";
                info.error = true;
                result.diagnostics.push_back({Severity::Error, index, prefix + info.message});
                infos.push_back(std::move(info));
                failed = true;
                continue;
            }
            if (modifierType->minSelection > 0) {
                std::set<int> distinct(selection.indices.begin(), selection.indices.end());
                if (static_cast<int>(distinct.size()) < modifierType->minSelection) {
                    info.message = "pilih minimal " + std::to_string(modifierType->minSelection) +
                                   " elemen berbeda; modifier dilewati";
                    result.diagnostics.push_back({Severity::Warning, index, prefix + info.message});
                    describeAll();
                    infos.push_back(std::move(info));
                    continue;
                }
            }
            if (modifierType->reindexes)
                describeAll();
            const Mesh before = part.mesh;
            const std::string problem = modifierType->applySelected(part.mesh, modifierView, selection);
            if (!problem.empty()) {
                part.mesh = before;
                if (!modifierType->reindexes)
                    describeAll();
                info.message = problem;
                info.error = true;
                result.diagnostics.push_back({Severity::Error, index, prefix + problem});
                infos.push_back(std::move(info));
                failed = true;
                continue;
            }
            ensureFaces(part.mesh);
            if (!modifierType->reindexes)
                describeAll();
            infos.push_back(std::move(info));
        }
        for (SelectionInfo& info : infos)
            result.selections.push_back(std::move(info));
        if (failed) {
            skipChildren(block);
            return;
        }
        part.color = {static_cast<float>(view.number("color.r") / 255.0),
                      static_cast<float>(view.number("color.g") / 255.0),
                      static_cast<float>(view.number("color.b") / 255.0), 1.0f};
        const Mat4 frame = multiply(parentWorld, composeTransform(view));
        const Mat4 transform = multiply(frame, pivotShift);
        for (int k = 0; k < 16; ++k)
            part.transform[k] = static_cast<float>(transform[static_cast<std::size_t>(k)]);
        typeOfIndex[index] = type;
        partOfIndex[index] = result.scene.parts.size();
        worldOfIndex[index] = transform;
        result.scene.parts.push_back(std::move(part));

        for (const Block& child : block.children)
            visit(child, frame, effectiveBone);
    }

    bool validateModifier(int index, const BlockType& type, const Modifier& modifier) {
        const ModifierType* modifierType = findModifierType(modifier.type);
        const std::string prefix =
            blockName(index, type) + "Modifier " + (modifierType ? modifierType->label : modifier.type) + ": ";
        auto fail = [&](const std::string& message) {
            result.diagnostics.push_back({Severity::Error, index, prefix + message});
            return false;
        };
        if (!modifierType)
            return fail("tipe tidak dikenal");
        if (modifierType->usesSelection) {
            if (!(modifierType->selectionKinds & (1u << static_cast<unsigned>(modifier.selection.kind))))
                return fail("tidak mendukung seleksi jenis " +
                            std::string(selectionKindLabel(modifier.selection.kind)));
            for (const int element : modifier.selection.indices)
                if (element < 0)
                    return fail("nomor elemen tidak boleh negatif");
        }
        if (modifier.values.size() != modifierType->params.size())
            return fail("jumlah nilai tidak sesuai");
        bool ok = true;
        for (std::size_t p = 0; p < modifierType->params.size(); ++p) {
            const ParamDesc& param = modifierType->params[p];
            const double value = modifier.values[p];
            if (!(value >= param.min && value <= param.max))
                ok = fail(paramName(param) + " harus antara " + numberText(param.min) + " dan " +
                          numberText(param.max)) && ok;
        }
        if (ok && modifierType->checker) {
            const std::string problem = modifierType->checker(ParamView(modifierType->params, modifier.values));
            if (!problem.empty())
                ok = fail(problem);
        }
        return ok;
    }

    void resolveMerges() {
        std::map<int, int> state;
        std::set<int> consumed;
        std::vector<int> order;
        for (const auto& entry : partOfIndex)
            order.push_back(entry.first);
        for (const int index : order)
            resolve(index, state, consumed);
        if (consumed.empty())
            return;
        std::vector<Part> kept;
        for (Part& part : result.scene.parts)
            if (!consumed.count(part.block))
                kept.push_back(std::move(part));
        result.scene.parts = std::move(kept);
    }

    void resolve(int index, std::map<int, int>& state, std::set<int>& consumed) {
        if (state[index] == 2 || cancelled())
            return;
        state[index] = 1;
        const Block& block = *blockOfIndex[index];
        Part& part = result.scene.parts[partOfIndex[index]];
        const std::string prefix = blockName(index, *typeOfIndex[index]) + "Merge: ";
        const auto fail = [&](const std::string& message, Severity severity = Severity::Error) {
            result.diagnostics.push_back({severity, index, prefix + message});
        };
        for (const MergeRef& ref : block.merges) {
            const auto found = idToIndex.find(ref.target);
            if (found == idToIndex.end()) {
                fail("block tujuan tidak ditemukan");
                continue;
            }
            const int target = found->second;
            const std::string targetName = "Block " + std::to_string(target + 1);
            if (target == index) {
                fail("block tidak bisa digabung dengan dirinya sendiri");
                continue;
            }
            const auto targetPart = partOfIndex.find(target);
            if (targetPart == partOfIndex.end()) {
                fail(targetName + " tidak menghasilkan mesh (ada masalah di block itu)");
                continue;
            }
            if (state[target] == 1) {
                fail("penggabungan melingkar dengan " + targetName);
                continue;
            }
            resolve(target, state, consumed);
            const Mat4 relative = multiply(inverseAffine(worldOfIndex[index]), worldOfIndex[target]);
            const Mesh other = transformMesh(result.scene.parts[targetPart->second].mesh, relative);
            MergeReport report;
            const std::string problem = mergeMeshes(part.mesh, other,
                                                    {ref.removeHidden, mergeModeOf(ref.mode)}, &report);
            if (!problem.empty()) {
                fail(targetName + ": " + problem);
                continue;
            }
            consumed.insert(target);
            if (report.concatenated)
                fail(targetName + ": mesh belum tertutup sehingga tidak ada bagian yang dibuang",
                     Severity::Warning);
        }
        state[index] = 2;
    }

    void skipChildren(const Block& block) {
        for (const Block& child : block.children)
            counter += countSubtree(child);
    }
};

}  // namespace

EvalResult build(const Document& document, const EvalOptions& options) {
    EvalResult result;
    Builder builder{options, result, 0, {}, {}, {}, {}, {}};
    for (const Block& block : document.blocks)
        builder.visit(block, identity());
    builder.resolveMerges();
    return result;
}

}  // namespace cad
