#include "battery.h"
#include "offline_web.h"
#include "tray_resources.h"
#include "tray_language.h"
#include <shellapi.h>
#include <thread>
#include <mutex>
#include <string_view>
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
constexpr wchar_t title[] = L"DS5Dongle Battery";
constexpr wchar_t window_class[] = L"DS5DongleBatteryWindow";
constexpr UINT tray_event = WM_APP + 1, status_event = WM_APP + 2;
const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
OsdSettings settings;
HANDLE stop_event;
TrayLanguage language = read_tray_language();
ControllerState device_state = ControllerState::searching;
int device_power = -1;
std::optional<Overlay> last_overlay;
std::mutex status_lock;
NOTIFYICONDATAW icon{sizeof(icon)};

std::pair<std::wstring, std::wstring> status_lines() {
    std::lock_guard<std::mutex> guard(status_lock);
    return {controller_status(language, device_state, device_power),
            last_overlay ? overlay_status(language, *last_overlay) : L""};
}

void monitor(HWND window) {
    Controller controller;
    for (;;) {
        const auto sample = controller.sample();
        const auto text = settings.render(sample);
        const auto overlay = update_overlay(text.empty() ? nullptr : text.c_str());
        {
            std::lock_guard<std::mutex> guard(status_lock);
            if (sample.state != device_state || sample.power != device_power || overlay != last_overlay) {
                device_state = sample.state;
                device_power = sample.power;
                last_overlay = overlay;
                PostMessageW(window, status_event, 0, 0);
            }
        }
        if (WaitForSingleObject(stop_event, 2000) != WAIT_TIMEOUT) break;
    }
    for (int i = 0; i < 20 && update_overlay(nullptr) == Overlay::busy; ++i) Sleep(10);
}

void refresh_tip(DWORD operation) {
    const auto [device, overlay] = status_lines();
    const auto status = overlay.empty() ? device : device + L"\n" + overlay;
    wcsncpy_s(icon.szTip, status.c_str(), _TRUNCATE);
    Shell_NotifyIconW(operation, &icon);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == taskbar_created) { refresh_tip(NIM_ADD); return 0; }
    switch (message) {
    case WM_APP + 3: open_offline_config(window, settings); return 0;
    case WM_CREATE:
        icon.hWnd = window;
        icon.uID = 1;
        icon.uCallbackMessage = tray_event;
        icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        icon.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_DS5));
        refresh_tip(NIM_ADD);
        return 0;
    case tray_language_changed:
        language = read_tray_language();
        refresh_tip(NIM_MODIFY);
        return 0;
    case status_event: refresh_tip(NIM_MODIFY); return 0;
    case tray_event:
        if (lparam == WM_LBUTTONDBLCLK) open_offline_config(window, settings);
        if (lparam == WM_RBUTTONUP || lparam == WM_CONTEXTMENU) {
            HMENU menu = CreatePopupMenu();
            const auto [device, overlay] = status_lines();
            AppendMenuW(menu, MF_GRAYED, 0, device.c_str());
            if (!overlay.empty()) AppendMenuW(menu, MF_GRAYED, 0, overlay.c_str());
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 1, open_settings_label(language));
            AppendMenuW(menu, MF_STRING, 2, quit_label(language));
            POINT point{};
            GetCursorPos(&point);
            SetForegroundWindow(window);
            const auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                                point.x, point.y, 0, window, nullptr);
            DestroyMenu(menu);
            PostMessageW(window, WM_NULL, 0, 0);
            if (choice == 1) open_offline_config(window, settings);
            if (choice == 2) DestroyWindow(window);
        }
        return 0;
    case WM_ENDSESSION:
        if (wparam) DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        SetEvent(stop_event);
        Shell_NotifyIconW(NIM_DELETE, &icon);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR arguments, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE singleton = CreateMutexW(nullptr, FALSE, L"Local\\DS5Dongle.Battery.Tray");
    if (!singleton) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(window_class, title);
        if (existing && std::wstring_view(arguments) != L"--background") {
            DWORD pid = 0;
            GetWindowThreadProcessId(existing, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(existing, WM_APP + 3, 0, 0);
        }
        CloseHandle(singleton);
        return 0;
    }
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = window_proc;
    wc.lpszClassName = window_class;
    if (!RegisterClassW(&wc)) return 1;
    stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event) return 1;
    HWND window = CreateWindowExW(0, window_class, title, WS_OVERLAPPED, 0, 0, 0, 0,
                                  nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    std::thread worker(monitor, window);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    SetEvent(stop_event);
    worker.join();
    stop_offline_config();
    CloseHandle(stop_event);
    CloseHandle(singleton);
    return 0;
}
