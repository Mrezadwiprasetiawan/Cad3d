#pragma once

#include <cad/animation.h>
#include <cad/stage.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cad {

struct Mesh {
    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<uint32_t> indices;
    std::vector<uint32_t> faceSizes;
    std::vector<uint32_t> faceIndices;
    // Sisi lepas (tanpa wajah): pasangan indeks titik berurutan [a0, b0, a1, b1, ...].
    std::vector<uint32_t> looseEdges;

    bool empty() const { return indices.empty(); }
};

struct Color {
    float r = 0.8f, g = 0.8f, b = 0.8f, a = 1.0f;
};

enum class SelectionKind { Vertex = 0, Edge = 1, Face = 2 };

struct Selection {
    SelectionKind kind = SelectionKind::Face;
    std::vector<int> indices;
};

struct Modifier {
    std::string type;
    std::vector<double> values;
    Selection selection;
};

struct Highlight {
    SelectionKind kind = SelectionKind::Face;
    int modifier = -1;
    std::vector<float> positions;
};

struct ElementInfo {
    SelectionKind kind = SelectionKind::Face;
    int index = 0;
    int count = 0;
    bool valid = false;
    int vertexCount = 0;
    double center[3] = {0, 0, 0};
    double normal[3] = {0, 0, 0};
    double length = 0;
};

struct SelectionInfo {
    int block = -1;
    int modifier = -1;
    int count = 0;
    std::vector<std::string> texts;
    std::vector<ElementInfo> elements;
    std::string message;
    bool error = false;
};

// Pengaruh satu bone (id) pada satu vertex.
struct Influence {
    int bone = 0;
    float weight = 0.0f;

    bool operator==(const Influence&) const = default;
};

// Skin: vertex block ditarik oleh bone-bone satu armature. Bobot dihitung otomatis dari jarak vertex ke bone
// (pose istirahat, pangkat `sharpness`); `overrides` menimpa vertex tertentu secara manual. Override tersimpan per
// indeks vertex dan hanya berlaku bila mesh hasil block punya `vertexCount` vertex yang sama.
struct SkinVertex {
    int vertex = 0;
    std::vector<Influence> weights;
};

struct Skin {
    int armature = 0;  // 0 = block tidak di-skin
    double sharpness = 3.0;
    int vertexCount = 0;
    std::vector<SkinVertex> overrides;  // terurut menurut vertex, vertex unik
};

struct Part {
    std::string name;
    Mesh mesh;
    Color color;
    int block = -1;
    int bone = 0;
    Skin skin;
    std::vector<Highlight> highlights;

    float pivot[3] = {0, 0, 0};
    float transform[16] = {1, 0, 0, 0,
                           0, 1, 0, 0,
                           0, 0, 1, 0,
                           0, 0, 0, 1};
};

struct Scene {
    std::vector<Part> parts;
};

enum class Severity { Info, Warning, Error };

struct Diagnostic {
    Severity severity = Severity::Error;
    int block = -1;
    std::string message;
};

struct EvalOptions {
    const std::atomic<bool>* cancel = nullptr;
    int pickBlock = -1;
    int pickModifier = -1;
};

struct PickInput {
    bool valid = false;
    SelectionKind kind = SelectionKind::Face;
    Mesh mesh;
    float transform[16] = {1, 0, 0, 0,
                           0, 1, 0, 0,
                           0, 0, 1, 0,
                           0, 0, 0, 1};
};

struct EvalResult {
    Scene scene;
    std::vector<Diagnostic> diagnostics;
    std::vector<SelectionInfo> selections;
    PickInput pick;

    bool ok() const {
        for (const auto& d : diagnostics)
            if (d.severity == Severity::Error) return false;
        return true;
    }
};

struct MergeRef {
    int target = 0;
    bool removeHidden = false;
    int mode = 0;
};

struct Block {
    int id = 0;
    std::string type;
    std::string name;
    std::vector<double> values;
    std::shared_ptr<const Mesh> mesh;
    std::vector<Modifier> modifiers;
    std::vector<MergeRef> merges;
    std::vector<Block> children;
    int bone = 0;  // pengikatan kaku ke satu bone; saling lepas dengan `skin.armature`
    Skin skin;
    bool collapsed = false;
};

struct LibraryMesh {
    std::string name;
    std::shared_ptr<const Mesh> mesh;
};

struct Document {
    std::vector<Block> blocks;
    std::vector<LibraryMesh> library;
    Animation animation;
    Stage stage;
};

EvalResult build(const Document& document, const EvalOptions& options = {});

}  // namespace cad
