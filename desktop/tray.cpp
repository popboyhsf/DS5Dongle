#include "battery.h"
#include "offline_web.h"
#include "web_cache.h"
#include <shellapi.h>
#include <thread>
#include <mutex>
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
constexpr wchar_t title[] = L"DS5Dongle Battery";
constexpr wchar_t window_class[] = L"DS5DongleBatteryWindow";
constexpr UINT tray_event = WM_APP + 1, status_event = WM_APP + 2;
const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
OsdSettings settings;
HANDLE stop_event;
std::wstring status = L"正在查找手柄";
std::mutex status_lock;
bool has_web_icon = false;
NOTIFYICONDATAW icon{sizeof(icon)};

std::wstring overlay_status(Overlay result) {
    switch (result) {
    case Overlay::ready: return L"RTSS 已连接";
    case Overlay::offline: return L"等待 RTSS 启动";
    case Overlay::busy: return L"RTSS 忙，正在重试";
    case Overlay::full: return L"RTSS 的 OSD 槽位已满";
    case Overlay::incompatible: return L"RTSS 共享内存格式不兼容";
    default: return L"无法访问 RTSS，请检查运行权限";
    }
}

void monitor(HWND window) {
    Controller controller;
    for (;;) {
        const auto sample = controller.sample();
        const auto text = settings.render(sample);
        const auto overlay = update_overlay(text.empty() ? nullptr : text.c_str());
        const auto next = sample.status + L"\n" + overlay_status(overlay);
        {
            std::lock_guard<std::mutex> guard(status_lock);
            if (status != next) {
                status = next;
                PostMessageW(window, status_event, 0, 0);
            }
        }
        if (WaitForSingleObject(stop_event, 2000) != WAIT_TIMEOUT) break;
    }
    for (int i = 0; i < 20 && update_overlay(nullptr) == Overlay::busy; ++i) Sleep(10);
}

void refresh_tip(DWORD operation) {
    std::lock_guard<std::mutex> guard(status_lock);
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
        icon.hIcon = cached_web_icon();
        if (!icon.hIcon) icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        else has_web_icon = true;
        refresh_tip(NIM_ADD);
        return 0;
    case WM_APP + 4:
        if (!has_web_icon) {
            if (auto image = cached_web_icon()) {
                icon.hIcon = image;
                has_web_icon = true;
                refresh_tip(NIM_MODIFY);
            }
        }
        return 0;
    case status_event: refresh_tip(NIM_MODIFY); return 0;
    case tray_event:
        if (lparam == WM_LBUTTONDBLCLK) open_offline_config(window, settings);
        if (lparam == WM_RBUTTONUP || lparam == WM_CONTEXTMENU) {
            HMENU menu = CreatePopupMenu();
            {
                std::lock_guard<std::mutex> guard(status_lock);
                const auto split = status.find(L'\n');
                AppendMenuW(menu, MF_GRAYED, 0, status.substr(0, split).c_str());
                if (split != std::wstring::npos)
                    AppendMenuW(menu, MF_GRAYED, 0, status.substr(split + 1).c_str());
            }
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 1, L"打开本地配置");
            AppendMenuW(menu, MF_STRING, 2, L"退出");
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
        if (has_web_icon) DestroyIcon(icon.hIcon);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE singleton = CreateMutexW(nullptr, FALSE, L"Local\\DS5Dongle.Battery.Tray");
    if (!singleton) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(window_class, title);
        if (existing) {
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
