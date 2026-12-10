#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lang {

struct Info {
    std::string id;
    std::string name;
};

class Catalog {
public:
    bool parse(std::string_view bytes, std::string& error);
    static bool readInfo(std::string_view bytes, Info& info, std::string& error);

    const Info& info() const { return info_; }
    std::size_t size() const { return entries_.size(); }
    bool find(std::string_view key, std::string_view& text) const;

private:
    struct Entry {
        uint32_t key;
        uint32_t keyLength;
        uint32_t text;
        uint32_t textLength;
    };

    std::string_view keyOf(const Entry& entry) const { return {pool_.data() + entry.key, entry.keyLength}; }

    Info info_;
    std::string pool_;
    std::vector<Entry> entries_;
};

}  // namespace lang
