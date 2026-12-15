#include <cad/obj.h>

#include <cad/mesh_ops.h>

#include <charconv>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace cad {

namespace {

std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> tokens;
    std::size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r'))
            ++i;
        const std::size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r')
            ++i;
        if (i > start)
            tokens.push_back(line.substr(start, i - start));
    }
    return tokens;
}

bool parseDouble(std::string_view token, double& value) {
    if (!token.empty() && token.front() == '+')
        token.remove_prefix(1);
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    return result.ec == std::errc() && result.ptr == token.data() + token.size() && std::isfinite(value);
}

bool parseIndex(std::string_view token, long long vertexCount, long long& index) {
    const std::size_t slash = token.find('/');
    if (slash != std::string_view::npos)
        token = token.substr(0, slash);
    long long value = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    if (result.ec != std::errc() || result.ptr != token.data() + token.size() || value == 0)
        return false;
    index = value > 0 ? value - 1 : vertexCount + value;
    return index >= 0 && index < vertexCount;
}

struct Pending {
    std::string name;
    std::vector<uint32_t> sizes;
    std::vector<uint32_t> corners;
    std::vector<uint32_t> lines;
};

void appendNumber(std::string& out, double value, int precision = 9) {
    char buffer[40];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::general, precision);
    out.append(buffer, result.ptr);
}

std::string cleanName(const std::string& name, std::size_t index) {
    std::string result;
    for (const char c : name)
        result += (c == ' ' || c == '\t' || c == '\n' || c == '\r') ? '_' : c;
    if (result.empty())
        result = "part_" + std::to_string(index + 1);
    return result;
}

}  // namespace

bool parseObj(std::string_view text, ObjImport& out, std::string& error) {
    out.objects.clear();
    std::vector<float> positions;
    std::vector<Pending> pending(1);

    std::size_t lineNumber = 0;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos)
            end = text.size();
        const std::string_view line = text.substr(pos, end - pos);
        pos = end + 1;
        ++lineNumber;

        const auto tokens = split(line);
        if (tokens.empty() || tokens[0].front() == '#')
            continue;
        const std::string_view key = tokens[0];

        if (key == "v") {
            double c[3];
            if (tokens.size() < 4 || !parseDouble(tokens[1], c[0]) || !parseDouble(tokens[2], c[1]) ||
                !parseDouble(tokens[3], c[2])) {
                error = "baris " + std::to_string(lineNumber) + ": titik (v) tidak valid";
                return false;
            }
            for (const double value : c)
                positions.push_back(static_cast<float>(value));
        } else if (key == "f") {
            if (tokens.size() < 4) {
                error = "baris " + std::to_string(lineNumber) + ": wajah (f) butuh minimal 3 titik";
                return false;
            }
            const auto vertexCount = static_cast<long long>(positions.size() / 3);
            std::vector<uint32_t> face;
            for (std::size_t k = 1; k < tokens.size(); ++k) {
                long long index = 0;
                if (!parseIndex(tokens[k], vertexCount, index)) {
                    error = "baris " + std::to_string(lineNumber) + ": indeks titik di luar jangkauan";
                    return false;
                }
                face.push_back(static_cast<uint32_t>(index));
            }
            if (face.size() >= 3) {
                pending.back().sizes.push_back(static_cast<uint32_t>(face.size()));
                pending.back().corners.insert(pending.back().corners.end(), face.begin(), face.end());
            }
        } else if (key == "l") {
            if (tokens.size() < 3) {
                error = "baris " + std::to_string(lineNumber) + ": garis (l) butuh minimal 2 titik";
                return false;
            }
            const auto vertexCount = static_cast<long long>(positions.size() / 3);
            std::vector<uint32_t> line;
            for (std::size_t k = 1; k < tokens.size(); ++k) {
                long long index = 0;
                if (!parseIndex(tokens[k], vertexCount, index)) {
                    error = "baris " + std::to_string(lineNumber) + ": indeks titik di luar jangkauan";
                    return false;
                }
                line.push_back(static_cast<uint32_t>(index));
            }
            for (std::size_t k = 0; k + 1 < line.size(); ++k) {
                pending.back().lines.push_back(line[k]);
                pending.back().lines.push_back(line[k + 1]);
            }
        } else if (key == "o" || key == "g") {
            std::string name;
            for (std::size_t k = 1; k < tokens.size(); ++k) {
                if (k > 1)
                    name += ' ';
                name += std::string(tokens[k]);
            }
            if (pending.back().sizes.empty())
                pending.back().name = name;
            else
                pending.push_back({name, {}, {}, {}});
        }
    }

    for (const Pending& item : pending) {
        if (item.sizes.empty())
            continue;
        ObjObject object;
        object.name = item.name;
        std::unordered_map<uint32_t, uint32_t> remap;
        for (const uint32_t source : item.corners) {
            auto it = remap.find(source);
            if (it == remap.end()) {
                it = remap.emplace(source, static_cast<uint32_t>(object.mesh.positions.size() / 3)).first;
                for (int k = 0; k < 3; ++k)
                    object.mesh.positions.push_back(positions[static_cast<std::size_t>(source) * 3 + k]);
            }
            object.mesh.faceIndices.push_back(it->second);
        }
        object.mesh.faceSizes = item.sizes;
        for (const uint32_t source : item.lines) {
            auto it = remap.find(source);
            if (it == remap.end()) {
                it = remap.emplace(source, static_cast<uint32_t>(object.mesh.positions.size() / 3)).first;
                for (int k = 0; k < 3; ++k)
                    object.mesh.positions.push_back(positions[static_cast<std::size_t>(source) * 3 + k]);
            }
            object.mesh.looseEdges.push_back(it->second);
        }
        triangulate(object.mesh);
        out.objects.push_back(std::move(object));
    }

    if (out.objects.empty()) {
        error = "berkas tidak berisi wajah (f)";
        return false;
    }
    return true;
}

