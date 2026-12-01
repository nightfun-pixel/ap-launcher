#pragma once
// The translation pack embedded in BLUEWARD for the official Electron launcher. It is generated
// from launcher-ru/ru.json, launcher-ru/news.json and the two redrawn start-button images, so the
// Node patcher and the launcher button always apply the same text.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace blueward {

inline constexpr int kLauncherPackSchema = 1;
inline constexpr int kLauncherPackResource = 110;
inline constexpr int kLauncherStartResource = 111;
inline constexpr int kLauncherStartHoverResource = 112;

struct LauncherPack {
    std::string launcherVersion;  // launcher build the Japanese originals were taken from
    std::string packId;
    std::vector<std::pair<std::string, std::string>> messages;  // {Japanese, Russian} in bundle order
    std::string officialWebsite;
    std::string startLabel;
    std::vector<std::pair<std::string, std::string>> news;  // {normalised key, Russian}
    std::string pngNormal;
    std::string pngHover;
    std::string hash;  // SHA-256 of the pack JSON, used in the marker comment
};

bool ParseLauncherPack(std::string_view json, const std::string& pngNormal, const std::string& pngHover,
                       LauncherPack& out, std::string& error);
// Reads RCDATA 102/103/104 from the running executable.
bool LoadLauncherPack(LauncherPack& out, std::string& error);

// Whitespace removed and '…' folded to '...', so a server headline matches whatever spacing it
// carries.
std::string NormalizeNewsKey(std::string_view text);

}  // namespace blueward
