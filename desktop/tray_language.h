#pragma once
#include "battery.h"
#include <optional>
#include <string_view>

enum class TrayLanguage { zh, en, ru, fr };
inline constexpr UINT tray_language_changed = WM_APP + 4;

std::optional<TrayLanguage> parse_tray_language(std::string_view code);
TrayLanguage read_tray_language();
bool save_tray_language(TrayLanguage language);
const wchar_t* open_settings_label(TrayLanguage language);
const wchar_t* quit_label(TrayLanguage language);
std::wstring controller_status(TrayLanguage language, ControllerState state, int power);
const wchar_t* overlay_status(TrayLanguage language, Overlay result);
