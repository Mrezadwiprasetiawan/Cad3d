#pragma once

#include <lang/catalog.h>

#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace lang {

class Translator {
public:
    void set(std::shared_ptr<const Catalog> primary, std::shared_ptr<const Catalog> fallback = nullptr);

    bool has(std::string_view key) const;
    std::string_view text(std::string_view key) const;
    std::string format(std::string_view key, std::initializer_list<std::string_view> arguments) const;
    const Catalog* primary() const { return primary_.get(); }

private:
    std::shared_ptr<const Catalog> primary_;
    std::shared_ptr<const Catalog> fallback_;
};

std::string substitute(std::string_view text, std::span<const std::string_view> arguments);
std::string substitute(std::string_view text, std::initializer_list<std::string_view> arguments);

}  // namespace lang
