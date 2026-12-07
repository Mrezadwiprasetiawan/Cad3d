#include <cad/geometry_api.h>

#include <cstddef>
#include <regex>
#include <string>

namespace cad {

namespace {

Mesh makeBox(float x, float y, float z) {
    Mesh mesh;
    mesh.positions = {
        0, 0, 0,  x, 0, 0,  x, y, 0,  0, y, 0,
        0, 0, z,  x, 0, z,  x, y, z,  0, y, z,
    };
    mesh.indices = {
        0, 3, 2,  0, 2, 1,
        4, 5, 6,  4, 6, 7,
        0, 1, 5,  0, 5, 4,
        3, 7, 6,  3, 6, 2,
        0, 4, 7,  0, 7, 3,
        1, 2, 6,  1, 6, 5,
    };
    return mesh;
}

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string::npos)
        return {};
    const auto last = s.find_last_not_of(" \t\r");
    return s.substr(first, last - first + 1);
}

}  // namespace

EvalResult evaluate(const std::string& source, const EvalOptions& options) {
    static const std::string number = R"([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)";
    static const std::regex vectorCube("^cube\\(\\s*\\[\\s*(" + number + ")\\s*,\\s*(" + number +
                                       ")\\s*,\\s*(" + number + ")\\s*\\]\\s*\\)\\s*;$");
    static const std::regex scalarCube("^cube\\(\\s*(" + number + ")\\s*\\)\\s*;$");

    EvalResult result;
    int lineNumber = 0;
    std::size_t pos = 0;

    while (pos <= source.size()) {
        if (options.cancel && options.cancel->load())
            return result;

        const std::size_t end = source.find('\n', pos);
        std::string line = source.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        pos = end == std::string::npos ? source.size() + 1 : end + 1;
        ++lineNumber;

        if (const auto comment = line.find("//"); comment != std::string::npos)
            line.erase(comment);
        line = trim(line);
        if (line.empty())
            continue;

        float size[3];
        std::smatch match;
        if (std::regex_match(line, match, vectorCube)) {
            for (int i = 0; i < 3; ++i)
                size[i] = std::stof(match[i + 1].str());
        } else if (std::regex_match(line, match, scalarCube)) {
            size[0] = size[1] = size[2] = std::stof(match[1].str());
        } else {
            result.diagnostics.push_back(
                {Severity::Error, lineNumber, 1,
                 "perintah tidak dikenal; yang didukung: cube([x, y, z]); atau cube(s);"});
            continue;
        }

        if (!(size[0] > 0.0f && size[1] > 0.0f && size[2] > 0.0f)) {
            result.diagnostics.push_back(
                {Severity::Error, lineNumber, 1, "ukuran cube harus lebih besar dari 0"});
            continue;
        }

        Part part;
        part.name = "cube";
        part.source_line = lineNumber;
        part.mesh = makeBox(size[0], size[1], size[2]);
        result.scene.parts.push_back(std::move(part));
    }

    return result;
}

}  // namespace cad
