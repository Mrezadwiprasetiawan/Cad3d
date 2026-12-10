#include <lang/translator.h>

namespace lang {

void Translator::set(std::shared_ptr<const Catalog> primary, std::shared_ptr<const Catalog> fallback) {
    primary_ = std::move(primary);
    fallback_ = std::move(fallback);
}

bool Translator::has(std::string_view key) const {
    std::string_view found;
    return (primary_ && primary_->find(key, found)) || (fallback_ && fallback_->find(key, found));
}

std::string_view Translator::text(std::string_view key) const {
    std::string_view found;
    if (primary_ && primary_->find(key, found))
        return found;
    if (fallback_ && fallback_->find(key, found))
        return found;
    return key;
}

std::string Translator::format(std::string_view key, std::initializer_list<std::string_view> arguments) const {
    return substitute(text(key), std::span<const std::string_view>(arguments.begin(), arguments.size()));
}

std::string substitute(std::string_view text, std::initializer_list<std::string_view> arguments) {
    return substitute(text, std::span<const std::string_view>(arguments.begin(), arguments.size()));
}

std::string substitute(std::string_view text, std::span<const std::string_view> arguments) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '{' && i + 2 < text.size() && text[i + 1] >= '0' && text[i + 1] <= '9' && text[i + 2] == '}') {
            const std::size_t index = static_cast<std::size_t>(text[i + 1] - '0');
            if (index < arguments.size())
                out += arguments[index];
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

}  // namespace lang
