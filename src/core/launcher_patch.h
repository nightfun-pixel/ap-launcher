#pragma once
// The "Перевести лаунчер" button: find the official Electron launcher, rewrite the Japanese
// message bundle inside resources\app.asar, and keep a verified original so the action can be
// undone. The game is never touched.

#include <cstdint>
#include <functional>
#include <string>

#include "core/launcher_pack.h"

namespace blueward {

enum class OfficialLauncherState { NotFound, Original, Patched, Modified };

struct OfficialLauncher {
    std::wstring dir;
    std::wstring asarPath;
};

// A launcher installed beside the game or under the usual Yostar folders on a fixed drive.
bool FindOfficialLauncher(const std::wstring& gameDir, OfficialLauncher& out);

OfficialLauncherState ReadOfficialLauncherState(const std::wstring& stateDir, const OfficialLauncher& launcher);
// True when state.json exists and describes a patch BLUEWARD applied, so "Вернуть лаунчер" is the
// right action. A translation made by the Node patcher has no such record: the button re-applies
// the pack instead, adopting app.asar.bak as the original.
bool LauncherStatePresent(const std::wstring& stateDir);

struct LauncherPatchReport {
    std::string code;
    std::string pack;
    bool changed = false;
    bool newsPatched = false;
    int messages = 0;
};

// Applies the pack. `launcherRunning` is probed before the first write and before the swap.
bool ApplyOfficialLauncherPatch(const OfficialLauncher& launcher, const std::wstring& stateDir, const LauncherPack& pack,
                                const std::function<bool()>& launcherRunning, LauncherPatchReport& report,
                                std::wstring& message);

bool RestoreOfficialLauncher(const OfficialLauncher& launcher, const std::wstring& stateDir,
                             const std::function<bool()>& launcherRunning, std::wstring& message);

}  // namespace blueward
