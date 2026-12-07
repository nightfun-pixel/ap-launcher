#pragma once
// Pure page model. BuildMain/BuildSettings read an AppView and return rows and buttons; no window,
// no Direct2D, no COM. The layout below turns that model into rectangles that both the renderer and
// the hit test use, so a click can never disagree with what is drawn.

#include <string>
#include <vector>

#include "core/baseline_state.h"
#include "core/launcher_patch.h"

namespace blueward::ui {

enum class Page { Main, Settings };

enum class Job { None, Checking, Installing, Restoring, Updating, Launcher };

// The action a click started. App keeps the last one so "Повторить" can re-run exactly what
// failed instead of guessing from an error-code substring.
enum class Action { None, Install, Restore, Previous, Recover, Launcher, SelfUpdate, CheckFeed, Play, Repair };

struct AppView {
    Page page = Page::Main;
    bool hasGame = false;
    std::wstring gamePath;
    std::wstring gameVersion;
    std::wstring resourceRevision;
    // False when the game tree carries no delta manifest: the client has never finished downloading
    // resources, so the revision shown is the installed base one.
    bool resourcesDownloaded = true;
    std::wstring requiredRevision;  // patch revision from the feed; empty when no patch exists
    bool feedChecked = false;
    bool feedChecking = false;
    bool patchAvailable = false;
    bool noPatch = false;
    bool installed = false;
    std::wstring installedVersion;
    std::wstring installedAt;
    // The previous translation version is on disk and can be restored; the rollback action is
    // shown only when this is true.
    bool previousAvailable = false;
    bool updateAvailable = false;
    std::wstring latestPatch;
    bool launcherUpdate = false;
    std::wstring latestLauncher;
    bool unfinished = false;
    Job job = Job::None;
    double progress = 0.0;  // 0..1
    std::wstring status;
    // Last successful action line. It survives RefreshState and is shown until the next action, so
    // "Готово: перевод … установлен" is not replaced by the idle line on the same frame.
    std::wstring result;
    std::wstring error;
    std::wstring errorCode;
    std::wstring telegram;
    std::wstring launcherVersion;
    bool video = true;
    bool checkUpdates = true;
    bool canInstall = true;
    LocalState localState = LocalState::NoGame;
    std::wstring gateDetail;
    std::wstring gateCode;
    bool launcherFound = false;
    OfficialLauncherState launcherState = OfficialLauncherState::NotFound;
    bool launcherOwned = false;  // state.json names a patch BLUEWARD applied to this archive
};

struct UiRow {
    std::wstring kind;  // "path", "text", "version", "link", "toggle", "about"
    std::wstring label;
    std::wstring value;
    bool emphasis = false;
};

struct UiButton {
    std::wstring id;
    std::wstring label;
    bool primary = false;
    bool enabled = true;
};

struct UiModel {
    Page page = Page::Main;
    std::wstring title;
    std::wstring subtitle;
    std::wstring badge;
    std::vector<UiRow> rows;
    std::vector<UiButton> buttons;
    bool showProgress = false;
    double progress = 0.0;
    std::wstring percent;
    std::wstring status;
    bool success = false;  // status is a successful action result, not an idle hint
    std::wstring error;
    std::wstring errorCode;
    std::wstring footer;
    std::vector<std::wstring> links;  // labels of secondary links, e.g. Telegram
};

bool IsBusy(Job job);
// Cancellation exists for a feed/check/install job and for the self-update download. Restore and
// the official-launcher patch are not interruptible, so their "Отмена" stays disabled.
bool JobCancellable(Job job);
UiModel BuildMain(const AppView& view);
UiModel BuildSettings(const AppView& view);

// The status line a click shows before the worker reports its first phase.
std::wstring ActionStatus(Action action);
// Fallback for an error that outlived its action (for example a feed check from startup).
Action ActionFromError(const std::wstring& errorCode);

// Esc: close an idle main window, go back from settings, cancel a cancellable job, ignore the rest.
enum class EscapeIntent { Close, Back, Cancel, Ignore };
EscapeIntent EscapeAction(Page page, Job job);

// Window title for the screen reader and the taskbar; carries the current status or the error.
std::wstring WindowTitle(const UiModel& model);

// "42 %" from 0.42; clamped to 0..100.
std::wstring FormatPercent(double progress);

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool Contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct PlacedButton {
    std::wstring id;
    Rect rect;
    bool primary = false;
    bool enabled = true;
};

struct PlacedRow {
    Rect rect;
    std::size_t index = 0;
};

struct Layout {
    Rect header;
    Rect card;
    Rect title;
    Rect progress;
    // Dedicated status/error panel between the rows and the button grid. Its height is reserved
    // before the grid is placed, so a message can never be drawn behind a button.
    Rect message;
    std::vector<PlacedRow> rows;
    std::vector<PlacedButton> buttons;
    std::vector<PlacedButton> headerButtons;  // telegram, settings, minimize, close
    float contentTop = 0;
    float contentBottom = 0;
};

Layout ComputeLayout(const UiModel& model, float width, float height);

}  // namespace blueward::ui
