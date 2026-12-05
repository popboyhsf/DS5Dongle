#pragma once
#include "battery.h"
#include <array>
#include <stdexcept>
#include <vector>

using Bytes = std::vector<BYTE>;
enum class Area : BYTE { general = 0xf7, remaps = 0xfa, shortcuts = 0xfb };
size_t area_size(Area area);
Bytes default_settings(Area area);

class ConfigError : public std::runtime_error {
public:
    const std::wstring message;
    explicit ConfigError(std::wstring text) : std::runtime_error("DS5 configuration"), message(std::move(text)) {}
};

// A configuration window keeps one handle so unplugging it cannot redirect a save.
class ConfigDevice {
    HANDLE handle = INVALID_HANDLE_VALUE;
    USHORT feature_size = 0;
    virtual void send(BYTE id, const Bytes& body);
public:
    virtual ~ConfigDevice() { close(); }
    ConfigDevice() = default;
    ConfigDevice(const ConfigDevice&) = delete;
    ConfigDevice& operator=(const ConfigDevice&) = delete;
    std::wstring connect();
    void close();
    bool connected() const { return handle != INVALID_HANDLE_VALUE; }
    virtual Bytes read(BYTE id, size_t length);
    void command(BYTE code);
    void update(Area area, const Bytes& baseline, const Bytes& draft);
    DWORD pressed();
};
