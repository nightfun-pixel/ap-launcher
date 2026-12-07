#include "ui/pages.h"

#include <algorithm>
#include <cmath>

#include "core/messages.h"
#include "core/version.h"
#include "ui/theme.h"

namespace blueward::ui {

bool IsBusy(Job job) { return job != Job::None; }

bool JobCancellable(Job job) {
    switch (job) {
        case Job::Checking:
        case Job::Installing:
        case Job::Updating:
            return true;
        default:
            return false;
    }
}

std::wstring ActionStatus(Action action) {
    switch (action) {
        case Action::Install: return msg::FromUtf8(msg::kPreflight);
        case Action::Restore: return msg::FromUtf8(msg::kRestoring);
        case Action::Previous: return msg::FromUtf8(msg::kRestoringPrevious);
        case Action::Recover: return msg::FromUtf8(msg::kRollingBack);
        case Action::Launcher: return msg::FromUtf8(msg::kLauncherPatching);
        case Action::SelfUpdate: return msg::FromUtf8(msg::kSelfChecking);
        case Action::CheckFeed: return msg::FromUtf8(msg::kChecking);
        case Action::Repair: return msg::FromUtf8(msg::kRepairing);
        case Action::Play: return L"Запускаю игру…";
        case Action::None: break;
    }
    return {};
}

Action ActionFromError(const std::wstring& errorCode) {
    const auto has = [&](const wchar_t* needle) { return errorCode.find(needle) != std::wstring::npos; };
    if (has(L"LAUNCHER")) return Action::Launcher;
    if (has(L"PREVIOUS")) return Action::Previous;
    if (has(L"SELFUPDATE")) return Action::SelfUpdate;
    if (has(L"REPAIR")) return Action::Repair;
    if (has(L"RESTORE")) return Action::Restore;
    if (has(L"ROLLBACK")) return Action::Recover;
    if (has(L"FEED")) return Action::CheckFeed;
    return Action::Install;
}

EscapeIntent EscapeAction(Page page, Job job) {
    if (IsBusy(job)) return JobCancellable(job) ? EscapeIntent::Cancel : EscapeIntent::Ignore;
    return page == Page::Settings ? EscapeIntent::Back : EscapeIntent::Close;
}

std::wstring WindowTitle(const UiModel& model) {
    if (!model.error.empty()) {
        std::wstring text = L"BLUEWARD — ошибка: " + model.error;
        if (text.size() > 160) text = text.substr(0, 159) + L"…";
        return text;
    }
    if (!model.status.empty()) return L"BLUEWARD — " + model.status;
    return L"BLUEWARD";
}

std::wstring FormatPercent(double progress) {
    if (!(progress > 0.0)) return L"0 %";
    const double clamped = std::min(1.0, progress);
    const int percent = static_cast<int>(std::lround(clamped * 100.0));
    return std::to_wstring(percent) + L" %";
}

UiModel BuildMain(const AppView& view) {
    UiModel model;
    model.page = Page::Main;
    model.title = L"Перевод Azur Promilia";
    model.subtitle = L"Японский клиент";
    if (!view.gameVersion.empty() || !view.resourceRevision.empty()) {
        model.subtitle = L"Клиент " + (view.gameVersion.empty() ? std::wstring(msg::FromUtf8(msg::kUnknown)) : view.gameVersion) +
                         L" · Ресурсы " + (view.resourceRevision.empty() ? std::wstring(msg::FromUtf8(msg::kUnknown)) : view.resourceRevision);
    }
    model.badge = view.installed ? msg::FromUtf8(msg::kIdleInstalled) : (view.hasGame ? msg::FromUtf8(msg::kIdleReady) : msg::FromUtf8(msg::kIdleNoGame));

    const std::wstring revisionLabel =
        view.resourceRevision.empty() ? std::wstring(msg::FromUtf8(msg::kUnknown)) : view.resourceRevision;
    model.rows.push_back({L"path", L"Папка игры", view.hasGame ? view.gamePath : L"Не выбрана", true});
    if (view.hasGame) {
        const std::wstring check = view.noPatch ? msg::NoPatchRow(view.resourceRevision, !view.resourcesDownloaded) : L"ресурс " + revisionLabel;
        model.rows.push_back({L"text", L"Проверка", check, view.noPatch || view.localState == LocalState::NeedsGameUpdate});
    }
    model.rows.push_back({L"text", L"Перевод",
                          view.installed ? L"Установлен перевод " + view.installedVersion +
                                               (view.installedAt.empty() ? std::wstring() : L" · " + view.installedAt)
                                         : L"Перевод не установлен",
                          view.installed});
    {
        std::wstring value = L"не найден";
        switch (view.launcherState) {
            case OfficialLauncherState::Original: value = L"японский"; break;
            case OfficialLauncherState::Patched: value = L"русский перевод"; break;
            case OfficialLauncherState::Modified: value = L"изменён другим инструментом"; break;
            case OfficialLauncherState::NotFound: break;
        }
        model.rows.push_back({L"text", L"Лаунчер Yostar", value, view.launcherState == OfficialLauncherState::Patched});
    }
    if (view.updateAvailable && !view.latestPatch.empty())
        model.rows.push_back({L"text", L"Обновление", L"доступно " + view.latestPatch, true});

    const bool busy = IsBusy(view.job);
    const bool gateReady = view.hasGame && view.canInstall && !busy;
    // The error card carries "Повторить", which re-runs the failed action; an extra rollback button
    // would push the message and the grid past the card at the default window size.
    const bool offerPrevious = view.installed && view.previousAvailable && view.error.empty();
    if (view.unfinished && !busy) {
        model.buttons.push_back({L"recover", L"Завершить откат", true, true});
    } else if (busy) {
        model.buttons.push_back({L"cancel", L"Отмена", true, JobCancellable(view.job)});
    } else {
        if (view.installed) {
            model.buttons.push_back({L"play", L"Играть", true, view.hasGame && !busy});
        }
        if (view.installed && !view.updateAvailable) {
            model.buttons.push_back({L"restore", L"Вернуть оригинал", false, !busy});
            if (offerPrevious) model.buttons.push_back({L"previous", L"Вернуть предыдущую версию", false, !busy});
            model.buttons.push_back({L"install", L"Переустановить перевод", false, gateReady});
        } else {
            const std::wstring installAction = view.updateAvailable ? L"Обновить перевод"
                : view.installed ? L"Переустановить перевод" : L"Установить перевод";
            model.buttons.push_back({L"install", installAction, true, gateReady});
            model.buttons.push_back({L"restore", L"Вернуть оригинал", false, view.installed && !busy});
            if (offerPrevious) model.buttons.push_back({L"previous", L"Вернуть предыдущую версию", false, !busy});
        }
        if (view.launcherUpdate) model.buttons.push_back({L"update", L"Обновить BLUEWARD", false, true});
        if (view.launcherFound)
            model.buttons.push_back({L"launcher", view.launcherOwned ? L"Вернуть лаунчер" : L"Перевести лаунчер",
                                     false, !busy});
        if (!view.error.empty()) {
            if (view.errorCode == L"E_VERSION_BEFORE_REPAIRABLE")
                model.buttons.push_back({L"repair", L"Скачать оригинал", false, true});
            model.buttons.push_back({L"copy", L"Скопировать ошибку", false, true});
            model.buttons.push_back({L"details", L"Показать полностью", false, true});
            model.buttons.push_back({L"retry", L"Повторить", false, true});
        }
    }

    model.showProgress = busy && (view.job == Job::Checking || view.job == Job::Installing || view.job == Job::Updating);
    model.progress = std::clamp(view.progress, 0.0, 1.0);
    model.percent = FormatPercent(view.progress);
    if (busy || !view.error.empty()) {
        model.status = view.status;
    } else if (view.feedChecking && view.hasGame) {
        model.status = L"Проверка: ресурс " + revisionLabel;
    } else if (view.noPatch && view.hasGame) {
        model.status = msg::NoPatch(view.resourceRevision, !view.resourcesDownloaded);
    } else if (!view.result.empty()) {
        model.status = view.result;
        model.success = true;
    } else {
        switch (view.localState) {
            case LocalState::NoGame: model.status = msg::FromUtf8(msg::kIdleNoGame); break;
            case LocalState::NeedsGameUpdate: model.status = msg::FromUtf8(msg::kNeedsGameUpdate); break;
            case LocalState::Ready: model.status = msg::FromUtf8(msg::kIdleReady); break;
            case LocalState::Installed: model.status = msg::FromUtf8(msg::kIdleInstalled); break;
        }
    }
    model.error = view.error;
    model.errorCode = view.errorCode;
    if (!view.telegram.empty()) model.links.push_back(L"Telegram");
    return model;
}

UiModel BuildSettings(const AppView& view) {
    UiModel model;
    model.page = Page::Settings;
    model.title = L"Настройки";
    model.subtitle = L"BLUEWARD " + (view.launcherVersion.empty() ? std::wstring(kBluewardVersionW) : view.launcherVersion);
    model.badge = view.installed ? msg::FromUtf8(msg::kIdleInstalled) : msg::FromUtf8(msg::kIdleNoGame);
    model.rows.push_back({L"path", L"Папка игры", view.hasGame ? view.gamePath : L"Не выбрана", true});
    model.rows.push_back({L"toggle", L"Видео", view.video ? L"Видео включено" : L"Видео выключено", false});
    model.rows.push_back({L"toggle", L"Обновления", view.checkUpdates ? L"Проверять при запуске" : L"Не проверять", false});
    model.rows.push_back({L"link", L"Telegram", view.telegram.empty() ? L"не задан" : view.telegram, !view.telegram.empty()});
    model.rows.push_back({L"about", L"Версия",
                          model.subtitle + (view.launcherUpdate ? L" · доступно " + view.latestLauncher : L" · последняя версия"),
                          view.launcherUpdate});
    model.footer = msg::FromUtf8(msg::kAbout);

    const bool busy = IsBusy(view.job);
    model.buttons.push_back({L"back", L"Назад", true, !busy});
    model.buttons.push_back({L"pick", L"Выбрать папку", false, !busy});
    model.buttons.push_back({L"opengame", L"Открыть папку игры", false, view.hasGame && !busy});
    model.buttons.push_back({L"toggle", view.video ? L"Выключить видео" : L"Включить видео", false, !busy});
    model.buttons.push_back({L"toggles", view.checkUpdates ? L"Не проверять обновления" : L"Проверять обновления", false, !busy});
    model.buttons.push_back({L"openlog", L"Открыть журнал", false, true});
    if (view.launcherUpdate) model.buttons.push_back({L"update", L"Обновить BLUEWARD", false, !busy});
    if (!view.telegram.empty()) model.buttons.push_back({L"telegram", L"Открыть Telegram", false, true});
    model.status = view.status;
    model.error = view.error;
    model.errorCode = view.errorCode;
    return model;
}

Layout ComputeLayout(const UiModel& model, float width, float height) {
    Layout layout;
    layout.header = {0, 0, std::max(320.0f, width), theme::kHeaderHeight};
    // Compact metrics stay in use up to 820 DIP because the non-compact rows and buttons need the
    // taller card. The minimum window is 760x660, so the 150 % DPI minimum (1140x990 physical)
    // still resolves to the same 760x660 DIP layout.
    const bool compact = width < 1000.0f || height < 820.0f;
    const float margin = compact ? 24.0f : 48.0f;
    float cardWidth = std::min(theme::kCardWidth, width - margin * 2);
    if (cardWidth < 260.0f) cardWidth = std::max(260.0f, width - 24.0f);
    float cardX = width - cardWidth - margin;
    if (cardX < margin) cardX = margin;
    const float cardY = compact ? 72.0f : 88.0f;
    float cardHeight = std::min(height - cardY - (compact ? 16.0f : 32.0f), compact ? 580.0f : 660.0f);
    if (cardHeight < 300.0f) cardHeight = std::max(240.0f, height - cardY - 12.0f);
    layout.card = {cardX, cardY, cardWidth, cardHeight};
    layout.title = {cardX + 28, cardY + 16, cardWidth - 56, compact ? 42.0f : 50.0f};

    const float contentTop = cardY + (compact ? 72.0f : 84.0f);
    float y = contentTop;
    const float rowHeight = compact ? 34.0f : 42.0f;
    for (std::size_t i = 0; i < model.rows.size(); ++i) {
        layout.rows.push_back({{cardX + 28, y, cardWidth - 56, rowHeight}, i});
        y += rowHeight;
    }
    layout.contentTop = contentTop;
    layout.contentBottom = y;

    const float buttonHeight = compact ? 38.0f : 44.0f;
    const float buttonGap = compact ? 6.0f : 8.0f;
    const float bottomPad = compact ? (model.footer.empty() ? 14.0f : 30.0f) : (model.footer.empty() ? 20.0f : 34.0f);
    // On the main page the primary action keeps its own full-width row, whatever the number of
    // secondary actions: "Установить / Обновить перевод" does not fit a half column of the 480 px
    // card, and a clipped primary button hides the only action that moves the user forward.
    const bool primaryOnTop = model.page == Page::Main && model.buttons.size() > 2 && model.buttons[0].primary;
    if ((!model.error.empty() || primaryOnTop) && model.buttons.size() > 2) {
        const float columnWidth = (cardWidth - 56 - buttonGap) / 2.0f;
        const std::size_t rest = model.buttons.size() - 1;
        const std::size_t rows = (rest + 1) / 2;
        const float gridHeight =
            buttonHeight + buttonGap + static_cast<float>(rows) * buttonHeight + static_cast<float>(rows - 1) * buttonGap;
        const float top = cardY + cardHeight - bottomPad - gridHeight;
        layout.buttons.resize(model.buttons.size());
        for (std::size_t i = 0; i < model.buttons.size(); ++i) {
            PlacedButton placed;
            placed.id = model.buttons[i].id;
            placed.primary = model.buttons[i].primary;
            placed.enabled = model.buttons[i].enabled;
            if (i == 0) {
                placed.rect = {cardX + 28, top, cardWidth - 56, buttonHeight};
            } else {
                const std::size_t row = (i - 1) / 2, column = (i - 1) % 2;
                placed.rect = {cardX + 28 + static_cast<float>(column) * (columnWidth + buttonGap),
                               top + buttonHeight + buttonGap + static_cast<float>(row) * (buttonHeight + buttonGap), columnWidth,
                               buttonHeight};
            }
            layout.buttons[i] = placed;
        }
    } else if (model.buttons.size() > 2) {
        // Two columns, so a settings page does not need a tall stack of buttons.
        const float columnWidth = (cardWidth - 56 - buttonGap) / 2.0f;
        const std::size_t rows = (model.buttons.size() + 1) / 2;
        const float gridHeight = static_cast<float>(rows) * buttonHeight + static_cast<float>(rows - 1) * buttonGap;
        const float top = cardY + cardHeight - bottomPad - gridHeight;
        layout.buttons.resize(model.buttons.size());
        for (std::size_t i = 0; i < model.buttons.size(); ++i) {
            const std::size_t row = i / 2, column = i % 2;
            PlacedButton placed;
            placed.id = model.buttons[i].id;
            placed.primary = model.buttons[i].primary;
            placed.enabled = model.buttons[i].enabled;
            placed.rect = {cardX + 28 + static_cast<float>(column) * (columnWidth + buttonGap),
                           top + static_cast<float>(row) * (buttonHeight + buttonGap), columnWidth, buttonHeight};
            layout.buttons[i] = placed;
        }
    } else {
        float by = cardY + cardHeight - bottomPad;
        layout.buttons.resize(model.buttons.size());
        for (int index = static_cast<int>(model.buttons.size()) - 1; index >= 0; --index) {
            by -= buttonHeight;
            PlacedButton placed;
            placed.id = model.buttons[static_cast<std::size_t>(index)].id;
            placed.primary = model.buttons[static_cast<std::size_t>(index)].primary;
            placed.enabled = model.buttons[static_cast<std::size_t>(index)].enabled;
            placed.rect = {cardX + 28, by, cardWidth - 56, buttonHeight};
            layout.buttons[static_cast<std::size_t>(index)] = placed;
            by -= buttonGap;
        }
    }

    // Reserve the message panel first: the grid is anchored to the card bottom, the rows come from
    // the top, and the space between them belongs to status/error. This is what stops a long error
    // from being painted behind the buttons at the minimum window size.
    float buttonTop = cardY + cardHeight - bottomPad;
    for (const PlacedButton& button : layout.buttons) buttonTop = std::min(buttonTop, button.rect.y);
    const float messageTop = layout.contentBottom + (compact ? 6.0f : 8.0f);
    const float messageBottom = buttonTop - (compact ? 10.0f : 12.0f);
    layout.message = {cardX + 28, messageTop, cardWidth - 56, std::max(0.0f, messageBottom - messageTop)};
    if (model.showProgress && layout.message.h >= 24.0f) {
        layout.progress = {layout.message.x + 10, layout.message.y + layout.message.h - 10, layout.message.w - 20, 6.0f};
    }

    // Header controls: close and minimize at the far right, then Settings, then Telegram.
    float headerX = width - 40.0f;
    layout.headerButtons.push_back({L"close", {headerX, 12.0f, 26.0f, 28.0f}, false, true});
    headerX -= 34.0f;
    layout.headerButtons.push_back({L"minimize", {headerX, 12.0f, 26.0f, 28.0f}, false, true});
    headerX -= 6.0f;
    headerX -= 92.0f;
    layout.headerButtons.push_back({L"settings", {headerX, 12.0f, 88.0f, 28.0f}, false, true});
    if (!model.links.empty()) {
        headerX -= 6.0f;
        headerX -= 80.0f;
        layout.headerButtons.push_back({L"telegram", {headerX, 12.0f, 76.0f, 28.0f}, false, true});
    }
    return layout;
}

}  // namespace blueward::ui
