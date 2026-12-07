#pragma once

#include <cad/geometry_api.h>

#include <string>
#include <string_view>
#include <vector>

namespace cad {

enum class ParamKind { Float, Int };

enum class BlockCategory { Basic, Advanced, High, Data };

struct ParamDesc {
    std::string id;
    std::string label;
    std::string row;
    std::string group;
    ParamKind kind = ParamKind::Float;
    double def = 0.0;
    double min = -1e6;
    double max = 1e6;
};

class ParamView {
public:
    ParamView(const std::vector<ParamDesc>& params, const std::vector<double>& values);

    double number(std::string_view id) const;
    int integer(std::string_view id) const;

private:
    const std::vector<ParamDesc>& params_;
    const std::vector<double>& values_;
};

struct BlockType {
    using Builder = Mesh (*)(const ParamView&);
    using Warner = std::string (*)(const ParamView&);

    std::string id;
    std::string label;
    BlockCategory category = BlockCategory::Basic;
    std::vector<ParamDesc> params;
    Builder builder = nullptr;
    Warner warner = nullptr;
    bool usesMesh = false;
};

struct ModifierType {
    using Apply = void (*)(Mesh&, const ParamView&);
    using Checker = std::string (*)(const ParamView&);

    std::string id;
    std::string label;
    std::vector<ParamDesc> params;
    Apply apply = nullptr;
    Checker checker = nullptr;
};

const std::vector<ModifierType>& modifierTypes();
const ModifierType* findModifierType(std::string_view id);
Modifier makeModifier(std::string_view typeId);

const std::vector<BlockType>& blockTypes();
const BlockType* findBlockType(std::string_view id);
std::string_view categoryLabel(BlockCategory category);

Block makeBlock(std::string_view typeId);
int paramIndex(const BlockType& type, std::string_view paramId);
bool setParam(Block& block, std::string_view paramId, double value);

}  // namespace cad
