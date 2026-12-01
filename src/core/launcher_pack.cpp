#include "core/launcher_pack.h"

#include <windows.h>

#include <algorithm>

#include "core/json.h"
#include "core/sha256.h"

namespace blueward {
namespace {

bool IsSpaceByte(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string Trim(std::string_view text) {
    std::size_t start = 0, end = text.size();
    while (start < end && IsSpaceByte(text[start])) ++start;
    while (end > start && IsSpaceByte(text[end - 1])) --end;
    return std::string(text.substr(start, end - start));
}

std::vector<BYTE> LoadResource(int id, std::string& error) {
    const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!found) {
        error = "E_PACK_RESOURCE";
        return {};
    }
    const HGLOBAL loaded = LoadResource(nullptr, found);
    void* data = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = SizeofResource(nullptr, found);
    if (!data || size == 0) {
        error = "E_PACK_RESOURCE";
        return {};
    }
    const auto* bytes = static_cast<const BYTE*>(data);
    return std::vector<BYTE>(bytes, bytes + size);
}

}  // namespace

std::string NormalizeNewsKey(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        if (c == 0xE2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80 &&
            static_cast<unsigned char>(text[i + 2]) == 0xA6) {  // U+2026
            out += "...";
            i += 3;
            continue;
        }
        if (c == 0xE3 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80 &&
            static_cast<unsigned char>(text[i + 2]) == 0x80) {  // U+3000 ideographic space
            i += 3;
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

bool ParseLauncherPack(std::string_view json, const std::string& pngNormal, const std::string& pngHover,
                       LauncherPack& out, std::string& error) {
    out = LauncherPack();
    Json root;
    std::string parseError;
    if (!ParseJson(json, root, parseError) || !root.isObject()) {
        error = "E_PACK_JSON";
        return false;
    }
    const Json* schema = root.Find("schema");
    if (!schema || schema->asInt(0) != kLauncherPackSchema) {
        error = "E_PACK_SCHEMA";
        return false;
    }
    const Json* version = root.Find("launcher_version");
    const Json* pack = root.Find("pack");
    const Json* messages = root.Find("messages");
    const Json* ui = root.Find("ui");
    const Json* news = root.Find("news");
    if (!version || !version->isString() || !pack || !pack->isString() || !messages || !messages->isArray() ||
        !ui || !ui->isObject() || !news || !news->isObject()) {
        error = "E_PACK_SCHEMA";
        return false;
    }
    out.launcherVersion = version->asString();
    out.packId = pack->asString();
    for (const Json& item : messages->items()) {
        if (!item.isArray() || item.items().size() != 2 || !item.items()[0].isString() || !item.items()[1].isString() ||
            item.items()[0].asString().empty()) {
            error = "E_PACK_SCHEMA";
            return false;
        }
        out.messages.emplace_back(item.items()[0].asString(), item.items()[1].asString());
    }
    if (out.messages.empty()) {
        error = "E_PACK_SCHEMA";
        return false;
    }
    const Json* official = ui->Find("@ui.button.official-website");
    const Json* start = ui->Find("@ui.button.start");
    if (!official || !official->isString() || !start || !start->isString() || official->asString().empty()) {
        error = "E_PACK_SCHEMA";
        return false;
    }
    out.officialWebsite = official->asString();
    out.startLabel = start->asString();

    for (const char* section : {"labels", "titles"}) {
        const Json* block = news->Find(section);
        if (!block || !block->isObject()) continue;
        for (const auto& member : block->members()) {
            if (!member.second.isString()) {
                error = "E_PACK_SCHEMA";
                return false;
            }
            const std::string key = NormalizeNewsKey(member.first);
            if (key.empty()) continue;
            auto existing = std::find_if(out.news.begin(), out.news.end(), [&](const auto& item) { return item.first == key; });
            if (existing != out.news.end()) existing->second = member.second.asString();
            else out.news.emplace_back(key, member.second.asString());
        }
    }
    if (pngNormal.empty() || pngHover.empty()) {
        error = "E_PACK_ART";
        return false;
    }
    out.pngNormal = pngNormal;
    out.pngHover = pngHover;
    if (!Sha256String(json, out.hash)) {
        error = "E_PACK_HASH";
        return false;
    }
    return true;
}

bool LoadLauncherPack(LauncherPack& out, std::string& error) {
    const std::vector<BYTE> json = LoadResource(kLauncherPackResource, error);
    if (json.empty()) return false;
    const std::vector<BYTE> normal = LoadResource(kLauncherStartResource, error);
    if (normal.empty()) return false;
    const std::vector<BYTE> hover = LoadResource(kLauncherStartHoverResource, error);
    if (hover.empty()) return false;
    return ParseLauncherPack(std::string_view(reinterpret_cast<const char*>(json.data()), json.size()),
                             std::string(reinterpret_cast<const char*>(normal.data()), normal.size()),
                             std::string(reinterpret_cast<const char*>(hover.data()), hover.size()), out, error);
}

}  // namespace blueward
