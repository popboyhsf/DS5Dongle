#include "tray_language.h"
#include <iterator>

namespace {
constexpr char key[] = "Software\\DS5DongleBattery";
constexpr std::string_view codes[] = {"zh", "en", "ru", "fr"};

// Each row is indexed by TrayLanguage. Grouping translations by message keeps
// controller diagnostics, menu labels and overlay text independent of RTSS output.
struct Translation {
    const wchar_t* values[4];
    const wchar_t* operator()(TrayLanguage language) const {
        return values[static_cast<size_t>(language)];
    }
};
constexpr Translation open_settings{
    L"打开本地配置", L"Open local settings", L"Открыть локальные настройки", L"Ouvrir la configuration locale"
};
constexpr Translation quit{
    L"退出", L"Exit", L"Выход", L"Quitter"
};
constexpr Translation searching{
    L"正在查找手柄", L"Looking for a controller", L"Поиск контроллера", L"Recherche d’une manette"
};
constexpr Translation disconnected{
    L"等待 DS5Dongle 手柄连接", L"Waiting for a DS5Dongle controller", L"Ожидание подключения контроллера DS5Dongle", L"En attente d’une manette DS5Dongle"
};
constexpr Translation unavailable{
    L"无法读取手柄（已断开或被独占）", L"Controller disconnected or in exclusive use", L"Контроллер отключён или занят другим приложением", L"Manette déconnectée ou en accès exclusif"
};
constexpr Translation event_failed{
    L"无法建立 HID 读取事件", L"Could not create the HID read event", L"Не удалось создать событие чтения HID", L"Impossible de créer l’événement de lecture HID"
};
constexpr Translation awaiting_report{
    L"等待新的手柄报告", L"Waiting for a new controller report", L"Ожидание нового отчёта контроллера", L"En attente d’un nouveau rapport de la manette"
};
constexpr Translation invalid_report{
    L"等待有效的 USB 手柄报告", L"Waiting for a valid USB controller report", L"Ожидание корректного USB-отчёта контроллера", L"En attente d’un rapport USB valide de la manette"
};
constexpr Translation discharging{
    L"放电中", L"discharging", L"разряжается", L"en décharge"
};
constexpr Translation charging{
    L"充电中", L"charging", L"заряжается", L"en charge"
};
constexpr Translation full{
    L"已充满", L"full", L"полностью заряжен", L"charge complète"
};
constexpr Translation voltage_fault{
    L"电压异常", L"voltage fault", L"ошибка напряжения", L"défaut de tension"
};
constexpr Translation temperature_fault{
    L"温度异常", L"temperature fault", L"ошибка температуры", L"défaut de température"
};
constexpr Translation charging_error{
    L"充电错误", L"charging error", L"ошибка зарядки", L"erreur de charge"
};
constexpr Translation unknown{
    L"电量未知", L"battery unknown", L"уровень заряда неизвестен", L"niveau de batterie inconnu"
};
constexpr Translation ready{
    L"RTSS 已连接", L"RTSS connected", L"RTSS подключён", L"RTSS connecté"
};
constexpr Translation offline{
    L"等待 RTSS 启动", L"Waiting for RTSS to start", L"Ожидание запуска RTSS", L"En attente du démarrage de RTSS"
};
constexpr Translation busy{
    L"RTSS 忙，正在重试", L"RTSS busy, retrying", L"RTSS занят, повторная попытка", L"RTSS occupé, nouvel essai"
};
constexpr Translation slots_full{
    L"RTSS 的 OSD 槽位已满", L"RTSS OSD slots are full", L"Все слоты OSD в RTSS заняты", L"Tous les emplacements OSD de RTSS sont occupés"
};
constexpr Translation incompatible{
    L"RTSS 共享内存格式不兼容", L"Incompatible RTSS shared memory format", L"Несовместимый формат общей памяти RTSS", L"Format de mémoire partagée RTSS incompatible"
};
constexpr Translation denied{
    L"无法访问 RTSS，请检查运行权限", L"Cannot access RTSS. Check permissions.", L"Нет доступа к RTSS. Проверьте права доступа.", L"Accès à RTSS impossible. Vérifiez les autorisations."
};
}

std::optional<TrayLanguage> parse_tray_language(std::string_view code) {
    for (size_t i = 0; i < std::size(codes); ++i)
        if (code == codes[i]) return static_cast<TrayLanguage>(i);
    return std::nullopt;
}

TrayLanguage read_tray_language() {
    char stored[3]{};
    DWORD size = sizeof(stored);
    if (RegGetValueA(HKEY_CURRENT_USER, key, "TrayLanguage", RRF_RT_REG_SZ,
                     nullptr, stored, &size) == ERROR_SUCCESS) {
        if (auto language = parse_tray_language(stored)) return *language;
    }
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_CHINESE: return TrayLanguage::zh;
    case LANG_RUSSIAN: return TrayLanguage::ru;
    case LANG_FRENCH: return TrayLanguage::fr;
    default: return TrayLanguage::en;
    }
}

bool save_tray_language(TrayLanguage language) {
    const auto code = codes[static_cast<size_t>(language)];
    return RegSetKeyValueA(HKEY_CURRENT_USER, key, "TrayLanguage", REG_SZ, code.data(),
                           static_cast<DWORD>(code.size() + 1)) == ERROR_SUCCESS;
}

const wchar_t* open_settings_label(TrayLanguage language) { return open_settings(language); }
const wchar_t* quit_label(TrayLanguage language) { return quit(language); }

std::wstring controller_status(TrayLanguage lang, ControllerState state, int power) {
    switch (state) {
    case ControllerState::searching: return searching(lang);
    case ControllerState::disconnected: return disconnected(lang);
    case ControllerState::unavailable: return unavailable(lang);
    case ControllerState::event_failed: return event_failed(lang);
    case ControllerState::awaiting_report: return awaiting_report(lang);
    case ControllerState::invalid_report: return invalid_report(lang);
    case ControllerState::connected: break;
    }

    const Translation* charge = nullptr;
    unsigned percent = (power & 15) * 10;
    switch (power_state(static_cast<unsigned char>(power))) {
    case PowerState::discharging: charge = &discharging; break;
    case PowerState::charging: charge = &charging; break;
    case PowerState::full: charge = &full; percent = 100; break;
    case PowerState::voltage_fault: return std::wstring(L"DualSense · ") + voltage_fault(lang);
    case PowerState::temperature_fault: return std::wstring(L"DualSense · ") + temperature_fault(lang);
    case PowerState::charging_error: return std::wstring(L"DualSense · ") + charging_error(lang);
    default: return std::wstring(L"DualSense · ") + unknown(lang);
    }
    return L"DualSense " + std::to_wstring(percent) + L"% (" + (*charge)(lang) + L")";
}

const wchar_t* overlay_status(TrayLanguage lang, Overlay result) {
    switch (result) {
    case Overlay::ready: return ready(lang);
    case Overlay::offline: return offline(lang);
    case Overlay::busy: return busy(lang);
    case Overlay::full: return slots_full(lang);
    case Overlay::incompatible: return incompatible(lang);
    default: return denied(lang);
    }
}
