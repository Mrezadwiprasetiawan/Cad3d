#pragma once

#include <lang/catalog.h>

#include <string>
#include <string_view>
#include <vector>

namespace lang {

class Registry {
public:
    struct Entry {
        Info info;
        std::string path;
        std::string_view memory;
    };

    bool scanDirectory(const std::string& directory, std::string& error);
    bool addMemory(std::string_view bytes, std::string& error);

    const std::vector<Entry>& entries() const { return entries_; }
    const Entry* find(std::string_view id) const;
    bool load(std::string_view id, Catalog& catalog, std::string& error) const;

private:
    void insert(Entry entry);

    std::vector<Entry> entries_;
};

bool readFile(const std::string& path, std::string& bytes, std::string& error, std::size_t limit = 256u << 20);

}  // namespace lang
