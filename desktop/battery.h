#pragma once
#include <windows.h>
#include <string>

struct Sample {
    std::string osd;
    std::wstring status;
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
