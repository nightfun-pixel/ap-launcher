#include "core/launcher_patch.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "core/asar.h"
#include "core/fileio.h"
#include "core/json.h"
#include "core/log.h"
#include "core/messages.h"
#include "core/sha256.h"
#include "core/text.h"

namespace blueward {
namespace {

constexpr const wchar_t* kLauncherExe = L"AZUPRO_JP_Gamelauncher.exe";
constexpr const wchar_t* kAsarRelative = L"resources\\app.asar";
constexpr const wchar_t* kOldSuffix = L".blueward-old";
constexpr const wchar_t* kNewSuffix = L".blueward-new";

constexpr const char* kLocaleLine =
    "const locale = Object.keys(resources).includes(systemLocale) ? systemLocale : langConfig || \"en\";";
constexpr const char* kLocalePatched = "const locale = \"ja\";";
constexpr const char* kMarkerPrefix = "AZUPROMILIA_RU:";
constexpr const char* kCssPrefix = "AZUPROMILIA_RU_CSS:";
constexpr const char* kCssEnd = "AZUPROMILIA_RU_CSS_END";
constexpr const char* kNewsPrefix = "AZUPROMILIA_RU_NEWS:";
constexpr const char* kNewsEnd = "AZUPROMILIA_RU_NEWS_END";
constexpr const char* kCssBlockBegin = "/* AZUPROMILIA_RU_CSS:";
constexpr const char* kCssBlockEnd = "/* AZUPROMILIA_RU_CSS_END */";
constexpr const char* kNewsBlockBegin = "/* AZUPROMILIA_RU_NEWS:";
constexpr const char* kNewsBlockEnd = "/* AZUPROMILIA_RU_NEWS_END */";

struct TextEdit {
    std::size_t start = 0;
    std::size_t end = 0;
    std::string text;
};

bool StartsWith(const std::string& text, const char* prefix) {
    const std::size_t size = std::strlen(prefix);
    return text.size() >= size && text.compare(0, size, prefix) == 0;
}

bool EndsWith(const std::string& text, const char* suffix) {
    const std::size_t size = std::strlen(suffix);
    return text.size() >= size && text.compare(text.size() - size, size, suffix) == 0;
}

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string BaseNameOf(const std::string& path) {
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool IsHexSuffix(const std::string& name, const char* prefix, const char* suffix) {
    const std::size_t prefixSize = std::strlen(prefix);
    const std::size_t suffixSize = std::strlen(suffix);
    if (name.size() <= prefixSize + suffixSize) return false;
    if (name.compare(0, prefixSize, prefix) != 0) return false;
    if (name.compare(name.size() - suffixSize, suffixSize, suffix) != 0) return false;
    const std::string middle = name.substr(prefixSize, name.size() - prefixSize - suffixSize);
    return std::all_of(middle.begin(), middle.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
}

std::string JsonQuote(std::string_view text) {
    std::string out;
    out.push_back('"');
    for (unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof buffer, "\\u%04x", c);
                    out += buffer;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

void AppendUtf8(std::string& out, unsigned cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decodes a JS/JSON double-quoted literal that starts at `quote`.
bool ParseJsString(const std::string& text, std::size_t quote, std::string& out, std::size_t& end) {
    if (quote >= text.size() || text[quote] != '"') return false;
    out.clear();
    std::size_t i = quote + 1;
    while (i < text.size()) {
        const char c = text[i];
        if (c == '"') {
            end = i + 1;
            return true;
        }
        if (c != '\\') {
            out.push_back(c);
            ++i;
            continue;
        }
        if (i + 1 >= text.size()) return false;
        const char escape = text[i + 1];
        i += 2;
        switch (escape) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (i + 4 > text.size()) return false;
                unsigned cp = 0;
                for (int k = 0; k < 4; ++k) {
                    const int digit = HexDigit(text[i + k]);
                    if (digit < 0) return false;
                    cp = cp * 16 + static_cast<unsigned>(digit);
                }
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= text.size() && text[i] == '\\' && text[i + 1] == 'u') {
                    unsigned low = 0;
                    bool ok = true;
                    for (int k = 0; k < 4; ++k) {
                        const int digit = HexDigit(text[i + 2 + k]);
                        if (digit < 0) {
                            ok = false;
                            break;
                        }
                        low = low * 16 + static_cast<unsigned>(digit);
                    }
                    if (ok && low >= 0xDC00 && low <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        i += 6;
                    }
                }
                AppendUtf8(out, cp);
                break;
            }
            default: out.push_back(escape);
        }
    }
    return false;
}

// `open` points at '{'; returns the matching '}' or npos. Strings, template strings and comments
// are skipped so a brace inside a message cannot end the block early.
std::size_t FindMatchingBrace(const std::string& text, std::size_t open) {
    int depth = 0;
    bool inString = false;
    char quote = 0;
    bool escaped = false;
    bool lineComment = false;
    bool blockComment = false;
    for (std::size_t i = open; i < text.size(); ++i) {
        const char c = text[i];
        const char next = i + 1 < text.size() ? text[i + 1] : '\0';
        if (lineComment) {
            if (c == '\n') lineComment = false;
            continue;
        }
        if (blockComment) {
            if (c == '*' && next == '/') {
                blockComment = false;
                ++i;
            }
            continue;
        }
        if (inString) {
            if (escaped) {
                escaped = false;
                continue;
            }
            if (c == '\\') {
                escaped = true;
                continue;
            }
            if (c == quote) inString = false;
            continue;
        }
        if (c == '/' && next == '/') {
            lineComment = true;
            ++i;
            continue;
        }
        if (c == '/' && next == '*') {
            blockComment = true;
            ++i;
            continue;
        }
        if (c == '"' || c == '\'' || c == '`') {
            inString = true;
            quote = c;
            continue;
        }
        if (c == '{') {
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0) return i;
        }
    }
    return std::string::npos;
}

std::size_t ReplaceAll(std::string& text, std::string_view from, std::string_view to) {
    if (from.empty()) return 0;
    std::size_t count = 0;
    std::size_t position = 0;
    while ((position = text.find(from, position)) != std::string::npos) {
        text.replace(position, from.size(), to);
        position += to.size();
        ++count;
    }
    return count;
}

void ApplyEdits(std::string& text, const std::vector<TextEdit>& edits) {
    for (auto it = edits.rbegin(); it != edits.rend(); ++it) text.replace(it->start, it->end - it->start, it->text);
}

void StripBlock(std::string& text, const char* begin, const char* end) {
    while (true) {
        const std::size_t start = text.find(begin);
        if (start == std::string::npos) return;
        const std::size_t close = text.find(end, start);
        if (close == std::string::npos) return;
        std::size_t after = close + std::strlen(end);
        if (after < text.size() && text[after] == '\n') ++after;
        text.erase(start, after - start);
    }
}

std::string TrimTrailing(const std::string& text) {
    std::size_t end = text.size();
    while (end > 0 && IsSpace(text[end - 1])) --end;
    return text.substr(0, end);
}

// ---------------------------------------------------------------- translation units

bool CollectMessageEdits(const std::string& js, const LauncherPack& pack, std::vector<TextEdit>& edits,
                         std::string& error) {
    const std::size_t messagesStart = js.find("const messages = {");
    if (messagesStart == std::string::npos) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    const std::size_t langConfig = js.find("const langConfig", messagesStart);
    if (langConfig == std::string::npos) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    std::size_t jaBrace = std::string::npos;
    for (std::size_t i = messagesStart; i + 4 <= langConfig; ++i) {
        if (js.compare(i, 4, "\"ja\"") != 0) continue;
        std::size_t j = i + 4;
        while (j < langConfig && IsSpace(js[j])) ++j;
        if (j >= langConfig || js[j] != ':') continue;
        ++j;
        while (j < langConfig && IsSpace(js[j])) ++j;
        if (j < langConfig && js[j] == '{') {
            jaBrace = j;
            break;
        }
    }
    if (jaBrace == std::string::npos) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    const std::size_t jaEnd = FindMatchingBrace(js, jaBrace);
    if (jaEnd == std::string::npos) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }

