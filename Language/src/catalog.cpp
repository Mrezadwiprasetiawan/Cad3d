#include <lang/catalog.h>

#include <algorithm>

namespace lang {

namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && isSpace(s.front()))
        s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back()))
        s.remove_suffix(1);
    return s;
}

bool validKey(std::string_view key) {
    if (key.empty())
        return false;
    for (const char c : key) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                        c == '_' || c == '-';
        if (!ok)
            return false;
    }
    return true;
}

bool validId(std::string_view id) {
    if (id.empty() || id.size() > 32)
        return false;
    for (const char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok)
            return false;
    }
    return true;
}

bool unescape(std::string_view in, std::string& out, std::string& problem) {
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '\\') {
            out += in[i];
            continue;
        }
        if (++i == in.size()) {
            problem = "garis miring di akhir teks";
            return false;
        }
        switch (in[i]) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 's': out += ' '; break;
        case '\\': out += '\\'; break;
        default:
            problem = std::string("escape tidak dikenal: \\") + in[i];
            return false;
        }
    }
    return true;
}

template <typename Handler>
bool eachLine(std::string_view bytes, std::string& error, Handler&& handler) {
    if (bytes.size() >= 3 && bytes.substr(0, 3) == "\xEF\xBB\xBF")
        bytes.remove_prefix(3);
    std::size_t number = 0;
    while (!bytes.empty()) {
        const std::size_t end = bytes.find('\n');
        std::string_view line = bytes.substr(0, end);
        bytes = end == std::string_view::npos ? std::string_view() : bytes.substr(end + 1);
        ++number;
        line = trim(line);
        if (line.empty() || line.front() == '#')
            continue;
        const std::size_t equals = line.find('=');
        std::string problem;
        if (equals == std::string_view::npos) {
            problem = "tanda = tidak ditemukan";
        } else {
            const int verdict = handler(trim(line.substr(0, equals)), trim(line.substr(equals + 1)), problem);
            if (verdict == 0)
                return true;
            if (verdict > 0)
                continue;
        }
        error = "baris " + std::to_string(number) + ": " + problem;
        return false;
    }
    return true;
}

bool takeHeader(std::string_view key, std::string_view value, Info& info, std::string& problem) {
    std::string text;
    if (!unescape(value, text, problem))
        return false;
    if (key == "@id") {
        if (!validId(text)) {
            problem = "@id tidak valid";
            return false;
        }
        info.id = std::move(text);
    } else if (key == "@name") {
        info.name = std::move(text);
    } else {
        problem = "kunci header tidak dikenal: " + std::string(key);
        return false;
    }
    return true;
}

bool headerComplete(const Info& info, std::string& error) {
    if (info.id.empty() || info.name.empty()) {
        error = "header @id dan @name wajib ada";
        return false;
    }
    return true;
}

}  // namespace

bool Catalog::readInfo(std::string_view bytes, Info& info, std::string& error) {
    Info found;
    const bool ok = eachLine(bytes, error, [&](std::string_view key, std::string_view value, std::string& problem) {
        if (key.empty() || key.front() != '@')
            return 0;
        return takeHeader(key, value, found, problem) ? 1 : -1;
    });
    if (!ok || !headerComplete(found, error))
        return false;
    info = std::move(found);
    return true;
}

bool Catalog::parse(std::string_view bytes, std::string& error) {
    Info info;
    std::string pool;
    pool.reserve(bytes.size());
    std::vector<Entry> entries;

    const bool ok = eachLine(bytes, error, [&](std::string_view key, std::string_view value, std::string& problem) {
        if (!key.empty() && key.front() == '@')
            return takeHeader(key, value, info, problem) ? 1 : -1;
        if (!validKey(key)) {
            problem = "kunci tidak valid: " + std::string(key);
            return -1;
        }
        Entry entry{};
        entry.key = static_cast<uint32_t>(pool.size());
        entry.keyLength = static_cast<uint32_t>(key.size());
        pool.append(key);
        entry.text = static_cast<uint32_t>(pool.size());
        if (!unescape(value, pool, problem))
            return -1;
        entry.textLength = static_cast<uint32_t>(pool.size()) - entry.text;
        entries.push_back(entry);
        return 1;
    });
    if (!ok || !headerComplete(info, error))
        return false;

    const std::string_view view(pool);
    std::sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) {
        return view.substr(a.key, a.keyLength) < view.substr(b.key, b.keyLength);
    });
    for (std::size_t i = 1; i < entries.size(); ++i) {
        if (view.substr(entries[i].key, entries[i].keyLength) == view.substr(entries[i - 1].key, entries[i - 1].keyLength)) {
            error = "kunci ganda: " + std::string(view.substr(entries[i].key, entries[i].keyLength));
            return false;
        }
    }

    info_ = std::move(info);
    pool_ = std::move(pool);
    entries_ = std::move(entries);
    return true;
}

bool Catalog::find(std::string_view key, std::string_view& text) const {
    const auto at = std::lower_bound(entries_.begin(), entries_.end(), key,
                                     [this](const Entry& entry, std::string_view k) { return keyOf(entry) < k; });
    if (at == entries_.end() || keyOf(*at) != key)
        return false;
    text = std::string_view(pool_.data() + at->text, at->textLength);
    return true;
}

}  // namespace lang
