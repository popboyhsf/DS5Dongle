#pragma once
#include "battery.h"
#include <mutex>

// UI strings and the registry use UTF-16. RTSS consumes the Windows ANSI code page.
std::wstring format_osd(const Sample& sample, const std::wstring& pattern);
class OsdSettings {
    mutable std::mutex lock;
    std::wstring pattern;
public:
    OsdSettings();
    std::wstring get() const;
    bool save(const std::wstring& text);
    std::string render(const Sample& sample) const;
};
std::wstring from_utf8(const std::string& text);
std::string to_utf8(const std::wstring& text);
