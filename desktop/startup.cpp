#include "startup.h"
#include <string>

namespace {
constexpr wchar_t run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t value_name[] = L"DS5DongleBattery";

LSTATUS startup_command(std::wstring& command) {
    wchar_t path[MAX_PATH + 1];
    const DWORD count = GetModuleFileNameW(nullptr, path, MAX_PATH + 1);
    if (!count) return GetLastError();
    if (count > MAX_PATH) return ERROR_FILENAME_EXCED_RANGE;
    command = L"\"" + std::wstring(path, count) + L"\" --background";
    return command.size() <= 260 ? ERROR_SUCCESS : ERROR_FILENAME_EXCED_RANGE;
}
}

LSTATUS read_startup_registration(StartupRegistration& state) {
    wchar_t stored[261]{};
    DWORD bytes = sizeof(stored);
    const LSTATUS result = RegGetValueW(HKEY_CURRENT_USER, run_key, value_name,
                                         RRF_RT_REG_SZ, nullptr, stored, &bytes);
    if (result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND) {
        state = StartupRegistration::disabled;
        return ERROR_SUCCESS;
    }
    if (result != ERROR_SUCCESS) return result;
    std::wstring expected;
    state = startup_command(expected) == ERROR_SUCCESS && _wcsicmp(stored, expected.c_str()) == 0
          ? StartupRegistration::enabled : StartupRegistration::other;
    return ERROR_SUCCESS;
}

LSTATUS set_startup_registration(bool enabled) {
    if (!enabled) {
        const LSTATUS result = RegDeleteKeyValueW(HKEY_CURRENT_USER, run_key, value_name);
        return result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND ? ERROR_SUCCESS : result;
    }
    std::wstring command;
    const LSTATUS result = startup_command(command);
    if (result != ERROR_SUCCESS) return result;
    return RegSetKeyValueW(HKEY_CURRENT_USER, run_key, value_name, REG_SZ, command.c_str(),
                           static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
}
