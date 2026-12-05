#include "config_browser.h"
#include <shellapi.h>
#include <propsys.h>
#include <propkey.h>
#include <wrl/client.h>
#include <string_view>

namespace {
// All launch requests and timer callbacks run on the tray's UI thread.
constexpr UINT_PTR launch_timer = 1;
ULONGLONG pending_since = 0;

BOOL CALLBACK match_config_window(HWND window, LPARAM result) {
    wchar_t class_name[64]{};
    if (!IsWindowVisible(window) || !GetClassNameW(window, class_name, 64) ||
        std::wstring_view(class_name) != L"Chrome_WidgetWin_1") return TRUE;

    Microsoft::WRL::ComPtr<IPropertyStore> properties;
    if (FAILED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&properties)))) return TRUE;
    PROPVARIANT value{};
    bool found = false;
    if (SUCCEEDED(properties->GetValue(PKEY_AppUserModel_ID, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal) {
        // Chromium derives the app-window ID from host and path, independent of
        // the document title. Some browser profiles append a dot and profile ID.
        const std::wstring_view id(value.pwszVal);
        constexpr std::wstring_view host = L".127.0.0.1_/";
        const auto pos = id.find(host);
        if (pos != id.npos) {
            const auto path = id.substr(pos + host.size());
            constexpr std::wstring_view name = L"ds5dongle-config/";
            found = path.substr(0, name.size()) == name &&
                    (path.size() == name.size() || path[name.size()] == L'.');
            // Adopt an app window left open by desktop v1.0.0 on upgrade.
            if (!found && (path.empty() || path.front() == L'.')) {
                wchar_t title[64]{};
                GetWindowTextW(window, title, 64);
                found = std::wstring_view(title) == L"DS5 Bridge Config";
            }
        }
    }
    PropVariantClear(&value);
    if (!found) return TRUE;
    *reinterpret_cast<HWND*>(result) = window;
    return FALSE;
}

HWND config_window() {
    HWND window = nullptr;
    EnumWindows(match_config_window, reinterpret_cast<LPARAM>(&window));
    return window;
}

void activate(HWND window) {
    if (IsHungAppWindow(window)) return;
    if (IsIconic(window)) ShowWindow(window, SW_RESTORE);
    if (GetForegroundWindow() == window) return;

    // Explorer can still own the foreground input queue after a tray click.
    const HWND foreground = GetForegroundWindow();
    if (!foreground || IsHungAppWindow(foreground) || IsHungAppWindow(window)) return;
    const DWORD current = GetCurrentThreadId();
    const DWORD active = GetWindowThreadProcessId(foreground, nullptr);
    if (active && active != current && AttachThreadInput(current, active, TRUE)) {
        BringWindowToTop(window);
        SetForegroundWindow(window);
        AttachThreadInput(current, active, FALSE);
    } else {
        SetForegroundWindow(window);
    }
}

void finish_launch(HWND owner) {
    KillTimer(owner, launch_timer);
    pending_since = 0;
}

void CALLBACK observe_launch(HWND owner, UINT, UINT_PTR, DWORD) {
    // ShellExecute may hand the request to an existing browser process. Its
    // launcher PID is therefore not the owner of the actual app window.
    if (config_window() || GetTickCount64() - pending_since >= 60000)
        finish_launch(owner);
}
}

void show_config_browser(HWND owner, const std::wstring& authority) {
    if (HWND existing = config_window()) {
        finish_launch(owner);
        activate(existing);
        return;
    }
    if (pending_since && GetTickCount64() - pending_since < 60000) return;
    pending_since = GetTickCount64();
    const std::string_view path(config_window_path);
    const auto args = L"--app=http://" + authority + std::wstring(path.begin(), path.end());
    for (auto exe : {L"chrome.exe", L"msedge.exe"}) {
        SHELLEXECUTEINFOW launch{sizeof(launch)};
        launch.fMask = SEE_MASK_FLAG_NO_UI;
        launch.hwnd = owner;
        launch.lpFile = exe;
        launch.lpParameters = args.c_str();
        launch.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&launch)) {
            SetTimer(owner, launch_timer, 100, observe_launch);
            return;
        }
    }
    finish_launch(owner);
    MessageBoxW(owner, L"请使用 Chrome 或 Edge 打开 http://127.0.0.1:38508/。",
                L"DS5 Bridge Config", MB_ICONINFORMATION);
}