void writeObj(const Scene& scene, std::string& obj, std::string& mtl, const std::string& mtlName, bool keepPolygons) {
    obj.clear();
    mtl.clear();
    obj += "# CAD3D\n";
    if (!mtlName.empty())
        obj += "mtllib " + mtlName + "\n";

    std::size_t base = 1;
    for (std::size_t i = 0; i < scene.parts.size(); ++i) {
        const Part& part = scene.parts[i];
        if (part.mesh.empty())
            continue;
        const std::string name = cleanName(part.name, i);
        const std::string material = "m" + std::to_string(i + 1);

        obj += "o " + name + "\n";
        if (!mtlName.empty())
            obj += "usemtl " + material + "\n";

        const float* m = part.transform;
        const std::size_t vertexCount = part.mesh.positions.size() / 3;
        for (std::size_t v = 0; v < vertexCount; ++v) {
            const double x = part.mesh.positions[v * 3], y = part.mesh.positions[v * 3 + 1],
                         z = part.mesh.positions[v * 3 + 2];
            obj += "v ";
            appendNumber(obj, m[0] * x + m[4] * y + m[8] * z + m[12]);
            obj += ' ';
            appendNumber(obj, m[1] * x + m[5] * y + m[9] * z + m[13]);
            obj += ' ';
            appendNumber(obj, m[2] * x + m[6] * y + m[10] * z + m[14]);
            obj += '\n';
        }
        if (!part.mesh.faceSizes.empty() && keepPolygons) {
            std::size_t cursor = 0;
            for (const uint32_t n : part.mesh.faceSizes) {
                obj += 'f';
                for (uint32_t k = 0; k < n; ++k)
                    obj += ' ' + std::to_string(base + part.mesh.faceIndices[cursor + k]);
                obj += '\n';
                cursor += n;
            }
        } else {
            for (std::size_t t = 0; t + 2 < part.mesh.indices.size(); t += 3) {
                obj += "f " + std::to_string(base + part.mesh.indices[t]) + " " +
                       std::to_string(base + part.mesh.indices[t + 1]) + " " +
                       std::to_string(base + part.mesh.indices[t + 2]) + "\n";
            }
        }
        for (std::size_t e = 0; e + 1 < part.mesh.looseEdges.size(); e += 2)
            obj += "l " + std::to_string(base + part.mesh.looseEdges[e]) + " " +
                   std::to_string(base + part.mesh.looseEdges[e + 1]) + "\n";
        base += vertexCount;

        mtl += "newmtl " + material + "\nKd ";
        appendNumber(mtl, part.color.r, 6);
        mtl += ' ';
        appendNumber(mtl, part.color.g, 6);
        mtl += ' ';
        appendNumber(mtl, part.color.b, 6);
        mtl += "\n";
    }
}

}  // namespace cad
