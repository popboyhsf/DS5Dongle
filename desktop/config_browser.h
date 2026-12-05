#pragma once
#include <windows.h>
#include <string>

inline constexpr char config_window_path[] = "/ds5dongle-config/";
void show_config_browser(HWND owner, const std::wstring& authority);
