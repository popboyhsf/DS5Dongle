#include "battery.h"
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <shlwapi.h>
#include <cstdio>
#include <cwchar>
#include <vector>

PowerState power_state(unsigned char power) {
    switch (power >> 4) {
    case 0: return (power & 15) <= 10 ? PowerState::discharging : PowerState::unknown;
    case 1: return (power & 15) <= 10 ? PowerState::charging : PowerState::unknown;
    case 2: return PowerState::full;
    case 10: return PowerState::voltage_fault;
    case 11: return PowerState::temperature_fault;
    case 15: return PowerState::charging_error;
    default: return PowerState::unknown;
    }
}

std::string battery_text(const unsigned char* report, size_t length) {
    // USBGetStateData::PowerPercent is at body byte 52, after report ID 0x01.
    if (length < 64 || report[0] != 1) return {};
    const auto level = report[53] & 15;
    switch (power_state(report[53])) {
    case PowerState::full: return "DualSense 100% (full)";
    case PowerState::voltage_fault: return "DualSense: voltage fault";
    case PowerState::temperature_fault: return "DualSense: temperature fault";
    case PowerState::charging_error: return "DualSense: charging error";
    case PowerState::charging: return "DualSense " + std::to_string(level * 10) + "% (charging)";
    case PowerState::discharging: return "DualSense " + std::to_string(level * 10) + "%";
    default: return "DualSense: battery unknown";
    }
}

namespace {
struct Device {
    HANDLE h;
    explicit Device(const wchar_t* path, DWORD access) :
        h(CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                      OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr)) {}
    ~Device() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};

USHORT dongle_input_size(const wchar_t* path, bool verbose) {
    Device device(path, 0);
    HIDD_ATTRIBUTES id{sizeof(id)};
    if (device.h == INVALID_HANDLE_VALUE || !HidD_GetAttributes(device.h, &id) ||
        id.VendorID != 0x054c || (id.ProductID != 0x0ce6 && id.ProductID != 0x0df2))
        return 0;
    PHIDP_PREPARSED_DATA desc = nullptr;
    if (!HidD_GetPreparsedData(device.h, &desc)) return 0;
    HIDP_CAPS caps{};
    USHORT result = 0;
    if (HidP_GetCaps(desc, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == 1 &&
        caps.Usage == 5 && caps.InputReportByteLength == 64 && caps.FeatureReportByteLength) {
        // The v0.8 web configurator reads feature report 0xF8 for the firmware string.
        std::vector<unsigned char> feature(caps.FeatureReportByteLength, 0);
        feature[0] = 0xf8;
        if (HidD_GetFeature(device.h, feature.data(), caps.FeatureReportByteLength)) {
            size_t end = 1;
            while (end < feature.size() && feature[end] >= 0x20 && feature[end] <= 0x7e) ++end;
            if (end > 1 && (end == feature.size() || feature[end] == 0))
                result = caps.InputReportByteLength;
            if (verbose && result)
                std::printf("Firmware report 0xF8: %.*s\n", static_cast<int>(end - 1), feature.data() + 1);
        } else if (verbose) std::printf("Firmware report 0xF8 read error: %lu\n", GetLastError());
    }
    if (verbose) std::printf("VID=%04X PID=%04X usage=%04X:%04X input=%u config=%s\n",
                             id.VendorID, id.ProductID, caps.UsagePage, caps.Usage,
                             caps.InputReportByteLength, result ? "yes" : "no");
    HidD_FreePreparsedData(desc);
    return result;
}
}

bool Controller::discover() {
    GUID hid{};
    HidD_GetHidGuid(&hid);
    ULONG length = 0;
    if (CM_Get_Device_Interface_List_SizeW(&length, &hid, nullptr,
            CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || !length) return false;
    std::vector<wchar_t> interfaces(length);
    if (CM_Get_Device_Interface_ListW(&hid, nullptr, interfaces.data(), length,
            CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) return false;
    for (auto p = interfaces.data(); *p; p += wcslen(p) + 1) {
        // Skip unrelated HID collections before opening a device for descriptor inspection.
        if (!StrStrIW(p, L"vid_054c&pid_0ce6") && !StrStrIW(p, L"vid_054c&pid_0df2")) continue;
        input_size = dongle_input_size(p, diagnostics);
        if (input_size) { path = p; return true; }
    }
    return false;
}

Sample Controller::sample() {
    if (path.empty() && !discover()) return {{}, ControllerState::disconnected};
    // A fresh shared read handle once per sample avoids replaying a backlog of old reports.
    Device device(path.c_str(), GENERIC_READ);
    if (device.h == INVALID_HANDLE_VALUE) {
        if (diagnostics) std::printf("Open for shared read failed: %lu\n", GetLastError());
        path.clear();
        return {{}, ControllerState::unavailable};
    }
    OVERLAPPED io{};
    io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!io.hEvent) return {{}, ControllerState::event_failed};
    std::vector<unsigned char> report(input_size);
    DWORD count = 0;
    BOOL ok = ReadFile(device.h, report.data(), input_size, &count, &io);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(io.hEvent, 200) != WAIT_OBJECT_0)
            CancelIoEx(device.h, &io);
        ok = GetOverlappedResult(device.h, &io, &count, TRUE);
    }
    if (diagnostics) std::printf("ReadFile: %s, bytes=%lu, id=%02X, power=%02X\n",
                                 ok ? "ok" : "failed", count, report[0], report[53]);
    CloseHandle(io.hEvent);
    if (!ok) { path.clear(); return {{}, ControllerState::awaiting_report}; }
    const auto text = battery_text(report.data(), count);
    if (text.empty()) return {{}, ControllerState::invalid_report};
    return {text, ControllerState::connected, report[53]};
}
