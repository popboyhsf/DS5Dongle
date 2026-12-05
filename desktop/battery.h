#pragma once
#include <windows.h>
#include <string>

enum class ControllerState { searching, disconnected, unavailable, event_failed, awaiting_report, invalid_report, connected };
enum class PowerState { discharging, charging, full, voltage_fault, temperature_fault, charging_error, unknown };
PowerState power_state(unsigned char power);

struct Sample {
    std::string osd;
    ControllerState state = ControllerState::searching;
    int power = -1;
};

std::string battery_text(const unsigned char* report, size_t length);
class Controller {
    std::wstring path;
    USHORT input_size = 0;
    bool diagnostics;
    bool discover();
public:
    explicit Controller(bool verbose = false) : diagnostics(verbose) {}
    std::wstring find_path() { return discover() ? path : std::wstring{}; }
    Sample sample();
};

// A null text releases this application's slot.
enum class Overlay { ready, offline, busy, full, incompatible, denied };
Overlay update_overlay(const char* text, const wchar_t* mapping = L"RTSSSharedMemoryV2");
