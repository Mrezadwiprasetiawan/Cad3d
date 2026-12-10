#include <lang/catalog.h>
#include <lang/registry.h>
#include <lang/translator.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

std::string_view get(const lang::Catalog& c, std::string_view key) {
    std::string_view text;
    return c.find(key, text) ? text : std::string_view("<none>");
}

void testParse() {
    lang::Catalog catalog;
    std::string error;
    const std::string_view data =
        "\xEF\xBB\xBF# komentar\r\n@id = xx\r\n@name = Contoh \\s\r\n\r\n"
        "b.key = dua\\nbaris\\t\\\\\r\n  a.key=  nilai   \n  edge = \\s\\s ruang \\s\n empty =\n";
    CHECK(catalog.parse(data, error));
    CHECK(catalog.info().id == "xx" && catalog.info().name == "Contoh  ");
    CHECK(catalog.size() == 4);
    CHECK(get(catalog, "b.key") == "dua\nbaris\t\\");
    CHECK(get(catalog, "a.key") == "nilai");
    CHECK(get(catalog, "edge") == "   ruang  ");
    CHECK(get(catalog, "empty").empty() && get(catalog, "empty") != "<none>");
    CHECK(get(catalog, "missing") == "<none>");
    CHECK(get(catalog, "a") == "<none>" && get(catalog, "a.key.x") == "<none>");
}

void testErrors() {
    struct Case {
        const char* text;
        const char* part;
    } cases[] = {
        {"@id = x\n@name = N\nsatu dua\n", "baris 3"},
        {"@id = x\n@name = N\nbad key = v\n", "kunci tidak valid"},
        {"@id = x\n@name = N\na = 1\na = 2\n", "kunci ganda"},
        {"@id = x\n@name = N\na = \\q\n", "escape"},
        {"@id = x\n@name = N\na = akhir\\\n", "garis miring"},
        {"@id = X Y\n@name = N\n", "@id tidak valid"},
        {"@name = N\na = 1\n", "wajib"},
        {"@id = x\n@name = N\n@lain = 1\n", "header tidak dikenal"},
    };
    for (const Case& c : cases) {
        lang::Catalog catalog;
        std::string error;
        CHECK(!catalog.parse(c.text, error));
        CHECK(error.find(c.part) != std::string::npos);
    }
    lang::Catalog keep;
    std::string error;
    CHECK(keep.parse("@id = x\n@name = N\na = 1\n", error));
    CHECK(!keep.parse("@id = y\n@name = M\nbroken\n", error));
    CHECK(keep.info().id == "x" && get(keep, "a") == "1");
}

void testInfo() {
    lang::Info info;
    std::string error;
    CHECK(lang::Catalog::readInfo("@id = en\n@name = English\nkey = value\n\xFF\xFE garbage", info, error));
    CHECK(info.id == "en" && info.name == "English");
    CHECK(!lang::Catalog::readInfo("key = value\n", info, error));
}

void testTranslator() {
    auto id = std::make_shared<lang::Catalog>();
    auto en = std::make_shared<lang::Catalog>();
    std::string error;
    CHECK(id->parse("@id = id\n@name = Indonesia\na = satu\nb = hitung {0} dan {1} {0}\n", error));
    CHECK(en->parse("@id = en\n@name = English\na = one\n", error));
    lang::Translator translator;
    CHECK(translator.text("a") == "a");
    translator.set(en, id);
    CHECK(translator.text("a") == "one");
    CHECK(translator.text("b") == "hitung {0} dan {1} {0}");
    CHECK(translator.format("b", {"X", "Y"}) == "hitung X dan Y X");
    CHECK(translator.text("zzz") == "zzz");
    CHECK(lang::substitute("{0}{2}{x}{", {"a", "b"}) == "a{x}{");
    CHECK(lang::substitute("tanpa", {}) == "tanpa");
    CHECK(translator.primary() == en.get());
}

void testRegistry() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "cad3d-language-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "a.lang") << "@id = aa\n@name = Alpha\nk = A\n";
    std::ofstream(dir / "b.lang") << "@id = bb\n@name = Beta\nk = B\n";
    std::ofstream(dir / "rusak.lang") << "bukan header\n";
    std::ofstream(dir / "catatan.txt") << "@id = zz\n@name = Z\n";

    lang::Registry registry;
    std::string error;
    CHECK(registry.scanDirectory(dir.string(), error));
    CHECK(registry.entries().size() == 2);
    CHECK(registry.entries()[0].info.id == "aa" && registry.entries()[1].info.name == "Beta");

    lang::Catalog catalog;
    CHECK(registry.load("bb", catalog, error) && get(catalog, "k") == "B");
    CHECK(!registry.load("zz", catalog, error) && error.find("tidak ditemukan") != std::string::npos);
    CHECK(get(catalog, "k") == "B");

    static const char memory[] = "@id = mm\n@name = Memori\nk = M\n";
    CHECK(registry.addMemory(memory, error));
    CHECK(registry.load("mm", catalog, error) && get(catalog, "k") == "M");
    CHECK(!registry.addMemory("tanpa header", error));
    CHECK(registry.entries().size() == 3);

    CHECK(!registry.scanDirectory((dir / "tidak-ada").string(), error));
    fs::remove_all(dir);
}

void testShippedData() {
    lang::Registry registry;
    std::string error;
    CHECK(registry.scanDirectory(LANGUAGE_DATA_DIR, error));
    lang::Catalog base;
    CHECK(registry.load("id", base, error));
    CHECK(base.size() > 20);
    for (const auto& entry : registry.entries()) {
        lang::Catalog other;
        CHECK(registry.load(entry.info.id, other, error));
        CHECK(other.size() == base.size());
        std::string_view text, same;
        for (const char* key : {"tab.file", "tab.settings", "dialog.confirm.text", "status.ok", "status.block"})
            CHECK(other.find(key, text) && !text.empty());
        CHECK(other.find("status.bake.saved", text) && text.find("{0}") != std::string_view::npos);
        (void)same;
    }
}

}  // namespace

int main() {
    testParse();
    testErrors();
    testInfo();
    testTranslator();
    testRegistry();
    testShippedData();
    if (failures == 0)
        std::puts("language-test: ok");
    return failures == 0 ? 0 : 1;
}
