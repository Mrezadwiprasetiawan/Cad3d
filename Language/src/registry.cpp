#include <lang/registry.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace lang {

bool readFile(const std::string& path, std::string& bytes, std::string& error, std::size_t limit) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        error = "tidak dapat membuka " + path;
        return false;
    }
    const std::streamoff size = file.tellg();
    if (size < 0 || static_cast<std::size_t>(size) > limit) {
        error = "berkas terlalu besar: " + path;
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(bytes.data(), size)) {
        error = "gagal membaca " + path;
        return false;
    }
    return true;
}

void Registry::insert(Entry entry) {
    const auto at = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.info.id == entry.info.id; });
    if (at != entries_.end())
        *at = std::move(entry);
    else
        entries_.push_back(std::move(entry));
}

bool Registry::scanDirectory(const std::string& directory, std::string& error) {
    namespace fs = std::filesystem;
    std::error_code code;
    std::vector<fs::path> files;
    for (fs::directory_iterator it(directory, code), end; !code && it != end; it.increment(code))
        if (it->path().extension() == ".lang")
            files.push_back(it->path());
    if (code) {
        error = "tidak dapat membaca folder " + directory;
        return false;
    }
    std::sort(files.begin(), files.end());

    for (const fs::path& file : files) {
        std::string head;
        std::string problem;
        std::ifstream stream(file, std::ios::binary);
        head.resize(4096);
        stream.read(head.data(), static_cast<std::streamsize>(head.size()));
        head.resize(static_cast<std::size_t>(stream.gcount()));
        Info info;
        if (!Catalog::readInfo(head, info, problem))
            continue;
        insert({std::move(info), file.string(), {}});
    }
    return true;
}

bool Registry::addMemory(std::string_view bytes, std::string& error) {
    Info info;
    const std::size_t head = std::min<std::size_t>(bytes.size(), 4096);
    if (!Catalog::readInfo(bytes.substr(0, head), info, error))
        return false;
    insert({std::move(info), {}, bytes});
    return true;
}

const Registry::Entry* Registry::find(std::string_view id) const {
    const auto at = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.info.id == id; });
    return at == entries_.end() ? nullptr : &*at;
}

bool Registry::load(std::string_view id, Catalog& catalog, std::string& error) const {
    const Entry* entry = find(id);
    if (!entry) {
        error = "bahasa tidak ditemukan: " + std::string(id);
        return false;
    }
    Catalog loaded;
    if (!entry->memory.empty()) {
        if (!loaded.parse(entry->memory, error))
            return false;
    } else {
        std::string bytes;
        if (!readFile(entry->path, bytes, error) || !loaded.parse(bytes, error))
            return false;
    }
    catalog = std::move(loaded);
    return true;
}

}  // namespace lang
