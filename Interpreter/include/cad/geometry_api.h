#pragma once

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
    std::vector<float> positions;
};

struct SelectionInfo {
    int block = -1;
    int modifier = -1;
    int count = 0;
    std::vector<std::string> texts;
};

struct Part {
    std::string name;
    Mesh mesh;
    Color color;
    int block = -1;
    std::vector<Highlight> highlights;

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
};

struct EvalResult {
    Scene scene;
    std::vector<Diagnostic> diagnostics;
    std::vector<SelectionInfo> selections;

    bool ok() const {
        for (const auto& d : diagnostics)
            if (d.severity == Severity::Error) return false;
        return true;
    }
};

struct Block {
    std::string type;
    std::string name;
    std::vector<double> values;
    std::shared_ptr<const Mesh> mesh;
    std::vector<Modifier> modifiers;
    std::vector<Block> children;
    bool collapsed = false;
};

struct LibraryMesh {
    std::string name;
    std::shared_ptr<const Mesh> mesh;
};

struct Document {
    std::vector<Block> blocks;
    std::vector<LibraryMesh> library;
};

EvalResult build(const Document& document, const EvalOptions& options = {});

}  // namespace cad
