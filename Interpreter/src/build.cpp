#include <cad/blocks.h>
#include <cad/mesh_ops.h>
#include <cad/selection.h>

#include <array>
#include <cmath>
#include <numbers>
#include <string>

namespace cad {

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

    static int countSubtree(const Block& block) {
        int n = 1;
        for (const Block& child : block.children)
            n += countSubtree(child);
        return n;
    }

    bool cancelled() const { return options.cancel && options.cancel->load(); }

    void visit(const Block& block, const Mat4& parentWorld) {
        if (cancelled())
            return;

        const int index = counter++;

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
        if (type->usesMesh)
            part.mesh = *block.mesh;
        else
            part.mesh = type->builder(view);
        std::vector<SelectionInfo> infos;
        bool failed = false;
        for (std::size_t m = 0; m < block.modifiers.size() && !failed; ++m) {
            const Modifier& modifier = block.modifiers[m];
            const ModifierType* modifierType = findModifierType(modifier.type);
            const ParamView modifierView(modifierType->params, modifier.values);
            if (!modifierType->usesSelection) {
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
                const Mat4 world = multiply(parentWorld, composeTransform(view));
                for (int k = 0; k < 16; ++k)
                    result.pick.transform[k] = static_cast<float>(world[static_cast<std::size_t>(k)]);
            }
            SelectionInfo info{index, static_cast<int>(m), elementCount(part.mesh, selection.kind), {}, {}};
            if (selection.indices.empty()) {
                result.diagnostics.push_back({Severity::Warning, index, prefix + "belum ada elemen terpilih"});
                infos.push_back(std::move(info));
                continue;
            }
            if (!selectionInRange(part.mesh, selection)) {
                for (const int element : selection.indices) {
                    info.texts.push_back(describeElement(part.mesh, selection.kind, element));
                    info.elements.push_back(describeElementData(part.mesh, selection.kind, element));
                }
                infos.push_back(std::move(info));
                result.diagnostics.push_back({Severity::Error, index, prefix + "ada elemen di luar jangkauan"});
                failed = true;
                break;
            }
            const std::string problem = modifierType->applySelected(part.mesh, modifierView, selection);
            if (!problem.empty()) {
                infos.push_back(std::move(info));
                result.diagnostics.push_back({Severity::Error, index, prefix + problem});
                failed = true;
                break;
            }
            ensureFaces(part.mesh);
            for (const int element : selection.indices) {
                info.texts.push_back(describeElement(part.mesh, selection.kind, element));
                info.elements.push_back(describeElementData(part.mesh, selection.kind, element));
                Highlight h = makeHighlight(part.mesh, selection.kind, element);
                h.modifier = static_cast<int>(m);
                if (!h.positions.empty())
                    part.highlights.push_back(std::move(h));
            }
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
        const Mat4 transform = multiply(parentWorld, composeTransform(view));
        for (int k = 0; k < 16; ++k)
            part.transform[k] = static_cast<float>(transform[static_cast<std::size_t>(k)]);
        result.scene.parts.push_back(std::move(part));

        for (const Block& child : block.children)
            visit(child, transform);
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

    void skipChildren(const Block& block) {
        for (const Block& child : block.children)
            counter += countSubtree(child);
    }
};

}  // namespace

EvalResult build(const Document& document, const EvalOptions& options) {
    EvalResult result;
    Builder builder{options, result};
    for (const Block& block : document.blocks)
        builder.visit(block, identity());
    return result;
}

}  // namespace cad
