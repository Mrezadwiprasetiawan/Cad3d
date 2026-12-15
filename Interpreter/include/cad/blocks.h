#pragma once

#include <array>
#include <cad/geometry_api.h>

#include <string>
#include <string_view>
#include <vector>

namespace cad {

enum class ParamKind { Float, Int, Choice, Bool };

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
    std::vector<std::string> options = {};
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
    using ApplySelected = std::string (*)(Mesh&, const ParamView&, const Selection&);
    using Checker = std::string (*)(const ParamView&);

    std::string id;
    std::string label;
    std::vector<ParamDesc> params;
    Apply apply = nullptr;
    ApplySelected applySelected = nullptr;
    bool usesSelection = false;
    SelectionKind defaultKind = SelectionKind::Face;
    int minSelection = 0;
    bool reindexes = false;
    unsigned selectionKinds = 7;
    Checker checker = nullptr;
};

const std::vector<ModifierType>& modifierTypes();
const ModifierType* findModifierType(std::string_view id);
Modifier makeModifier(std::string_view typeId);
std::string applyModifiers(Block& block, std::size_t count);
bool replaceBlockMesh(Block& block, Mesh mesh);

// Titik asal (dalam koordinat lokal mesh) menurut param `pivot` dan `pivotAt`, dihitung dari mesh dasar.
std::array<double, 3> blockPivot(const ParamView& view, const Mesh& base);
// Mengubah mode titik asal otomatis (kotak batas / pusat massa) menjadi manual dengan nilai `pivot`,
// supaya block tidak bergeser ketika mesh dasarnya diganti (mis. setelah Terapkan).
void freezePivot(Block& block, const std::array<double, 3>& pivot);

// Mengisi `values[index]`. Bila yang diubah mode atau koordinat titik asal, mesh tetap di tempatnya di dunia:
// titik asal yang berpindah, `pos` disesuaikan (rotasi dan skala block ikut diperhitungkan). Berpindah ke mode
// manual dari mode lain mengisi `pivotAt` dengan titik asal saat ini, jadi titik asal tidak lompat. Mengembalikan
// true bila `pos` ikut berubah.
bool setValueKeepingMesh(Block& block, int index, double value);

// Mengosongkan `bone` pada block (dan turunannya) yang menunjuk bone yang tidak ada di `document.animation`.
// Mengembalikan true bila ada yang diubah.
bool dropMissingBones(Document& document);

const std::vector<BlockType>& blockTypes();
const BlockType* findBlockType(std::string_view id);
std::string_view categoryLabel(BlockCategory category);

Block makeBlock(std::string_view typeId);
void ensureBlockIds(Document& document);
void assignFreshIds(Block& block, Document& document);
void removeMergeTargets(Document& document, const Block& removed);
int paramIndex(const BlockType& type, std::string_view paramId);
bool setParam(Block& block, std::string_view paramId, double value);

}  // namespace cad