    const std::string needle = "return _normalize([";
    std::vector<std::size_t> calls;
    for (std::size_t p = js.find(needle, jaBrace); p != std::string::npos && p < jaEnd; p = js.find(needle, p + 1))
        calls.push_back(p);
    if (calls.size() != pack.messages.size()) {
        error = "E_LAUNCHER_VERSION";
        return false;
    }

    edits.clear();
    edits.reserve(calls.size());
    for (std::size_t i = 0; i < calls.size(); ++i) {
        std::size_t q = calls[i] + needle.size();
        while (q < jaEnd && IsSpace(js[q])) ++q;
        if (q >= jaEnd || js[q] != '"') {
            error = "E_LAUNCHER_FORMAT";
            return false;
        }
        std::string value;
        std::size_t end = 0;
        if (!ParseJsString(js, q, value, end)) {
            error = "E_LAUNCHER_FORMAT";
            return false;
        }
        if (value != pack.messages[i].first) {
            // The installed launcher is not the build this pack describes, or it is already
            // translated. Either way the caller needs an untouched original.
            error = "E_LAUNCHER_VERSION";
            return false;
        }
        edits.push_back({q, end, JsonQuote(pack.messages[i].second)});
    }
    return true;
}

bool PatchLocale(std::string& js) {
    if (ReplaceAll(js, kLocaleLine, kLocalePatched) > 0) return true;
    return js.find(kLocalePatched) != std::string::npos;
}

int PatchTray(std::string& js) {
    int changed = 0;
    changed += static_cast<int>(ReplaceAll(js, "show: \"ランチャー表示\"", "show: \"Показать главное окно\""));
    changed += static_cast<int>(ReplaceAll(js, "exit: \"ランチャーを終了する\"", "exit: \"Выход из лаунчера\""));
    changed += static_cast<int>(ReplaceAll(js, "tray.setToolTip(\"アズールプロミリア\")", "tray.setToolTip(\"Azur Promilia\")"));
    return changed;
}

std::string BuildMainScreenCss(const LauncherPack& pack) {
    const std::string label = JsonQuote(pack.officialWebsite);
    return std::string("\n/* ") + kCssPrefix + pack.hash + " */\n" +
           "/* Кнопка «Официальный сайт»: японская подпись впечена в btn_site*.png.\n"
           "   Размываем её и рисуем русский текст поверх. Кнопка «Старт» использует\n"
           "   готовые русские PNG. */\n"
           ".game-control-container .button-order-wrapper {\n"
           "  position: relative;\n"
           "}\n"
           ".game-control-container .button-order-wrapper::before {\n"
           "  content: \"\";\n"
           "  position: absolute;\n"
           "  z-index: 2;\n"
           "  pointer-events: none;\n"
           "  background: rgba(0, 0, 0, 0.5);\n"
           "  -webkit-backdrop-filter: blur(6px);\n"
           "  backdrop-filter: blur(6px);\n"
           "  -webkit-mask-image: radial-gradient(ellipse 74% 80% at 50% 50%, #000 45%, transparent 100%);\n"
           "  mask-image: radial-gradient(ellipse 74% 80% at 50% 50%, #000 45%, transparent 100%);\n"
           "}\n"
           ".game-control-container .button-order-wrapper:nth-of-type(1)::before {\n"
           "  left: 40px;\n"
           "  top: 16px;\n"
           "  width: 184px;\n"
           "  height: 40px;\n"
           "}\n"
           ".game-control-container .button-order-wrapper::after {\n"
           "  content: \"\";\n"
           "  position: absolute;\n"
           "  z-index: 3;\n"
           "  left: 0;\n"
           "  top: 0;\n"
           "  width: 100%;\n"
           "  height: 100%;\n"
           "  box-sizing: border-box;\n"
           "  display: flex;\n"
           "  align-items: center;\n"
           "  justify-content: center;\n"
           "  pointer-events: none;\n"
           "  color: #fff;\n"
           "  font-family: \"Palatino Linotype\", \"Book Antiqua\", Palatino, Georgia, serif;\n"
           "  font-weight: 400;\n"
           "  line-height: 1;\n"
           "  white-space: nowrap;\n"
           "  text-shadow: 0 0 1px rgba(0, 0, 0, 0.95), 0 0 3px rgba(0, 0, 0, 0.9), 0 0 6px rgba(0, 0, 0, 0.75), 0 0 10px rgba(170, 205, 255, 0.28);\n"
           "}\n"
           ".game-control-container .button-order-wrapper:nth-of-type(1)::after {\n"
           "  content: " + label + ";\n"
           "  font-size: 17px;\n"
           "  letter-spacing: 0.2px;\n"
           "  padding-left: 10px;\n"
           "}\n"
           "/* " + std::string(kCssEnd) + " */\n";
}

struct NewsAnchor {
    const char* raw;
    const char* patched;
};

const NewsAnchor kNewsAnchors[] = {
    {"typeList.push(item.typeLabel);", "typeList.push(__azupRu(item.typeLabel));"},
    {"typeList.push(typeItem.notice_type);", "typeList.push(__azupRu(typeItem.notice_type));"},
    {"newsMap.value[item.typeLabel] =", "newsMap.value[__azupRu(item.typeLabel)] ="},
    {"newsMap.value[typeItem.notice_type] =", "newsMap.value[__azupRu(typeItem.notice_type)] ="},
    {"title: item2.title", "title: __azupRu(item2.title)"},
    {"title: newsItem.notice_title", "title: __azupRu(newsItem.notice_title)"},
};

std::string BuildNewsHelper(const LauncherPack& pack) {
    std::string map = "{";
    for (std::size_t i = 0; i < pack.news.size(); ++i) {
        if (i) map += ',';
        map += JsonQuote(pack.news[i].first);
        map += ':';
        map += JsonQuote(pack.news[i].second);
    }
    map += "}";
    return std::string("\n/* ") + kNewsPrefix + pack.hash + " */\n" + "const __azupRuMap = " + map + ";\n" +
           "const __azupRuNorm = (s) => String(s == null ? \"\" : s).replace(/[\\s\\u3000]+/g, \"\").replace(/\\u2026/g, \"...\");\n" +
           "const __azupRu = (s) => __azupRuMap[s] || __azupRuMap[__azupRuNorm(s)] || s;\n" + "/* " + kNewsEnd + " */\n";
}

bool PatchNews(std::string& js, const LauncherPack& pack, bool& patched) {
    std::string out = js;
    StripBlock(out, kNewsBlockBegin, kNewsBlockEnd);
    int missing = 0;
    for (const NewsAnchor& anchor : kNewsAnchors) {
        if (out.find(anchor.patched) != std::string::npos) continue;
        if (ReplaceAll(out, anchor.raw, anchor.patched) > 0) continue;
        ++missing;
    }
    if (missing > 0) {
        patched = false;
        return false;
    }
    out = TrimTrailing(out) + "\n" + BuildNewsHelper(pack);
    js = std::move(out);
    patched = true;
    return true;
}

// ---------------------------------------------------------------- archive inspection

struct BundlePaths {
    std::string renderer;
    std::string css;
    std::string news;
    std::string pngNormal;
    std::string pngHover;
    std::vector<std::string> mainJs;
    std::vector<std::string> html;
};

bool ResolveBundles(const Asar& asar, BundlePaths& out, std::string& error) {
    out = BundlePaths();
    for (const AsarFile& file : asar.files()) {
        const std::string& path = file.path;
        std::string text;
        if (StartsWith(path, "out/renderer/assets/")) {
            const std::string name = BaseNameOf(path);
            if (EndsWith(name, ".js")) {
                if (!asar.ReadPath(path, text, error)) return false;
                if (out.renderer.empty() && text.find("const messages = {") != std::string::npos) {
                    out.renderer = path;
                } else if (out.news.empty() && text.find("requestBannerAndNews") != std::string::npos) {
                    out.news = path;
                }
            } else if (EndsWith(name, ".css")) {
                if (!asar.ReadPath(path, text, error)) return false;
                if (out.css.empty() && text.find(".game-control-container") != std::string::npos &&
                    text.find(".button-order-wrapper") != std::string::npos) {
                    out.css = path;
                }
            } else if (EndsWith(name, ".png")) {
                if (out.pngNormal.empty() && IsHexSuffix(name, "btn_start-", ".png")) out.pngNormal = path;
                else if (out.pngHover.empty() && IsHexSuffix(name, "btn_start_h-", ".png")) out.pngHover = path;
            }
        } else if (StartsWith(path, "out/main/") && EndsWith(path, ".js")) {
            out.mainJs.push_back(path);
        } else if (EndsWith(path, ".html")) {
            out.html.push_back(path);
        }
    }
    if (out.renderer.empty() || out.css.empty() || out.pngNormal.empty() || out.pngHover.empty()) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    return true;
}

bool IsOriginalLauncher(Asar& asar, const LauncherPack& pack, std::string& error) {
    BundlePaths paths;
    if (!ResolveBundles(asar, paths, error)) return false;
    std::string renderer;
    if (!asar.ReadPath(paths.renderer, renderer, error)) return false;
    std::vector<TextEdit> edits;
    return CollectMessageEdits(renderer, pack, edits, error);
}

bool ReadAllFiles(const Asar& asar, const BundlePaths& paths, std::string& renderer, std::string& css, std::string& error) {
    return asar.ReadPath(paths.renderer, renderer, error) && (!paths.css.empty() ? asar.ReadPath(paths.css, css, error) : true);
}

bool BuildPatchedArchive(Asar& base, const LauncherPack& pack, const std::wstring& outPath, LauncherPatchReport& report,
                         std::string& error) {
    BundlePaths paths;
    if (!ResolveBundles(base, paths, error)) return false;

    std::vector<std::pair<std::string, std::string>> replacements;

    std::string renderer;
    if (!base.ReadPath(paths.renderer, renderer, error)) return false;
    std::vector<TextEdit> edits;
    if (!CollectMessageEdits(renderer, pack, edits, error)) return false;
    ApplyEdits(renderer, edits);
    if (!PatchLocale(renderer)) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    renderer += std::string("\n/* ") + kMarkerPrefix + pack.hash + " */\n";
    report.messages = static_cast<int>(edits.size());
    replacements.emplace_back(paths.renderer, renderer);

    std::string css;
    if (!base.ReadPath(paths.css, css, error)) return false;
    StripBlock(css, kCssBlockBegin, kCssBlockEnd);
    css = TrimTrailing(css) + "\n" + BuildMainScreenCss(pack);
    replacements.emplace_back(paths.css, css);

    replacements.emplace_back(paths.pngNormal, pack.pngNormal);
    replacements.emplace_back(paths.pngHover, pack.pngHover);

    for (const std::string& path : paths.mainJs) {
        std::string text;
        if (!base.ReadPath(path, text, error)) return false;
        const bool locale = PatchLocale(text);
        const int tray = PatchTray(text);
        if (locale || tray > 0) replacements.emplace_back(path, text);
    }

    for (const std::string& path : paths.html) {
        std::string text;
        if (!base.ReadPath(path, text, error)) return false;
        if (ReplaceAll(text, "<title>アズールプロミリア</title>", "<title>Azur Promilia</title>") > 0)
            replacements.emplace_back(path, text);
    }

    if (!paths.news.empty()) {
        std::string text;
        if (!base.ReadPath(paths.news, text, error)) return false;
        bool patched = false;
        PatchNews(text, pack, patched);
        report.newsPatched = patched;
        if (patched) replacements.emplace_back(paths.news, text);
    }

    return base.WriteWith(replacements, outPath, error);
}

bool VerifyPatchedArchive(const std::wstring& path, const LauncherPack& pack, std::size_t expectedEntries, bool newsPatched,
                          std::string& error) {
    Asar asar;
    if (!asar.Open(path, error)) return false;
    if (asar.files().size() != expectedEntries) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    BundlePaths paths;
    if (!ResolveBundles(asar, paths, error)) return false;
    std::string renderer, css;
    if (!ReadAllFiles(asar, paths, renderer, css, error)) return false;
    if (renderer.find(std::string(kMarkerPrefix) + pack.hash) == std::string::npos) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    if (css.find(std::string(kCssPrefix) + pack.hash) == std::string::npos ||
        css.find(pack.officialWebsite) == std::string::npos) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    std::string normal, hover;
    if (!asar.ReadPath(paths.pngNormal, normal, error) || !asar.ReadPath(paths.pngHover, hover, error)) return false;
    std::string normalHash, hoverHash;
    if (!Sha256String(normal, normalHash) || !Sha256String(hover, hoverHash)) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    std::string expectedNormal, expectedHover;
    if (!Sha256String(pack.pngNormal, expectedNormal) || !Sha256String(pack.pngHover, expectedHover)) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    if (normalHash != expectedNormal || hoverHash != expectedHover) {
        error = "E_LAUNCHER_FORMAT";
        return false;
    }
    if (newsPatched) {
        std::string news;
        if (!asar.ReadPath(paths.news, news, error)) return false;
        if (news.find(std::string(kNewsPrefix) + pack.hash) == std::string::npos) {
            error = "E_LAUNCHER_FORMAT";
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------- state

struct LauncherState {
    bool valid = false;
    std::string installDir;
    std::string launcherVersion;
    std::string originalSha256;
    std::string patchedSha256;
    std::string pack;
    std::string patchedAt;
    std::string origin;
    std::uint64_t patchedSize = 0;
    std::uint64_t patchedWriteTime = 0;
};

std::wstring LauncherStateDir(const std::wstring& stateDir) { return stateDir + L"\\launcher"; }
std::wstring LauncherStatePath(const std::wstring& stateDir) { return LauncherStateDir(stateDir) + L"\\state.json"; }
std::wstring LauncherOriginalPath(const std::wstring& stateDir) {
    return LauncherStateDir(stateDir) + L"\\originals\\app.asar";
}

bool ReadLauncherState(const std::wstring& stateDir, LauncherState& out) {
    out = LauncherState();
    std::string text;
    if (!FileExists(LauncherStatePath(stateDir))) return false;
    if (!ReadFileBytes(LauncherStatePath(stateDir), text, 1u << 20)) return false;
    Json root;
    std::string error;
    if (!ParseJson(text, root, error) || !root.isObject()) return false;
    const Json* schema = root.Find("schema");
    if (!schema || schema->asInt(0) != 1) return false;
    auto str = [&](const char* key) -> std::string {
        const Json* value = root.Find(key);
        return value && value->isString() ? value->asString() : std::string();
    };
    out.installDir = str("install_dir");
    out.launcherVersion = str("launcher_version");
    out.originalSha256 = str("original_sha256");
    out.patchedSha256 = str("patched_sha256");
    out.pack = str("pack");
    out.patchedAt = str("patched_at");
    out.origin = str("origin");
    const Json* size = root.Find("patched_size");
    const Json* writeTime = root.Find("patched_write_time");
    out.patchedSize = size ? static_cast<std::uint64_t>(size->asInt(0)) : 0;
    out.patchedWriteTime = writeTime ? static_cast<std::uint64_t>(writeTime->asInt(0)) : 0;
    out.valid = !out.originalSha256.empty() && !out.patchedSha256.empty();
    return out.valid;
}

bool WriteLauncherState(const std::wstring& stateDir, const LauncherState& state, std::string& error) {
    if (!MakeDirs(LauncherStateDir(stateDir))) {
        error = "E_LAUNCHER_STATE";
        return false;
    }
    Json root = Json::Object();
    root.Set("schema", Json::Int(1));
    root.Set("install_dir", Json::String(state.installDir));
    root.Set("launcher_version", Json::String(state.launcherVersion));
    root.Set("original_sha256", Json::String(state.originalSha256));
    root.Set("patched_sha256", Json::String(state.patchedSha256));
    root.Set("patched_size", Json::Int(static_cast<std::int64_t>(state.patchedSize)));
    root.Set("patched_write_time", Json::Int(static_cast<std::int64_t>(state.patchedWriteTime)));
    root.Set("pack", Json::String(state.pack));
    root.Set("patched_at", Json::String(state.patchedAt));
    root.Set("origin", Json::String(state.origin));
    return WriteFileAtomic(LauncherStatePath(stateDir), DumpJson(root), error);
}

bool FileStamp(const std::wstring& path, std::uint64_t& size, std::uint64_t& writeTime) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;
    size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    writeTime = (static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
    return true;
}

bool SwapIn(const std::wstring& newPath, const std::wstring& target, std::string& error) {
    std::wstring old = target + kOldSuffix;
    RemoveFile(old);
    if (!MoveFileExW(target.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "E_LAUNCHER_WRITE";
        return false;
    }
    if (!MoveFileExW(newPath.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        MoveFileExW(old.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        error = "E_LAUNCHER_WRITE";
        return false;
    }
    RemoveFile(old);
    return true;
}

std::string NowIso() {
    SYSTEMTIME time{};
    GetSystemTime(&time);
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%04u-%02u-%02uT%02u:%02u:%02uZ", time.wYear, time.wMonth, time.wDay, time.wHour,
                  time.wMinute, time.wSecond);
    return buffer;
}

}  // namespace

bool FindOfficialLauncher(const std::wstring& gameDir, OfficialLauncher& out) {
    out = OfficialLauncher();
    auto probe = [&](const std::wstring& dir) -> bool {
        if (dir.empty()) return false;
        if (!FileExists(dir + L"\\" + kLauncherExe)) return false;
        if (!FileExists(dir + L"\\" + kAsarRelative)) return false;
        out.dir = dir;
        out.asarPath = dir + L"\\" + kAsarRelative;
        return true;
    };

    if (!gameDir.empty()) {
        const std::wstring parent = ParentDir(gameDir);
        if (probe(parent + L"\\AZUPRO_JP_Gamelauncher")) return true;
        const std::wstring grand = ParentDir(parent);
        if (!grand.empty() && probe(grand + L"\\AZUPRO_JP_Gamelauncher")) return true;
    }

    wchar_t buffer[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"ProgramFiles", buffer, MAX_PATH) > 0 && probe(std::wstring(buffer) + L"\\YostarGames\\AZUPRO_JP_Gamelauncher"))
        return true;
    if (GetEnvironmentVariableW(L"ProgramFiles(x86)", buffer, MAX_PATH) > 0 &&
        probe(std::wstring(buffer) + L"\\YostarGames\\AZUPRO_JP_Gamelauncher"))
        return true;

    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if ((drives & (1u << i)) == 0) continue;
        const wchar_t letter = static_cast<wchar_t>(L'A' + i);
        const std::wstring drive = std::wstring(1, letter) + L":\\";
        if (GetDriveTypeW(drive.c_str()) != DRIVE_FIXED) continue;
        if (probe(drive + L"YostarGames\\AZUPRO_JP_Gamelauncher")) return true;
        if (probe(drive + L"Games\\YostarGames\\AZUPRO_JP_Gamelauncher")) return true;
        if (probe(drive + L"AZUPRO_JP_Gamelauncher")) return true;
    }
    return false;
}

bool LauncherStatePresent(const std::wstring& stateDir) {
    LauncherState state;
    return ReadLauncherState(stateDir, state);
}

OfficialLauncherState ReadOfficialLauncherState(const std::wstring& stateDir, const OfficialLauncher& launcher) {
    if (launcher.asarPath.empty() || !FileExists(launcher.asarPath)) return OfficialLauncherState::NotFound;
    LauncherState state;
    if (!ReadLauncherState(stateDir, state)) {
        // No record: the archive is either untouched or translated by the Node patcher.
        Asar asar;
        std::string error;
        if (!asar.Open(launcher.asarPath, error)) return OfficialLauncherState::NotFound;
        BundlePaths paths;
        if (!ResolveBundles(asar, paths, error)) return OfficialLauncherState::NotFound;
        std::string renderer;
        if (!asar.ReadPath(paths.renderer, renderer, error)) return OfficialLauncherState::NotFound;
        return renderer.find(kMarkerPrefix) != std::string::npos ? OfficialLauncherState::Patched
                                                                 : OfficialLauncherState::Original;
    }
    std::uint64_t size = 0, writeTime = 0;
    if (!FileStamp(launcher.asarPath, size, writeTime)) return OfficialLauncherState::Modified;
    if (size == state.patchedSize) return OfficialLauncherState::Patched;
    std::string hash;
    if (Sha256File(launcher.asarPath, hash) && hash == state.originalSha256) return OfficialLauncherState::Original;
    return OfficialLauncherState::Modified;
}

bool ApplyOfficialLauncherPatch(const OfficialLauncher& launcher, const std::wstring& stateDir, const LauncherPack& pack,
                                const std::function<bool()>& launcherRunning, LauncherPatchReport& report,
                                std::wstring& message) {
    report = LauncherPatchReport();
    report.pack = pack.packId;
    auto fail = [&](const char* code, const wchar_t* text) {
        report.code = code;
        message = text;
        LogWarn(L"лаунчер: " + std::wstring(text) + L" (" + Widen(code) + L")");
        return false;
    };

    if (launcherRunning && launcherRunning()) return fail("E_LAUNCHER_RUNNING", msg::FromUtf8(msg::kLauncherRunning).c_str());
    if (launcher.asarPath.empty() || !FileExists(launcher.asarPath))
        return fail("E_LAUNCHER_NOT_FOUND", msg::FromUtf8(msg::kLauncherNotFound).c_str());

    LauncherState state;
    ReadLauncherState(stateDir, state);
    if (state.valid && state.pack == pack.packId && ReadOfficialLauncherState(stateDir, launcher) == OfficialLauncherState::Patched) {
        report.changed = false;
        message = msg::FromUtf8(msg::kLauncherAlready);
        return true;
    }

    std::string error;
    const std::wstring originalPath = LauncherOriginalPath(stateDir);
    // A saved copy without a matching state record cannot be trusted: the launcher may have been
    // updated since, and patching an old build over a new one is worse than refusing.
    if (FileExists(originalPath)) {
        std::string savedHash;
        const bool matchesState = state.valid && Sha256File(originalPath, savedHash) && savedHash == state.originalSha256;
        if (!matchesState) RemoveFile(originalPath);
    }

    // Pick an untouched archive: the installed one, our saved original, or the sibling backup the
    // Node patcher leaves beside app.asar.
    std::wstring basePath;
    std::string origin;
    {
        Asar current;
        if (current.Open(launcher.asarPath, error)) {
            std::string probe;
            if (IsOriginalLauncher(current, pack, probe)) {
                basePath = launcher.asarPath;
                origin = "installed";
            }
        }
        if (basePath.empty() && state.valid && FileExists(originalPath)) {
            Asar saved;
            std::string probe;
            if (saved.Open(originalPath, probe) && IsOriginalLauncher(saved, pack, probe)) {
                basePath = originalPath;
                origin = "state";
            }
        }
        if (basePath.empty()) {
            const std::wstring sibling = launcher.asarPath + L".bak";
            Asar backup;
            std::string probe;
            if (FileExists(sibling) && backup.Open(sibling, probe) && IsOriginalLauncher(backup, pack, probe)) {
                if (!MakeDirs(ParentDir(originalPath)) || !CopyFileAtomic(sibling, originalPath, probe))
                    return fail("E_LAUNCHER_STATE", msg::FromUtf8(msg::kLauncherNoOriginal).c_str());
                basePath = originalPath;
                origin = "sibling-bak";
            }
        }
    }
    if (basePath.empty()) {
        // Distinguish "not this launcher version" from "changed by another tool".
        Asar current;
        std::string probe;
        bool opened = current.Open(launcher.asarPath, probe);
        if (!opened) return fail("E_LAUNCHER_FORMAT", msg::FromUtf8(msg::kLauncherBroken).c_str());
        BundlePaths paths;
        if (!ResolveBundles(current, paths, probe))
            return fail("E_LAUNCHER_FORMAT", msg::FromUtf8(msg::kLauncherBroken).c_str());
        std::string renderer;
        if (!current.ReadPath(paths.renderer, renderer, probe))
            return fail("E_LAUNCHER_FORMAT", msg::FromUtf8(msg::kLauncherBroken).c_str());
        std::vector<TextEdit> edits;
        if (CollectMessageEdits(renderer, pack, edits, probe) || renderer.find(kMarkerPrefix) != std::string::npos)
            return fail("E_LAUNCHER_FOREIGN", msg::FromUtf8(msg::kLauncherForeign).c_str());
        return fail("E_LAUNCHER_VERSION", msg::FromUtf8(msg::kLauncherUnsupported).c_str());
    }

    Asar base;
    if (!base.Open(basePath, error)) return fail("E_LAUNCHER_FORMAT", msg::FromUtf8(msg::kLauncherBroken).c_str());
    const std::size_t baseEntries = base.files().size();

    const std::wstring newPath = launcher.asarPath + kNewSuffix;
    RemoveFile(newPath);
    if (!BuildPatchedArchive(base, pack, newPath, report, error)) {
        RemoveFile(newPath);
        if (error == "E_LAUNCHER_VERSION") return fail("E_LAUNCHER_VERSION", msg::FromUtf8(msg::kLauncherUnsupported).c_str());
        return fail("E_LAUNCHER_WRITE", L"Не удалось собрать app.asar с переводом.");
    }

    bool verified = VerifyPatchedArchive(newPath, pack, baseEntries, report.newsPatched, error);
    if (verified && launcherRunning && launcherRunning()) {
        RemoveFile(newPath);
        return fail("E_LAUNCHER_RUNNING", msg::FromUtf8(msg::kLauncherRunning).c_str());
    }

    std::string originalSha;
    std::string patchedSha;
    if (!verified || !Sha256File(basePath, originalSha)) {
        RemoveFile(newPath);
        return fail("E_LAUNCHER_FORMAT", msg::FromUtf8(msg::kLauncherBroken).c_str());
    }
    if (!Sha256File(newPath, patchedSha)) {
        RemoveFile(newPath);
        return fail("E_LAUNCHER_WRITE", L"Не удалось проверить новый app.asar.");
    }

    // Keep the untouched archive outside the launcher folder before the first write.
    if (!IsSamePath(basePath, originalPath) &&
        (!MakeDirs(ParentDir(originalPath)) || !CopyFileAtomic(basePath, originalPath, error))) {
        RemoveFile(newPath);
        return fail("E_LAUNCHER_STATE", msg::FromUtf8(msg::kLauncherNoOriginal).c_str());
    }

    if (!SwapIn(newPath, launcher.asarPath, error)) {
        RemoveFile(newPath);
        if (launcherRunning && launcherRunning()) return fail("E_LAUNCHER_RUNNING", msg::FromUtf8(msg::kLauncherRunning).c_str());
        return fail("E_LAUNCHER_WRITE", L"Не удалось записать app.asar. Закройте лаунчер и повторите.");
    }

    LauncherState next;
    next.installDir = Narrow(launcher.dir);
    next.launcherVersion = pack.launcherVersion;
    next.originalSha256 = originalSha;
    next.patchedSha256 = patchedSha;
    next.pack = pack.packId;
    next.patchedAt = NowIso();
    next.origin = origin;
    FileStamp(launcher.asarPath, next.patchedSize, next.patchedWriteTime);
    std::string stateError;
    if (!WriteLauncherState(stateDir, next, stateError)) {
        // The files are already swapped; the archive is valid, so only the bookkeeping failed.
        LogWarn(L"лаунчер: не удалось сохранить состояние: " + Widen(stateError));
    }

    report.changed = true;
    report.code.clear();
    message = msg::FromUtf8(msg::kLauncherPatched);
    LogInfo(L"лаунчер переведён: " + launcher.dir + L", строк " + std::to_wstring(report.messages));
    return true;
}

bool RestoreOfficialLauncher(const OfficialLauncher& launcher, const std::wstring& stateDir,
                             const std::function<bool()>& launcherRunning, std::wstring& message) {
    if (launcherRunning && launcherRunning()) {
        message = msg::FromUtf8(msg::kLauncherRunning);
        return false;
    }
    LauncherState state;
    if (!ReadLauncherState(stateDir, state)) {
        // No record of our own. If the Node patcher translated this archive it left the untouched
        // original as app.asar.bak beside it; adopt that as the restore source.
        const std::wstring sibling = launcher.asarPath + L".bak";
        if (!FileExists(launcher.asarPath) || !FileExists(sibling)) {
            message = msg::FromUtf8(msg::kLauncherRestoreNone);
            return true;
        }
        Asar current;
        std::string probe;
        if (!current.Open(launcher.asarPath, probe)) {
            message = msg::FromUtf8(msg::kLauncherBroken);
            return false;
        }
        BundlePaths paths;
        std::string renderer;
        const bool translated = ResolveBundles(current, paths, probe) && current.ReadPath(paths.renderer, renderer, probe) &&
                                renderer.find(kMarkerPrefix) != std::string::npos;
        if (!translated) {
            message = msg::FromUtf8(msg::kLauncherRestoreNone);
            return true;
        }
        Asar backup;
        if (!backup.Open(sibling, probe) || !ResolveBundles(backup, paths, probe) ||
            !backup.ReadPath(paths.renderer, renderer, probe) || renderer.find(kMarkerPrefix) != std::string::npos) {
            message = msg::FromUtf8(msg::kLauncherNoOriginal);
            return false;
        }
        const std::wstring newPath = launcher.asarPath + kNewSuffix;
        RemoveFile(newPath);
        if (!CopyFileAtomic(sibling, newPath, probe) || !SwapIn(newPath, launcher.asarPath, probe)) {
            RemoveFile(newPath);
            message = L"Не удалось записать app.asar. Закройте лаунчер и повторите.";
            return false;
        }
        RemoveFile(newPath);
        message = msg::FromUtf8(msg::kLauncherRestored);
        LogInfo(L"лаунчер восстановлен из app.asar.bak: " + launcher.dir);
        return true;
    }
    const std::wstring originalPath = LauncherOriginalPath(stateDir);
    if (!FileExists(originalPath)) {
        message = msg::FromUtf8(msg::kLauncherNoOriginal);
        return false;
    }
    std::string hash;
    if (!Sha256File(originalPath, hash) || hash != state.originalSha256) {
        message = msg::FromUtf8(msg::kLauncherNoOriginal);
        return false;
    }
    if (FileExists(launcher.asarPath)) {
        std::string current;
        if (Sha256File(launcher.asarPath, current) && current == state.originalSha256) {
            RemoveFile(LauncherStatePath(stateDir));
            RemoveFile(originalPath);
            message = msg::FromUtf8(msg::kLauncherRestoreNone);
            return true;
        }
    }
    const std::wstring newPath = launcher.asarPath + kNewSuffix;
    std::string error;
    RemoveFile(newPath);
    if (!CopyFileAtomic(originalPath, newPath, error)) {
        message = L"Не удалось подготовить оригинал лаунчера.";
        return false;
    }
    if (!SwapIn(newPath, launcher.asarPath, error)) {
        RemoveFile(newPath);
        if (launcherRunning && launcherRunning()) message = msg::FromUtf8(msg::kLauncherRunning);
        else message = L"Не удалось записать app.asar. Закройте лаунчер и повторите.";
        return false;
    }
    RemoveFile(newPath);
    RemoveFile(LauncherStatePath(stateDir));
    RemoveFile(originalPath);
    message = msg::FromUtf8(msg::kLauncherRestored);
    LogInfo(L"лаунчер восстановлен: " + launcher.dir);
    return true;
}

}  // namespace blueward
